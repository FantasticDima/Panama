package javax.microedition.m3g;

import java.util.Hashtable;
import javax.microedition.lcdui.Graphics;

/** Software M3G subset for programmatically constructed triangle meshes. */
public class Graphics3D {
    public static final int ANTIALIAS=2,DITHER=4,TRUE_COLOR=8,OVERWRITE=16;
    private static final Graphics3D INSTANCE=new Graphics3D();
    private Graphics target;
    private Camera camera;
    private final Transform eye=new Transform();
    private final int[] view=new int[7];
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
        h.put("maxTextureDimension",new Integer(1024));
        h.put("numTextureUnits",new Integer(1));
        h.put("maxLights",new Integer(0));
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
    public void render(World world){
        Transform pose=new Transform();Camera c=world.getActiveCamera();
        if(c==null||!c.getTransformTo(world,pose))throw new IllegalStateException();
        setCamera(c,pose);clear(world.getBackground());render(world,null);
    }
    public void render(Node node,Transform transform){
        if(!node.isRenderingEnabled())return;
        if(node instanceof Group){
            Group group=(Group)node;
            for(int i=0;i<group.getChildCount();i++){
                Node child=group.getChild(i);
                Transform local=new Transform();child.getCompositeTransform(local);
                if(transform!=null){
                    Transform pose=new Transform(transform);pose.postMultiply(local);local=pose;
                }
                render(child,local);
            }
        }else if(node instanceof Mesh){
            Mesh mesh=(Mesh)node;
            for(int i=0;i<mesh.getSubmeshCount();i++)if(mesh.getAppearance(i)!=null)
                render(mesh.getVertexBuffer(),mesh.getIndexBuffer(i),mesh.getAppearance(i),transform);
        }
    }
    public void render(VertexBuffer v,IndexBuffer ib,Appearance a,Transform t){
        render(v,ib,a,t,-1);
    }
    public void render(VertexBuffer v,IndexBuffer ib,Appearance a,Transform t,int scope){
        if(target==null||camera==null||v.pos==null)throw new IllegalStateException();
        Transform m=new Transform(),inv=new Transform(eye);
        camera.getProjection(m);inv.invert();m.postMultiply(inv);
        if(t!=null)m.postMultiply(t);
        m.postTranslate(v.xyz[1],v.xyz[2],v.xyz[3]);m.postScale(v.xyz[0],v.xyz[0],v.xyz[0]);
        int n=v.getVertexCount();
        if(vertices.length<n*9)vertices=new float[n*9];
        PolygonMode poly=a.getPolygonMode();
        int flags=0;
        if(poly!=null){
            flags=poly.getCulling()-PolygonMode.CULL_BACK;
            if(poly.getWinding()==PolygonMode.WINDING_CW)flags|=4;
            if(poly.getShading()==PolygonMode.SHADE_FLAT)flags|=8;
        }
        Texture2D texture=a.getTexture(0);
        Image2D image=null;
        Transform tex=new Transform();
        float[] uv=new float[4];
        if(texture!=null&&v.uv!=null){
            image=texture.getImage();texture.getCompositeTransform(tex);
            tex.postTranslate(v.st[1],v.st[2],v.st[3]);tex.postScale(v.st[0],v.st[0],v.st[0]);
            view[4]=image.getWidth();view[5]=image.getHeight();
            if(texture.getWrappingS()==Texture2D.WRAP_CLAMP)flags|=16;
            if(texture.getWrappingT()==Texture2D.WRAP_CLAMP)flags|=32;
            if(texture.getBlending()==Texture2D.FUNC_REPLACE)flags|=64;
        }
        view[6]=flags;
        int color=v.getDefaultColor();
        for(int i=0,j=0;i<n;i++,j+=9){
            m.apply(vertices,j,v.pos.at(i,0),v.pos.at(i,1),v.pos.at(i,2),1);
            if(image!=null){
                tex.apply(uv,0,v.uv.at(i,0),v.uv.at(i,1),v.uv.at(i,2),1);
                vertices[j+4]=uv[0];vertices[j+5]=uv[1];
            }
            for(int k=0;k<3;k++)vertices[j+6+k]=(v.colors==null?color>>>(16-8*k):v.colors.at(i,k))&255;
        }
        for(int i=0;i<ib.indices.length;i++)if(ib.indices[i]>=n)throw new IndexOutOfBoundsException();
        raster(target,view,vertices,ib.indices,useDepth?depth:null,image==null?null:image.pixels);
    }
    private static native void raster(Graphics g,int[] view,float[] vertices,int[] indices,short[] depth,int[] texture);
}
