package javax.microedition.m3g;

public class Light extends Node {
    public static final int AMBIENT=128, DIRECTIONAL=129, OMNI=130, SPOT=131;
    private int mode=DIRECTIONAL, color=0xffffff;
    private float intensity=1, constant=1, linear, quadratic, angle=45, exponent;

    public void setMode(int value) {
        if (value<AMBIENT || value>SPOT) throw new IllegalArgumentException();
        mode=value;
    }
    public int getMode() { return mode; }
    public void setIntensity(float value) { intensity=value; }
    public float getIntensity() { return intensity; }
    public void setColor(int value) { color=value & 0xffffff; }
    public int getColor() { return color; }
    public void setAttenuation(float c,float l,float q) {
        if (c<0 || l<0 || q<0 || c+l+q==0) throw new IllegalArgumentException();
        constant=c; linear=l; quadratic=q;
    }
    public float getConstantAttenuation() { return constant; }
    public float getLinearAttenuation() { return linear; }
    public float getQuadraticAttenuation() { return quadratic; }
    public void setSpotAngle(float value) {
        if (value<0 || value>90) throw new IllegalArgumentException();
        angle=value;
    }
    public float getSpotAngle() { return angle; }
    public void setSpotExponent(float value) {
        if (value<0 || value>128) throw new IllegalArgumentException();
        exponent=value;
    }
    public float getSpotExponent() { return exponent; }
}
