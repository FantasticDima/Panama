package javax.microedition.m3g;

public class TriangleStripArray extends IndexBuffer {
    public TriangleStripArray(int first,int[] lengths){build(first,null,lengths);}
    public TriangleStripArray(int[] data,int[] lengths){
        if(data==null)throw new NullPointerException();
        build(0,data,lengths);
    }
    private void build(int first,int[] data,int[] lengths){
        int n=0;
        if(lengths.length==0)throw new IllegalArgumentException();
        for(int i=0;i<lengths.length;i++){
            if(lengths[i]<3||lengths[i]>Integer.MAX_VALUE/3-n)throw new IllegalArgumentException();
            n+=lengths[i];
        }
        if(data==null?(first<0||first>65536-n):data.length<n)throw new IndexOutOfBoundsException();
        indices=new int[(n-2*lengths.length)*3];
        int src=0,dst=0;
        for(int i=0;i<lengths.length;i++){
            for(int j=0;j<lengths[i]-2;j++){
                for(int k=0;k<3;k++){
                    int p=src+j+(k==2?2:k^(j&1));
                    int index=data==null?first+p:data[p];
                    if(index<0||index>65535)throw new IndexOutOfBoundsException();
                    indices[dst++]=index;
                }
            }
            src+=lengths[i];
        }
    }
}
