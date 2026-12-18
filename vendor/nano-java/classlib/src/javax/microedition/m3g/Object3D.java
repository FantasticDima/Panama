package javax.microedition.m3g;

public abstract class Object3D {
    private int id;
    private Object user;
    public void setUserID(int value) { id = value; }
    public int getUserID() { return id; }
    public void setUserObject(Object value) { user = value; }
    public Object getUserObject() { return user; }
    // Static objects have no pending animation updates.
    public int animate(int worldTime) { return Integer.MAX_VALUE; }
    public int getAnimationTrackCount() { return 0; }
    public int getReferences(Object3D[] references) { return 0; }
    static int reference(Object3D[] out,int n,Object3D value) {
        if (value==null) return n;
        if (out!=null) out[n]=value;
        return n+1;
    }
    public Object3D find(int value) {
        if (id==value) return this;
        int n=getReferences(null);
        if (n==0) return null;
        Object3D[] refs=new Object3D[n];
        getReferences(refs);
        for (int i=0;i<n;i++) {
            Object3D result=refs[i].find(value);
            if (result!=null) return result;
        }
        return null;
    }
}
