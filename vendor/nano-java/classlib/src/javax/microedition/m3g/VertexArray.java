package javax.microedition.m3g;

public class VertexArray extends Object3D {
    final int count,size,type;
    private final short[] data;
    public VertexArray(int n,int components,int bytes){
        if(n<1||n>65535||components<2||components>4||(bytes!=1&&bytes!=2))
            throw new IllegalArgumentException();
        count=n;size=components;type=bytes;data=new short[n*size];
    }
    public int getVertexCount(){return count;}
    public int getComponentCount(){return size;}
    public int getComponentType(){return type;}
    int at(int i,int j){return j<size?data[i*size+j]:0;}
    private void check(int first,int n,int bytes,int length){
        if(type!=bytes)throw new IllegalStateException();
        if(n<0||first<0||first>count-n)throw new IndexOutOfBoundsException();
        if(length<n*size)throw new IllegalArgumentException();
    }
    public void set(int first,int n,short[] v){
        check(first,n,2,v.length);System.arraycopy(v,0,data,first*size,n*size);
    }
    public void set(int first,int n,byte[] v){
        check(first,n,1,v.length);for(int i=0;i<n*size;i++)data[first*size+i]=v[i];
    }
    public void get(int first,int n,short[] v){
        check(first,n,2,v.length);System.arraycopy(data,first*size,v,0,n*size);
    }
    public void get(int first,int n,byte[] v){
        check(first,n,1,v.length);for(int i=0;i<n*size;i++)v[i]=(byte)data[first*size+i];
    }
}
