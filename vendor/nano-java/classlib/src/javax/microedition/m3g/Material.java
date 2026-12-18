package javax.microedition.m3g;

public class Material extends Object3D {
    public static final int AMBIENT=1024, DIFFUSE=2048, EMISSIVE=4096, SPECULAR=8192;
    private int ambient=0x333333, diffuse=0xffcccccc, emissive, specular;
    private boolean tracking;
    private float shine;

    public void setColor(int targets, int color) {
        if (targets==0 || (targets & ~(AMBIENT|DIFFUSE|EMISSIVE|SPECULAR))!=0)
            throw new IllegalArgumentException();
        if ((targets & DIFFUSE)!=0) diffuse=color;
        if ((targets & AMBIENT)!=0) ambient=color & 0xffffff;
        if ((targets & EMISSIVE)!=0) emissive=color & 0xffffff;
        if ((targets & SPECULAR)!=0) specular=color & 0xffffff;
    }
    public int getColor(int target) {
        switch (target) {
            case AMBIENT: return ambient;
            case DIFFUSE: return diffuse;
            case EMISSIVE: return emissive;
            case SPECULAR: return specular;
            default: throw new IllegalArgumentException();
        }
    }
    public void setShininess(float value) {
        if (value<0 || value>128) throw new IllegalArgumentException();
        shine=value;
    }
    public float getShininess() { return shine; }
    public void setVertexColorTrackingEnable(boolean value) { tracking=value; }
    public boolean isVertexColorTrackingEnabled() { return tracking; }
}
