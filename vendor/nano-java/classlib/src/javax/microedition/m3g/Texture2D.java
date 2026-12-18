package javax.microedition.m3g;

public class Texture2D extends Transformable {
    public static final int FILTER_BASE_LEVEL=208,FILTER_LINEAR=209,FILTER_NEAREST=210;
    public static final int FUNC_ADD=224,FUNC_BLEND=225,FUNC_DECAL=226;
    public static final int FUNC_MODULATE=227,FUNC_REPLACE=228,WRAP_CLAMP=240,WRAP_REPEAT=241;
    private Image2D image;
    private int s=WRAP_REPEAT,t=WRAP_REPEAT,blend=FUNC_MODULATE;
    private int level=FILTER_BASE_LEVEL,filter=FILTER_NEAREST,blendColor;
    public void setFiltering(int l,int f){
        if(l<208||l>210||f<209||f>210)throw new IllegalArgumentException();
        level=l;filter=f;
    }
    public int getLevelFilter(){return level;}
    public int getImageFilter(){return filter;}
    public void setBlendColor(int c){blendColor=c&0xffffff;}
    public int getBlendColor(){return blendColor;}
    public Texture2D(Image2D img){setImage(img);}
    public Image2D getImage(){return image;}
    public int getReferences(Object3D[] refs){return reference(refs,0,image);}
    public void setImage(Image2D img){if(img==null)throw new NullPointerException();image=img;}
    public void setWrapping(int a,int b){
        if((a!=240&&a!=241)||(b!=240&&b!=241))throw new IllegalArgumentException();
        s=a;t=b;
    }
    public int getWrappingS(){return s;}
    public int getWrappingT(){return t;}
    public void setBlending(int mode){
        if(mode<FUNC_ADD||mode>FUNC_REPLACE)throw new IllegalArgumentException();
        blend=mode;
    }
    public int getBlending(){return blend;}
}
