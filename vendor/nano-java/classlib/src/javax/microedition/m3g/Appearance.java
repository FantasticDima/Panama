package javax.microedition.m3g;

public class Appearance extends Object3D {
    private PolygonMode polygon;
    private Texture2D texture;
    private Material material;
    private Fog fog;
    public void setFog(Fog value){fog=value;}
    public Fog getFog(){return fog;}
    private CompositingMode compositing;
    private int layer;
    public void setLayer(int value){
        if(value < -63 || value > 63)throw new IllegalArgumentException();
        layer=value;
    }
    public int getLayer(){return layer;}
    public void setMaterial(Material m){material=m;}
    public Material getMaterial(){return material;}
    public int getReferences(Object3D[] refs){
        int n=reference(refs,0,compositing);
        n=reference(refs,n,fog);
        n=reference(refs,n,polygon);
        n=reference(refs,n,material);
        return reference(refs,n,texture);
    }
    public void setCompositingMode(CompositingMode c){compositing=c;}
    public CompositingMode getCompositingMode(){return compositing;}
    public void setPolygonMode(PolygonMode p){polygon=p;}
    public PolygonMode getPolygonMode(){return polygon;}
    public void setTexture(int unit,Texture2D t){
        if(unit!=0)throw new IndexOutOfBoundsException();texture=t;
    }
    public Texture2D getTexture(int unit){
        if(unit!=0)throw new IndexOutOfBoundsException();return texture;
    }
}
