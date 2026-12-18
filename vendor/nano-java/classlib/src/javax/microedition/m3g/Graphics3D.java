package javax.microedition.m3g;

import java.util.Hashtable;
import javax.microedition.lcdui.Graphics;

/** Software M3G renderer for static meshes. */
public class Graphics3D {
    public static final int ANTIALIAS=2,DITHER=4,TRUE_COLOR=8,OVERWRITE=16;
    private static final Graphics3D INSTANCE=new Graphics3D();
    private Graphics target;
    private Camera camera;
    private final Transform eye=new Transform();
    private final int[] view=new int[15];
    private final float[] effects=new float[9];
    private float near=0, far=1;
    private final Light[] lights=new Light[8];
    private final Transform[] poses=new Transform[8];
    private int lightCount;
    private final float[] lighting=new float[8*16];
    private final int[] style=new int[10];
    private final Transform tex=new Transform(), model=new Transform(), normal=new Transform();
    private float[] vertices=new float[0];
    private short[] depth;
    private boolean useDepth;
    private int hints;
    private Graphics3D(){}
    public static Graphics3D getInstance(){return INSTANCE;}
    public static Hashtable getProperties(){
        Hashtable h=new Hashtable();
        h.put("maxViewportWidth",new Integer(640));
        h.put("maxViewportHeight",new Integer(640));
        h.put("maxViewportDimension",new Integer(640));
        h.put("maxSpriteCropDimension",new Integer(0));
        h.put("maxTransformsPerVertex",new Integer(0));
        h.put("supportLocalCameraLighting",Boolean.FALSE);
        h.put("maxTextureDimension",new Integer(1024));
        h.put("numTextureUnits",new Integer(1));
        h.put("maxLights",new Integer(8));
        h.put("supportAntialiasing",Boolean.FALSE);
        h.put("supportTrueColor",Boolean.FALSE);
        h.put("supportDithering",Boolean.FALSE);
        h.put("supportMipmapping",Boolean.FALSE);
        h.put("supportPerspectiveCorrection",Boolean.TRUE);
        return h;
    }
    public void bindTarget(Object o){bindTarget(o,true,0);}
    public void bindTarget(Object o,boolean z,int flags){
        if(target!=null)throw new IllegalStateException();
        if(o==null)throw new NullPointerException();
        if(!(o instanceof Graphics))throw new IllegalArgumentException();
        Graphics g=(Graphics)o;
        useDepth=z;hints=flags;
        setViewport(g.getClipX(),g.getClipY(),g.getClipWidth(),g.getClipHeight());
        target=g;
    }
    public void releaseTarget(){target=null;}
    public Object getTarget(){return target;}
    public int getHints(){return hints;}
    public boolean isDepthBufferEnabled(){return useDepth;}
    public void setDepthRange(float n,float f){
        if(!(n>=0&&n<=1&&f>=0&&f<=1))throw new IllegalArgumentException();
        near=n;far=f;
    }
    public float getDepthRangeNear(){return near;}
    public float getDepthRangeFar(){return far;}
    public void setViewport(int x,int y,int w,int h){
        if(w<1||w>640||h<1||h>640)throw new IllegalArgumentException();
        if(useDepth&&(depth==null||depth.length<w*h))depth=new short[w*h];
        view[0]=x;view[1]=y;view[2]=w;view[3]=h;
    }
    public int getViewportX(){return view[0];}
    public int getViewportY(){return view[1];}
    public int getViewportWidth(){return view[2];}
    public int getViewportHeight(){return view[3];}
    public void clear(Background b){
        if(target==null)throw new IllegalStateException();
        if(b==null||b.isColorClearEnabled()){
            int old=target.getColor();target.setColor(b==null?0:b.getColor()&0xffffff);
            target.fillRect(view[0],view[1],view[2],view[3]);target.setColor(old);
        }
        if(useDepth&&(b==null||b.isDepthClearEnabled())){
            int n=view[2]*view[3];depth[0]=0;
            for(int i=1;i<n;i*=2)System.arraycopy(depth,0,depth,i,Math.min(i,n-i));
        }
    }
    public void setCamera(Camera c,Transform t){
        camera=c;if(t==null)eye.setIdentity();else eye.set(t);
    }
    public Camera getCamera(Transform t){if(t!=null)t.set(eye);return camera;}
    public void resetLights(){
        while(lightCount>0)lights[--lightCount]=null;
    }
    public int getLightCount(){return lightCount;}
    public int addLight(Light light,Transform pose){
        if(light==null)throw new NullPointerException();
        if(lightCount==lights.length)throw new IllegalStateException();
        int i=lightCount++;
        setLight(i,light,pose);
        return i;
    }
    public void setLight(int i,Light light,Transform pose){
        if(i<0||i>=lightCount)throw new IndexOutOfBoundsException();
        lights[i]=light;
        if(poses[i]==null)poses[i]=new Transform();
        if(pose==null)poses[i].setIdentity();else poses[i].set(pose);
    }
    public Light getLight(int i,Transform pose){
        if(i<0||i>=lightCount)throw new IndexOutOfBoundsException();
        if(pose!=null)pose.set(poses[i]);
        return lights[i];
    }
    private void collectLights(Group g,World world){
        for(int i=0;i<g.getChildCount()&&lightCount<lights.length;i++){
            Node child=g.getChild(i);
            if(!child.isRenderingEnabled())continue;
            if(child instanceof Group)collectLights((Group)child,world);
            else if(child instanceof Light){
                int slot=addLight((Light)child,null);
                child.getTransformTo(world,poses[slot]);
            }
        }
    }
    // Pack each light once per draw. Vertex lighting runs in the native loop.
    private int prepareLights(int scope){
        int count=0;
        for(int i=0;i<lightCount;i++){
            Light l=lights[i];
            if(l==null||(l.getScope()&scope)==0)continue;
            int j=16*count++;
            float[] p=poses[i].m;
            lighting[j]=l.getMode();
            for(int k=0;k<3;k++){
                lighting[j+1+k]=((l.getColor()>>>(16-8*k))&255)*l.getIntensity()/255;
                lighting[j+4+k]=p[4*k+2];
                lighting[j+7+k]=p[4*k+3];
            }
            lighting[j+10]=l.getConstantAttenuation();
            lighting[j+11]=l.getLinearAttenuation();
            lighting[j+12]=l.getQuadraticAttenuation();
            lighting[j+13]=(float)Math.cos(l.getSpotAngle()*Math.PI/180);
            lighting[j+14]=l.getSpotExponent();
        }
        return count;
    }
    public void render(World world){
        Transform pose=new Transform();Camera c=world.getActiveCamera();
        if(c==null||!c.getTransformTo(world,pose))throw new IllegalStateException();
        resetLights();collectLights(world,world);
        setCamera(c,pose);clear(world.getBackground());render(world,null);
    }
    public void render(Node node,Transform transform){
        draw(node,transform,1);
    }
    private void draw(Node node,Transform transform,float opacity){
        if(!node.isRenderingEnabled())return;
        opacity*=node.getAlphaFactor();
        if(node instanceof Group){
            Group group=(Group)node;
            for(int i=0;i<group.getChildCount();i++){
                Node child=group.getChild(i);
                Transform local=new Transform();child.getCompositeTransform(local);
                if(transform!=null){
                    Transform pose=new Transform(transform);pose.postMultiply(local);local=pose;
                }
                draw(child,local,opacity);
            }
        }else if(node instanceof Mesh){
            Mesh mesh=(Mesh)node;
            for(int i=0;i<mesh.getSubmeshCount();i++)if(mesh.getAppearance(i)!=null)
                drawMesh(mesh.getVertexBuffer(),mesh.getIndexBuffer(i),mesh.getAppearance(i),
                         transform,node.getScope(),opacity);
        }
    }
    public void render(VertexBuffer v,IndexBuffer ib,Appearance a,Transform t){
        render(v,ib,a,t,-1);
    }
    public void render(VertexBuffer v,IndexBuffer ib,Appearance a,Transform t,int scope){
        drawMesh(v,ib,a,t,scope,1);
    }
    private void drawMesh(VertexBuffer v,IndexBuffer ib,Appearance a,Transform t,int scope,float opacity){
        if(target==null||camera==null||v.pos==null)throw new IllegalStateException();
        if((scope&camera.getScope())==0)return;
        Transform m=new Transform(),inv=new Transform(eye);
        camera.getProjection(m);
        Fog fog=a.getFog();
        view[13]=fog==null?0:fog.getMode();
        if(fog!=null){
            view[14]=fog.getColor();
            effects[0]=fog.getNearDistance(); effects[1]=fog.getFarDistance();
            effects[2]=fog.getDensity();
            effects[3]=m.m[10]; effects[4]=m.m[11]; effects[5]=m.m[14]; effects[6]=m.m[15];
        }
        inv.invert();m.postMultiply(inv);
        if(t!=null)model.set(t);else model.setIdentity();
        model.postTranslate(v.xyz[1],v.xyz[2],v.xyz[3]);model.postScale(v.xyz[0],v.xyz[0],v.xyz[0]);
        m.postMultiply(model);
        int n=v.getVertexCount();
        if(vertices.length<n*10)vertices=new float[n*10];
        PolygonMode poly=a.getPolygonMode();
        int flags=0;
        if(poly!=null){
            flags=poly.getCulling()-PolygonMode.CULL_BACK;
            if(poly.getWinding()==PolygonMode.WINDING_CW)flags|=4;
            if(poly.getShading()==PolygonMode.SHADE_FLAT)flags|=8;
        }
        Texture2D texture=a.getTexture(0);
        Image2D image=null;
        view[9]=Texture2D.FUNC_MODULATE;
        view[11]=(int)(near*65534+.5f);view[12]=(int)(far*65534+.5f);
        if(texture!=null&&v.uv!=null){
            image=texture.getImage();texture.getCompositeTransform(tex);
            tex.postTranslate(v.st[1],v.st[2],v.st[3]);tex.postScale(v.st[0],v.st[0],v.st[0]);
            view[4]=image.getWidth();view[5]=image.getHeight();
            if(texture.getWrappingS()==Texture2D.WRAP_CLAMP)flags|=16;
            if(texture.getWrappingT()==Texture2D.WRAP_CLAMP)flags|=32;
            if(texture.getImageFilter()==Texture2D.FILTER_LINEAR)flags|=64;
            view[9]=texture.getBlending();
            view[10]=texture.getBlendColor();
        }
        CompositingMode cm=a.getCompositingMode();
        effects[7]=cm==null?0:cm.getDepthOffsetFactor();
        effects[8]=cm==null?0:cm.getDepthOffsetUnits();
        view[7]=cm==null?CompositingMode.REPLACE:cm.getBlending();
        view[8]=cm==null?0:(int)(cm.getAlphaThreshold()*255+.5f);
        if(cm!=null){
            if(!cm.isDepthTestEnabled())flags|=128;
            if(!cm.isDepthWriteEnabled())flags|=256;
            if(!cm.isColorWriteEnabled())flags|=512;
        }
        view[6]=flags;
        Material mat=a.getMaterial();
        style[0]=v.getDefaultColor();
        style[1]=v.colors==null?0:v.colors.size;
        style[2]=image==null?0:v.uv.size;
        style[3]=mat==null?-1:prepareLights(scope);
        if(mat!=null){
            style[4]=mat.getColor(Material.AMBIENT);
            style[5]=mat.getColor(Material.DIFFUSE);
            style[6]=mat.getColor(Material.EMISSIVE);
            style[7]=mat.isVertexColorTrackingEnabled()?1:0;
            normal.set(model);normal.invert();normal.transpose();
        }
        style[8]=(int)(opacity*255+.5f);
        style[9]=n;
        transform(vertices,style,m.m,model.m,normal.m,tex.m,lighting,v.pos.data,
                  v.colors==null?null:v.colors.data,image==null?null:v.uv.data,
                  v.normals==null?null:v.normals.data);
        for(int i=0;i<ib.indices.length;i++)if(ib.indices[i]>=n)throw new IndexOutOfBoundsException();
        raster(target,view,vertices,ib.indices,useDepth?depth:null,image==null?null:image.pixels,effects);
    }
    private static native void transform(float[] out,int[] style,float[] mvp,float[] model,
        float[] normal,float[] tex,float[] lights,short[] xyz,short[] colors,short[] uv,short[] normals);
    private static native void raster(Graphics g,int[] view,float[] vertices,int[] indices,
                                      short[] depth,int[] texture,float[] effects);
}
