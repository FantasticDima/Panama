package javax.microedition.m3g;

public class CompositingMode extends Object3D {
    public static final int ALPHA=64, ALPHA_ADD=65, MODULATE=66, MODULATE_X2=67, REPLACE=68;
    private boolean test=true, depth=true, color=true, alpha=true;
    private int blending=REPLACE;
    private float threshold, factor, units;

    public void setDepthTestEnable(boolean b) { test=b; }
    public boolean isDepthTestEnabled() { return test; }
    public void setDepthWriteEnable(boolean b) { depth=b; }
    public boolean isDepthWriteEnabled() { return depth; }
    public void setColorWriteEnable(boolean b) { color=b; }
    public boolean isColorWriteEnabled() { return color; }
    public void setAlphaWriteEnable(boolean b) { alpha=b; }
    public boolean isAlphaWriteEnabled() { return alpha; }
    public void setBlending(int mode) {
        if (mode<ALPHA || mode>REPLACE) throw new IllegalArgumentException();
        blending=mode;
    }
    public int getBlending() { return blending; }
    public void setAlphaThreshold(float value) {
        if (value<0 || value>1) throw new IllegalArgumentException();
        threshold=value;
    }
    public float getAlphaThreshold() { return threshold; }
    public void setDepthOffset(float f,float u) { factor=f; units=u; }
    public float getDepthOffsetFactor() { return factor; }
    public float getDepthOffsetUnits() { return units; }
}
