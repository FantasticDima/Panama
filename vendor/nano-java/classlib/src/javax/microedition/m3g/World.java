package javax.microedition.m3g;

public class World extends Group {
    private Camera camera;
    private Background background;
    public void setActiveCamera(Camera c){camera=c;}
    public Camera getActiveCamera(){return camera;}
    public void setBackground(Background b){background=b;}
    public Background getBackground(){return background;}
}
