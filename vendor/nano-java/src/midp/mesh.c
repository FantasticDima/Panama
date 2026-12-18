/* Homogeneous clipping and software triangle rasterization for M3G. */
#include "gfx.h"
#include <math.h>
#include <string.h>

typedef struct { float v[9]; } Vertex; /* clip XYZW, UV, RGB */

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
            for (int k = 0; k < 9; k++)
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

static int texel(float t, int size, int clamp)
{
    if (clamp) {
        if (t <= 0) return 0;
        if (t >= 1) return size - 1;
    } else {
        t -= floorf(t);
    }
    int i = (int)(t * size);
    return i < size ? i : size - 1;
}

static void triangle(Surface *s, const Clip *clip, const int *view, uint16_t *depth,
                     const uint32_t *tex, const float *a, const float *b, const float *c)
{
    float dx = b[0]-a[0], dy = b[1]-a[1], ex = c[0]-a[0], ey = c[1]-a[1];
    float det = dx*ey - dy*ex;
    int flags = view[6];
    bool front = (flags & 4) ? det > 0 : det < 0;
    if (fabsf(det) < 0.00001f || (flags & 3) == (front ? 1 : 0)) return;
    int x0 = (int)fminf(a[0], fminf(b[0], c[0]));
    int x1 = (int)ceilf(fmaxf(a[0], fmaxf(b[0], c[0])));
    int y0 = (int)fminf(a[1], fminf(b[1], c[1]));
    int y1 = (int)ceilf(fmaxf(a[1], fmaxf(b[1], c[1])));
    if (x0 < clip->x1) x0 = clip->x1;
    if (y0 < clip->y1) y0 = clip->y1;
    if (x1 > clip->x2) x1 = clip->x2;
    if (y1 > clip->y2) y1 = clip->y2;
    if (x0 >= x1 || y0 >= y1) return;
    dx /= det; dy /= det; ex /= det; ey /= det;
    for (int y = y0; y < y1; y++) {
        float u = (x0+.5f-a[0])*ey - (y+.5f-a[1])*ex;
        float v = (y+.5f-a[1])*dx - (x0+.5f-a[0])*dy;
        for (int x = x0; x < x1; x++, u += ey, v -= dy) {
            float w = 1-u-v;
            if (u < -1e-5f || v < -1e-5f || w < -1e-5f) continue;
            int i = (y-view[1])*view[2] + x-view[0];
            float z = w*a[2]+u*b[2]+v*c[2];
            int d = (int)((1-z)*32767.f+1);
            if (depth && d < depth[i]) continue;
            float p = w*a[3], q = u*b[3], r = v*c[3];
            float inv = 1/(p+q+r);
            if (!(inv > 0 && isfinite(inv))) continue;
            uint32_t pixel = 0xffffffffu;
            if (tex) {
                float tx = (p*a[4]+q*b[4]+r*c[4])*inv;
                float ty = (p*a[5]+q*b[5]+r*c[5])*inv;
                if (!isfinite(tx) || !isfinite(ty)) continue;
                pixel = tex[texel(ty,view[5],flags&32)*view[4]+texel(tx,view[4],flags&16)];
                if (!(pixel >> 24)) continue;
            }
            if (!(flags & 64)) {
                uint32_t rgb = 0;
                for (int k = 6; k < 9; k++) {
                    float val = (flags & 8) ? a[k] : (p*a[k]+q*b[k]+r*c[k])*inv;
                    if (!(val >= 0)) val = 0;
                    if (val > 255) val = 255;
                    unsigned ch = (pixel >> ((8-k)*8)) & 255;
                    rgb = (rgb << 8) | ((unsigned)(val+.5f)*ch/255);
                }
                pixel = (pixel & 0xff000000u) | rgb;
            }
            if (depth) depth[i] = d;
            uint16_t *out = s->px + y*s->w+x;
            *out = gfx_blend(*out,gfx_pack(pixel),pixel >> 24);
        }
    }
}

void gfx_mesh(Surface *s, const Clip *clip, const int *view, const float *vertices,
              const int32_t *indices, int count, uint16_t *depth, const uint32_t *tex)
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
            memcpy(p, vertices + indices[i+j]*9, 9*sizeof(float));
            for (int k = 0; k < 9; k++) if (!(fabsf(p[k]) < 1e20f)) n = 0;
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
            triangle(s,&c,view,depth,tex,buffers[0][0].v,buffers[0][j-1].v,buffers[0][j].v);
    }
}
