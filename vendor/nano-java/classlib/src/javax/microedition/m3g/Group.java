package javax.microedition.m3g;

import java.util.Vector;
public class Group extends Node {
    private final Vector children=new Vector();
    public void addChild(Node n){
        if(n==null)throw new NullPointerException();
        if(n.parent==this)return;
        if(n.parent!=null||n instanceof World)throw new IllegalArgumentException();
        for(Node a=this;a!=null;a=a.parent)if(a==n)throw new IllegalArgumentException();
        children.addElement(n);n.parent=this;
    }
    public void removeChild(Node n){if(children.removeElement(n))n.parent=null;}
    public int getChildCount(){return children.size();}
    public Node getChild(int i){return (Node)children.elementAt(i);}
    public Object3D find(int id){
        if(id==getUserID())return this;
        for(int i=0;i<getChildCount();i++){
            Object3D n=getChild(i).find(id);if(n!=null)return n;
        }
        return null;
    }
}
