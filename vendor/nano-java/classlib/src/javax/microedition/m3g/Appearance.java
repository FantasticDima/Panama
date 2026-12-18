package javax.microedition.m3g;

public class Appearance extends Object3D {
    private PolygonMode polygon;
    private Texture2D texture;
    public void setPolygonMode(PolygonMode p){polygon=p;}
    public PolygonMode getPolygonMode(){return polygon;}
    public void setTexture(int unit,Texture2D t){
        if(unit!=0)throw new IndexOutOfBoundsException();texture=t;
    }
    public Texture2D getTexture(int unit){
        if(unit!=0)throw new IndexOutOfBoundsException();return texture;
    }
}
