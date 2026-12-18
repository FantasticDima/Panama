package javax.microedition.m3g;

public class Fog extends Object3D {
    public static final int EXPONENTIAL=80, LINEAR=81;
    private int color, mode=LINEAR;
    private float near, far=1, density=1;

    public int getColor() { return color; }
    public void setColor(int value) { color=value & 0xffffff; }
    public int getMode() { return mode; }
    public void setMode(int value) {
        if (value!=EXPONENTIAL && value!=LINEAR) throw new IllegalArgumentException();
        mode=value;
    }
    public float getDensity() { return density; }
    public void setDensity(float value) {
        if (value<0) throw new IllegalArgumentException();
        density=value;
    }
    public void setLinear(float n,float f) { near=n; far=f; }
    public float getNearDistance() { return near; }
    public float getFarDistance() { return far; }
}
