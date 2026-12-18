package javax.microedition.m3g;

public abstract class Transformable extends Object3D {
    private final Transform rotation=new Transform(), extra=new Transform();
    private float x,y,z,sx=1,sy=1,sz=1;
    public void setTranslation(float a,float b,float c){x=a;y=b;z=c;}
    public void translate(float a,float b,float c){x+=a;y+=b;z+=c;}
    public void getTranslation(float[] v){v[0]=x;v[1]=y;v[2]=z;}
    public void setScale(float a,float b,float c){sx=a;sy=b;sz=c;}
    public void scale(float a,float b,float c){sx*=a;sy*=b;sz*=c;}
    public void getScale(float[] v){v[0]=sx;v[1]=sy;v[2]=sz;}
    public void setOrientation(float angle,float a,float b,float c){
        rotation.setIdentity();postRotate(angle,a,b,c);
    }
    public void postRotate(float angle,float a,float b,float c){rotation.postRotate(angle,a,b,c);}
    public void preRotate(float angle,float a,float b,float c){
        Transform t=new Transform();t.postRotate(angle,a,b,c);t.postMultiply(rotation);rotation.set(t);
    }
    public void setTransform(Transform t){if(t==null)extra.setIdentity();else extra.set(t);}
    public void getTransform(Transform t){t.set(extra);}
    public void getCompositeTransform(Transform t){
        t.setIdentity();t.postTranslate(x,y,z);t.postMultiply(rotation);
        t.postScale(sx,sy,sz);t.postMultiply(extra);
    }
}
