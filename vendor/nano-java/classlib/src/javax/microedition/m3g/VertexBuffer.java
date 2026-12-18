package javax.microedition.m3g;

public class VertexBuffer extends Object3D {
    VertexArray pos,colors,uv,normals;
    final float[] xyz=new float[4],st=new float[4];
    private int color=0xffffffff;
    public int getVertexCount(){
        VertexArray a=pos!=null?pos:colors!=null?colors:uv!=null?uv:normals;
        return a==null?0:a.count;
    }
    private void check(VertexArray a,int min,int max){
        if(a!=null&&(a.size<min||a.size>max||(getVertexCount()!=0&&a.count!=getVertexCount())))
            throw new IllegalArgumentException();
    }
    private void bias(float[] dst,float scale,float[] src,int n){
        dst[0]=scale;
        for(int i=0;i<3;i++)dst[i+1]=i<n&&src!=null?src[i]:0;
    }
    public void setPositions(VertexArray a,float scale,float[] offset){
        check(a,3,3);bias(xyz,scale,offset,a==null?0:3);pos=a;
    }
    public VertexArray getPositions(float[] out){
        if(pos!=null&&out!=null)System.arraycopy(xyz,0,out,0,4);return pos;
    }
    public void setTexCoords(int unit,VertexArray a,float scale,float[] offset){
        if(unit!=0)throw new IndexOutOfBoundsException();
        check(a,2,3);bias(st,scale,offset,a==null?0:a.size);uv=a;
    }
    public VertexArray getTexCoords(int unit,float[] out){
        if(unit!=0)throw new IndexOutOfBoundsException();
        if(uv!=null&&out!=null)System.arraycopy(st,0,out,0,uv.size+1);return uv;
    }
    public void setColors(VertexArray a){check(a,3,4);colors=a;}
    public VertexArray getColors(){return colors;}
    public void setNormals(VertexArray a){check(a,3,3);normals=a;}
    public VertexArray getNormals(){return normals;}
    public void setDefaultColor(int c){color=c;}
    public int getDefaultColor(){return color;}
    public int getReferences(Object3D[] refs){
        int n=reference(refs,0,pos);
        n=reference(refs,n,normals);
        n=reference(refs,n,colors);
        return reference(refs,n,uv);
    }
}
