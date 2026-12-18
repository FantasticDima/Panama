package javax.microedition.m3g;

public class Mesh extends Node {
    private final VertexBuffer vertices;
    private final IndexBuffer[] parts;
    private final Appearance[] styles;
    public Mesh(VertexBuffer v,IndexBuffer ib,Appearance a){
        this(v,new IndexBuffer[]{ib},new Appearance[]{a});
    }
    public Mesh(VertexBuffer v,IndexBuffer[] ib,Appearance[] a){
        if(v==null)throw new NullPointerException();
        if(ib.length==0||(a!=null&&a.length<ib.length))throw new IllegalArgumentException();
        vertices=v;parts=new IndexBuffer[ib.length];styles=new Appearance[ib.length];
        for(int i=0;i<ib.length;i++){
            if(ib[i]==null)throw new NullPointerException();
            parts[i]=ib[i];if(a!=null)styles[i]=a[i];
        }
    }
    public int getSubmeshCount(){return parts.length;}
    public VertexBuffer getVertexBuffer(){return vertices;}
    public IndexBuffer getIndexBuffer(int i){return parts[i];}
    public Appearance getAppearance(int i){return styles[i];}
    public void setAppearance(int i,Appearance a){styles[i]=a;}
    public int getReferences(Object3D[] refs){
        int n=reference(refs,0,vertices);
        for(int i=0;i<parts.length;i++){
            n=reference(refs,n,parts[i]);
            n=reference(refs,n,styles[i]);
        }
        return n;
    }
}
