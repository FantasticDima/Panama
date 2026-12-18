package javax.microedition.m3g;

public class Texture2D extends Transformable {
    public static final int FILTER_BASE_LEVEL=208,FILTER_LINEAR=209,FILTER_NEAREST=210;
    public static final int FUNC_MODULATE=227,FUNC_REPLACE=228,WRAP_CLAMP=240,WRAP_REPEAT=241;
    private Image2D image;
    private int s=WRAP_REPEAT,t=WRAP_REPEAT,blend=FUNC_MODULATE;
    public Texture2D(Image2D img){setImage(img);}
    public Image2D getImage(){return image;}
    public void setImage(Image2D img){if(img==null)throw new NullPointerException();image=img;}
    public void setWrapping(int a,int b){
        if((a!=240&&a!=241)||(b!=240&&b!=241))throw new IllegalArgumentException();
        s=a;t=b;
    }
    public int getWrappingS(){return s;}
    public int getWrappingT(){return t;}
    public void setBlending(int mode){
        if(mode!=FUNC_REPLACE&&mode!=FUNC_MODULATE)throw new IllegalArgumentException();
        blend=mode;
    }
    public int getBlending(){return blend;}
}
