package javax.microedition.m3g;

public class Camera extends Node {
    public static final int GENERIC=48,PARALLEL=49,PERSPECTIVE=50;
    private int type=GENERIC;
    private final Transform projection=new Transform();
    private final float[] params=new float[4];
    public void setGeneric(Transform t){projection.set(t);type=GENERIC;}
    public int getProjection(Transform t){if(t!=null)t.set(projection);return type;}
    public int getProjection(float[] p){
        if(p!=null&&type!=GENERIC)System.arraycopy(params,0,p,0,4);
        return type;
    }
    public void setPerspective(float fov,float aspect,float near,float far){
        if(fov>=180||near<=0||far<=0)throw new IllegalArgumentException();
        project(PERSPECTIVE,fov,aspect,near,far);
    }
    public void setParallel(float height,float aspect,float near,float far){
        project(PARALLEL,height,aspect,near,far);
    }
    private void project(int kind,float size,float aspect,float n,float f){
        if(size<=0||aspect<=0||n==f)throw new IllegalArgumentException();
        params[0]=size;params[1]=aspect;params[2]=n;params[3]=f;
        type=kind;projection.setIdentity();
        float[] m=projection.m;
        boolean p=kind==PERSPECTIVE;
        m[5]=p?(float)(1/Math.tan(size*Math.PI/360)):2/size;m[0]=m[5]/aspect;
        m[10]=(p?f+n:2)/(n-f);m[11]=(p?2*f*n:f+n)/(n-f);
        if(p){m[14]=-1;m[15]=0;}
    }
}
