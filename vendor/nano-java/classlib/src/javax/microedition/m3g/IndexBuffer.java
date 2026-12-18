package javax.microedition.m3g;

public abstract class IndexBuffer extends Object3D {
    int[] indices;
    public int getIndexCount(){return indices.length;}
    public void getIndices(int[] out){System.arraycopy(indices,0,out,0,indices.length);}
}
