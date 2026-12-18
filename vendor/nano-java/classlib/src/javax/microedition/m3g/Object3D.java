package javax.microedition.m3g;

public abstract class Object3D {
    private int id;
    private Object user;
    public void setUserID(int value) { id = value; }
    public int getUserID() { return id; }
    public void setUserObject(Object value) { user = value; }
    public Object getUserObject() { return user; }
    public Object3D find(int value) { return id == value ? this : null; }
}
