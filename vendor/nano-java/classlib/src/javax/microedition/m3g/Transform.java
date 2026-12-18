package javax.microedition.m3g;

/** Row-major homogeneous matrices, acting on column vectors. */
public class Transform {
    final float[] m = new float[16];
    public Transform() { setIdentity(); }
    public Transform(Transform t) { set(t); }
    public void setIdentity() {
        for (int i=0; i<16; i++) m[i] = i%5 == 0 ? 1 : 0;
    }
    public void set(Transform t) { set(t.m); }
    public void set(float[] v) { System.arraycopy(v,0,m,0,16); }
    public void get(float[] v) { System.arraycopy(m,0,v,0,16); }
    public void postMultiply(Transform t) {
        float[] r = new float[16];
        for (int i=0; i<16; i+=4)
            for (int j=0; j<4; j++)
                for (int k=0; k<4; k++) r[i+j] += m[i+k]*t.m[k*4+j];
        set(r);
    }
    public void postTranslate(float x,float y,float z) {
        for (int i=0;i<16;i+=4) m[i+3]+=m[i]*x+m[i+1]*y+m[i+2]*z;
    }
    public void postScale(float x,float y,float z) {
        for (int i=0;i<16;i+=4) {m[i]*=x; m[i+1]*=y; m[i+2]*=z;}
    }
    public void postRotate(float angle,float x,float y,float z) {
        if (angle==0) return;
        double rad=angle*Math.PI/360;
        float len=(float)Math.sqrt(x*x+y*y+z*z);
        if (len==0) throw new IllegalArgumentException();
        float s=(float)Math.sin(rad)/len;
        postRotateQuat(x*s,y*s,z*s,(float)Math.cos(rad));
    }
    public void postRotateQuat(float x,float y,float z,float w) {
        float n=x*x+y*y+z*z+w*w;
        if (n==0) throw new IllegalArgumentException();
        float s=2/n;
        Transform t=new Transform();
        float[] r=t.m;
        r[0]=1-s*(y*y+z*z); r[1]=s*(x*y-z*w); r[2]=s*(x*z+y*w);
        r[4]=s*(x*y+z*w); r[5]=1-s*(x*x+z*z); r[6]=s*(y*z-x*w);
        r[8]=s*(x*z-y*w); r[9]=s*(y*z+x*w); r[10]=1-s*(x*x+y*y);
        postMultiply(t);
    }
    public void transpose() {
        for (int i=0;i<4;i++) for (int j=0;j<i;j++) {
            float v=m[i*4+j];m[i*4+j]=m[j*4+i];m[j*4+i]=v;
        }
    }
    public void invert() {
        float[] a=new float[32];
        for(int i=0;i<4;i++){System.arraycopy(m,i*4,a,i*8,4);a[i*8+4+i]=1;}
        for(int i=0;i<4;i++){
            int p=i*8,b=p;
            for(int j=p+8;j<32;j+=8)if(Math.abs(a[j+i])>Math.abs(a[b+i]))b=j;
            float f=a[b+i];
            if(f==0)throw new ArithmeticException();
            for(int k=0;k<8;k++){float v=a[b+k];a[b+k]=a[p+k];a[p+k]=v/f;}
            for(int j=0;j<32;j+=8)if(j!=p){
                f=a[j+i];for(int k=0;k<8;k++)a[j+k]-=f*a[p+k];
            }
        }
        for(int i=0;i<4;i++)System.arraycopy(a,i*8+4,m,i*4,4);
    }
    void apply(float[] out,int i,float x,float y,float z,float w) {
        for(int j=0;j<16;j+=4)out[i++]=m[j]*x+m[j+1]*y+m[j+2]*z+m[j+3]*w;
    }
    public void transform(float[] v) {
        if(v.length%4!=0)throw new IllegalArgumentException();
        for(int i=0;i<v.length;i+=4)apply(v,i,v[i],v[i+1],v[i+2],v[i+3]);
    }
    public void transform(VertexArray v,float[] out,boolean w) {
        for(int i=0;i<v.getVertexCount();i++)
            apply(out,4*i,v.at(i,0),v.at(i,1),v.at(i,2),w?1:0);
    }
}
