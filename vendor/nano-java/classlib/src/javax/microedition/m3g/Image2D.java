package javax.microedition.m3g;

import javax.microedition.lcdui.Image;

public class Image2D extends Object3D {
    public static final int ALPHA=96,LUMINANCE=97,LUMINANCE_ALPHA=98,RGB=99,RGBA=100;
    final int[] pixels;
    private final int width,height,format;
    private boolean mutable;
    public Image2D(int fmt,int w,int h){
        if(w<1||w>1024||h<1||h>1024||fmt<96||fmt>100)throw new IllegalArgumentException();
        width=w;height=h;format=fmt;pixels=new int[w*h];mutable=true;
    }
    public Image2D(int fmt,Object o){
        this(fmt,((Image)o).getWidth(),((Image)o).getHeight());
        ((Image)o).getRGB(pixels,0,width,0,0,width,height);
        if(fmt==RGB)for(int i=0;i<pixels.length;i++)pixels[i]|=0xff000000;
        mutable=false;
    }
    public Image2D(int fmt,int w,int h,byte[] data){
        this(fmt,w,h);set(0,0,w,h,data);mutable=false;
    }
    public Image2D(int fmt,int w,int h,byte[] indices,byte[] palette){
        this(fmt,w,h);
        int stride=fmt==RGBA?4:fmt==RGB?3:fmt==LUMINANCE_ALPHA?2:1;
        int n=palette.length/stride;
        if(n<1||n>256||n*stride!=palette.length||indices.length<w*h)
            throw new IllegalArgumentException();
        Image2D colors=new Image2D(fmt,n,1,palette);
        for(int i=0;i<w*h;i++){
            int index=indices[i]&255;
            if(index>=n)throw new IllegalArgumentException();
            pixels[i]=colors.pixels[index];
        }
        mutable=false;
    }
    public void set(int x,int y,int w,int h,byte[] data){
        if(!mutable)throw new IllegalStateException();
        if(x<0||y<0||w<1||h<1||x>width-w||y>height-h)throw new IllegalArgumentException();
        int p=0;
        for(int j=0;j<h;j++)for(int i=0;i<w;i++){
            int r=format==ALPHA?255:data[p++]&255;
            int g=format>=RGB?data[p++]&255:r,b=format>=RGB?data[p++]&255:r;
            int a=format==RGB||format==LUMINANCE?255:data[p++]&255;
            pixels[(y+j)*width+x+i]=(a<<24)|(r<<16)|(g<<8)|b;
        }
    }
    public boolean isMutable(){return mutable;}
    public int getWidth(){return width;}
    public int getHeight(){return height;}
    public int getFormat(){return format;}
}
