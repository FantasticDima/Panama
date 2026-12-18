package javax.microedition.m3g;

public abstract class Node extends Transformable {
    Group parent;
    private boolean enabled=true;
    private int scope=-1;
    private float alpha=1;
    private boolean picking=true;
    public void setPickingEnable(boolean value){picking=value;}
    public boolean isPickingEnabled(){return picking;}
    public void setAlphaFactor(float value){
        if(value<0||value>1)throw new IllegalArgumentException();
        alpha=value;
    }
    public float getAlphaFactor(){return alpha;}
    public Node getParent(){return parent;}
    public void setRenderingEnable(boolean b){enabled=b;}
    public boolean isRenderingEnabled(){return enabled;}
    public void setScope(int value){scope=value;}
    public int getScope(){return scope;}
    private Node path(Transform t){
        Node n=this;
        t.setIdentity();
        while(n.parent!=null){
            Transform a=new Transform();n.getCompositeTransform(a);a.postMultiply(t);
            t.set(a);n=n.parent;
        }
        return n;
    }
    public boolean getTransformTo(Node target,Transform out){
        Transform a=new Transform(),b=new Transform();
        if(path(a)!=target.path(b))return false;
        b.invert();b.postMultiply(a);out.set(b);return true;
    }
}
