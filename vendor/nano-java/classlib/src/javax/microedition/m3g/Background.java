package javax.microedition.m3g;

public class Background extends Object3D {
    private int color;
    private boolean clearColor=true,clearDepth=true;
    public int getColor(){return color;}
    public void setColor(int c){color=c;}
    public void setColorClearEnable(boolean b){clearColor=b;}
    public boolean isColorClearEnabled(){return clearColor;}
    public void setDepthClearEnable(boolean b){clearDepth=b;}
    public boolean isDepthClearEnabled(){return clearDepth;}
}
