/* Homogeneous clipping and software triangle rasterization for M3G. */
#include "gfx.h"
#include <math.h>
#include <string.h>

typedef struct { float v[MESH_STRIDE]; } Vertex; /* clip XYZW, UV, RGBA */

static float dot3(const float *a, const float *b)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

static float normalize(float *v)
{
    float length=sqrtf(dot3(v,v));
    if (length>0) {
        float inv=1/length;
        for (int i=0;i<3;i++) v[i]*=inv;
    }
    return length;
}

/* A directional light shines along its local -Z axis. For point lights,
 * use world positions so that mesh scale doesn't change attenuation. */
static void shade(float *out, const int32_t *style, const float *lights,
                  const float *position, float *normal)
{
    float ambient[3]={0}, diffuse[3]={0};
    normalize(normal);
    for (int i=0;i<style[3];i++,lights+=16) {
        int mode=(int)lights[0];
        float factor=1;
        if (mode!=128) {
            float dir[3]={lights[4],lights[5],lights[6]};
            normalize(dir);
            if (mode>=130) {
                float delta[3];
                for (int k=0;k<3;k++) delta[k]=lights[k+7]-position[k];
                float d=normalize(delta);
                float attenuation=lights[10]+d*(lights[11]+d*lights[12]);
                if (attenuation>0) factor/=attenuation;
                if (mode==131) {
                    float cosine=dot3(dir,delta);
                    if (cosine<lights[13]) continue;
                    factor*=powf(fmaxf(0,cosine),lights[14]);
                }
                memcpy(dir,delta,sizeof dir);
            }
            factor*=fmaxf(0,dot3(dir,normal));
        }
        float *sum=mode==128 ? ambient : diffuse;
        for (int k=0;k<3;k++) sum[k]+=factor*lights[k+1];
    }
    for (int k=0;k<3;k++) {
        int shift=16-8*k;
        float a=style[7] ? out[k] : (style[4]>>shift)&255;
        float d=style[7] ? out[k] : (style[5]>>shift)&255;
        float value=((style[6]>>shift)&255)+a*ambient[k]+d*diffuse[k];
        out[k]=fminf(255,fmaxf(0,value));
    }
    if (!style[7]) out[3]=(uint32_t)style[5]>>24;
}

void gfx_vertices(float *out, const int32_t *style, const float *mvp, const float *model,
                  const float *normal, const float *tex, const float *lights,
                  const int16_t *xyz, const int16_t *colors, const int16_t *uv, const int16_t *normals)
{
    for (int i=0;i<style[9];i++,out+=MESH_STRIDE,xyz+=3) {
        float p[3]={xyz[0],xyz[1],xyz[2]};
        for (int j=0;j<4;j++) out[j]=dot3(mvp+4*j,p)+mvp[4*j+3];
        out[4]=out[5]=0;
        if (uv) {
            float st[3]={uv[0],uv[1],style[2]==3 ? uv[2] : 0};
            out[4]=dot3(tex,st)+tex[3]; out[5]=dot3(tex+4,st)+tex[7];
            uv+=style[2];
        }
        for (int j=0;j<3;j++)
            out[6+j]=colors ? colors[j]&255 : (style[0]>>(16-8*j))&255;
        out[9]=colors ? (style[1]==4 ? colors[3]&255 : 255) : (uint32_t)style[0]>>24;
        if (colors) colors+=style[1];
        if (style[3]>=0) {
            float n[3]={0,0,1}, world[3], direction[3];
            if (normals) for (int j=0;j<3;j++) n[j]=normals[i*3+j];
            for (int j=0;j<3;j++) {
                world[j]=dot3(model+4*j,p)+model[4*j+3];
                direction[j]=dot3(normal+4*j,n);
            }
            shade(out+6,style,lights,world,direction);
        }
        out[9]*=style[8]/255.f;
    }
}

static float distance_to_plane(const Vertex *p, int plane)
{
    float v = p->v[plane >> 1];
    return p->v[3] + ((plane & 1) ? -v : v);
}

static int clip_plane(const Vertex *in, int n, Vertex *out, int plane)
{
    int count = 0;
    const Vertex *a = in + n - 1;
    float da = distance_to_plane(a, plane);
    for (int i = 0; i < n; i++) {
        const Vertex *b = in + i;
        float db = distance_to_plane(b, plane);
        if ((da < 0) != (db < 0)) {
            float t = da / (da - db);
            if (count >= 12) return 0;
            for (int k = 0; k < MESH_STRIDE; k++)
                out[count].v[k] = a->v[k] + t * (b->v[k] - a->v[k]);
            count++;
        }
        if (db >= 0) {
            if (count >= 12) return 0;
            out[count++] = *b;
        }
        a = b;
        da = db;
    }
    return count;
}

static float coordinate(float t, int size, int clamp)
{
    if (clamp) {
        if (t <= 0) return 0;
        if (t >= 1) return size;
    } else {
        t -= floorf(t);
    }
    return t*size;
}

static int wrap(int i, int size, int clamp)
{
    if (i<0) return clamp ? 0 : size-1;
    if (i>=size) return clamp ? size-1 : 0;
    return i;
}

static uint32_t mix_color(uint32_t a, uint32_t b, unsigned weight)
{
    const unsigned mask=0xff00ff;
    unsigned rb=((a&mask)*(256-weight)+(b&mask)*weight)>>8;
    unsigned ag=(((a>>8)&mask)*(256-weight)+((b>>8)&mask)*weight)>>8;
    return (rb&mask)|((ag&mask)<<8);
}

static uint32_t sample_texture(const uint32_t *tex,const int *view,float s,float t)
{
    int w=view[4], h=view[5], cs=view[6]&16, ct=view[6]&32;
    float x=coordinate(s,w,cs), y=coordinate(t,h,ct);
    if (!(view[6]&64)) return tex[wrap((int)y,h,ct)*w+wrap((int)x,w,cs)];
    x-=.5f; y-=.5f;
    int i=(int)floorf(x), j=(int)floorf(y);
    int x0=wrap(i,w,cs), x1=wrap(i+1,w,cs);
    int y0=wrap(j,h,ct)*w, y1=wrap(j+1,h,ct)*w;
    unsigned u=(unsigned)((x-i)*256), v=(unsigned)((y-j)*256);
    return mix_color(mix_color(tex[y0+x0],tex[y0+x1],u),
                     mix_color(tex[y1+x0],tex[y1+x1],u),v);
}

static uint16_t composite(uint16_t dst, uint32_t src, int alpha, int mode)
{
    if (mode==68) return gfx_pack(src);
    if (mode==64) return gfx_blend(dst,gfx_pack(src),alpha);
    unsigned rgb=0, old=gfx_unpack(dst);
    for (int shift=0;shift<=16;shift+=8) {
        int a=(src>>shift)&255, b=(old>>shift)&255;
        int c=mode==65 ? b+a*alpha/255 : a*b*(mode==67 ? 2 : 1)/255;
        rgb|=(unsigned)(c>255 ? 255 : c)<<shift;
    }
    return gfx_pack(rgb);
}

/* Four fractional bits keep edge products within 32 bits for a 640px view.
 * The top-left rule gives shared pixels to just one face, including when
 * blending two faces of a transparent strip. */
static int edge_min(int dx, int dy)
{
    return dy<0 || (dy==0 && dx>0) ? 0 : 1;
}

static int subpixel(float position)
{
    return (int)floorf(position*16+.5f);
}

static void triangle(Surface *s, const Clip *clip, const int *view, uint16_t *depth,
                     const uint32_t *tex, const float *effects,
                     const float *a, const float *b, const float *c)
{
    int ax=subpixel(a[0]), ay=subpixel(a[1]);
    int dx=subpixel(b[0])-ax, dy=subpixel(b[1])-ay;
    int ex=subpixel(c[0])-ax, ey=subpixel(c[1])-ay;
    int det = dx*ey - dy*ex;
    int flags = view[6];
    bool front = (flags & 4) ? det > 0 : det < 0;
    if (!det || (flags & 3) == (front ? 1 : 0)) return;
    int x0 = (int)fminf(a[0], fminf(b[0], c[0]));
    int x1 = (int)ceilf(fmaxf(a[0], fmaxf(b[0], c[0])));
    int y0 = (int)fminf(a[1], fminf(b[1], c[1]));
    int y1 = (int)ceilf(fmaxf(a[1], fmaxf(b[1], c[1])));
    if (x0 < clip->x1) x0 = clip->x1;
    if (y0 < clip->y1) y0 = clip->y1;
    if (x1 > clip->x2) x1 = clip->x2;
    if (y1 > clip->y2) y1 = clip->y2;
    if (x0 >= x1 || y0 >= y1) return;
    if (det<0) { dx=-dx; dy=-dy; ex=-ex; ey=-ey; det=-det; }
    int min_u=edge_min(-ex,-ey), min_v=edge_min(dx,dy), min_w=edge_min(ex-dx,ey-dy);
    float reciprocal=1.f/det;
    int bias=0;
    if (effects[7]!=0 || effects[8]!=0) {
        float dzdx=((b[2]-a[2])*ey-(c[2]-a[2])*dy)*16*reciprocal;
        float dzdy=((c[2]-a[2])*dx-(b[2]-a[2])*ex)*16*reciprocal;
        float slope=fmaxf(fabsf(dzdx),fabsf(dzdy))*fabsf((float)(view[12]-view[11]))*.5f;
        bias=(int)fminf(65535,fmaxf(-65535,effects[7]*slope+effects[8]));
    }
    for (int y = y0; y < y1; y++) {
        int du=(16*x0+8-ax)*ey-(16*y+8-ay)*ex;
        int dv=(16*y+8-ay)*dx-(16*x0+8-ax)*dy;
        for (int x = x0; x < x1; x++, du+=16*ey, dv-=16*dy) {
            int dw=det-du-dv;
            if (du<min_u || dv<min_v || dw<min_w) continue;
            float u=du*reciprocal, v=dv*reciprocal, w=dw*reciprocal;
            int i = (y-view[1])*view[2] + x-view[0];
            float z = w*a[2]+u*b[2]+v*c[2];
            int d = 65535-view[11]-(int)((1+z)*.5f*(view[12]-view[11]))-bias;
            if (d<1) d=1;
            if (d>65535) d=65535;
            if (depth && !(flags&128) && d < depth[i]) continue;
            float p = w*a[3], q = u*b[3], r = v*c[3];
            float inv = 1/(p+q+r);
            if (!(inv > 0 && isfinite(inv))) continue;
            uint32_t pixel = 0xffffffffu;
            if (tex) {
                float tx = (p*a[4]+q*b[4]+r*c[4])*inv;
                float ty = (p*a[5]+q*b[5]+r*c[5])*inv;
                if (!isfinite(tx) || !isfinite(ty)) continue;
                pixel = sample_texture(tex,view,tx,ty);
            }
            if (view[9]!=228) {
                uint32_t rgb = 0;
                for (int k = 6; k < 9; k++) {
                    float val = (flags & 8) ? a[k] : (p*a[k]+q*b[k]+r*c[k])*inv;
                    if (!(val >= 0)) val = 0;
                    if (val > 255) val = 255;
                    int shift=(8-k)*8;
                    unsigned ch=(pixel>>shift)&255, base=(unsigned)(val+.5f);
                    switch (view[9]) {
                    case 224: ch=base+ch>255 ? 255 : base+ch; break;
                    case 225: ch=(base*(255-ch)+((view[10]>>shift)&255)*ch)/255; break;
                    case 226: ch=(base*(255-(pixel>>24))+ch*(pixel>>24))/255; break;
                    default: ch=base*ch/255; break;
                    }
                    rgb = (rgb << 8) | ch;
                }
                pixel = (pixel & 0xff000000u) | rgb;
            }
            float alpha=view[9]==228 ? 255 : (p*a[9]+q*b[9]+r*c[9])*inv;
            alpha=fminf(255,fmaxf(0,alpha));
            if (view[9]!=226) alpha*=(pixel>>24)/255.f;
            if (alpha+.5f<view[8]) continue;
            if (depth && !(flags&256)) depth[i] = d;
            if (flags&512) continue;
            if (view[13]) {
                /* Recover camera-space depth from the projection's Z and W rows. */
                float denom=effects[3]-z*effects[5];
                float dist=denom==0 ? 1e20f : fabsf((z*effects[6]-effects[4])/denom);
                float amount;
                if (view[13]==80) amount=1-expf(-effects[2]*dist);
                else if (effects[0]==effects[1]) amount=dist>=effects[1];
                else amount=(dist-effects[0])/(effects[1]-effects[0]);
                pixel=mix_color(pixel,view[14],(unsigned)(256*fminf(1,fmaxf(0,amount))));
            }
            uint16_t *out = s->px + y*s->w+x;
            *out = composite(*out,pixel,(int)(alpha+.5f),view[7]);
        }
    }
}

void gfx_mesh(Surface *s, const Clip *clip, const int *view, const float *vertices,
              const int32_t *indices, int count, uint16_t *depth, const uint32_t *tex,
              const float *effects)
{
    Clip c = *clip;
    if (c.x1 < view[0]) c.x1 = view[0];
    if (c.y1 < view[1]) c.y1 = view[1];
    if (c.x2 > view[0]+view[2]) c.x2 = view[0]+view[2];
    if (c.y2 > view[1]+view[3]) c.y2 = view[1]+view[3];
    if (c.x1 >= c.x2 || c.y1 >= c.y2) return;
    for (int i = 0; i < count; i += 3) {
        Vertex buffers[2][12];
        int n = 3;
        for (int j = 0; j < 3; j++) {
            float *p = buffers[0][j].v;
            memcpy(p, vertices + indices[i+j]*MESH_STRIDE, MESH_STRIDE*sizeof(float));
            for (int k = 0; k < MESH_STRIDE; k++) if (!(fabsf(p[k]) < 1e20f)) n = 0;
        }
        for (int j = 0; j < 6 && n >= 3; j++)
            n = clip_plane(buffers[j&1],n,buffers[1-(j&1)],j);
        for (int j = 0; j < n; j++) {
            float *p = buffers[0][j].v;
            if (p[3] < 1e-8f) { n = 0; break; }
            p[3] = 1/p[3];
            for (int k = 0; k < 3; k++) p[k] = fmaxf(-1,fminf(1,p[k]*p[3]));
            p[0] = view[0] + (1+p[0])*.5f*view[2];
            p[1] = view[1] + (1-p[1])*.5f*view[3];
        }
        for (int j = 2; j < n; j++)
            triangle(s,&c,view,depth,tex,effects,buffers[0][0].v,buffers[0][j-1].v,buffers[0][j].v);
    }
}
