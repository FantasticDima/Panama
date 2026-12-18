package javax.microedition.m3g;

import java.io.IOException;
import java.util.Hashtable;
import java.util.Vector;
import javax.microedition.lcdui.Image;

/** Reader for self-contained, static JSR-184 1.0 files. */
public class Loader {
    private static final byte[] MAGIC = {-85,74,83,82,49,56,52,-69,13,10,26,10};
    private static final int MAX_SECTION = 4*1024*1024;
    private final Vector objects = new Vector();
    private final Vector roots = new Vector();
    private byte[] data;
    private int pos, end;

    private Loader() {}

    public static Object3D[] load(String name) throws IOException {
        byte[] bytes = nanojava.Resources.read(name.startsWith("/") ? name.substring(1) : name);
        if (bytes == null) throw new IOException("Missing resource: " + name);
        return load(bytes,0);
    }

    public static Object3D[] load(byte[] bytes,int offset) throws IOException {
        if (offset<0 || offset>=bytes.length) throw new IndexOutOfBoundsException();
        try {
            if ((bytes[offset]&255)==137) {
                Image image=Image.createImage(bytes,offset,bytes.length-offset);
                return new Object3D[]{new Image2D(Image2D.RGBA,image)};
            }
            return new Loader().parse(bytes,offset);
        } catch (RuntimeException e) {
            throw new IOException("Invalid M3G data: " + e);
        }
    }

    private static native boolean section(byte[] bytes,int start,int length,byte[] inflated);

    private Object3D[] parse(byte[] file,int start) throws IOException {
        data=file; pos=start; end=file.length;
        for (int i=0;i<MAGIC.length;i++) if (u8()!=(MAGIC[i]&255))
            throw new IOException("Unknown 3D file format");
        int limit=end;
        boolean header=true;
        while (pos<limit) {
            int base=pos, compression=u8(), length=i32(), size=i32();
            if (length<13 || length>limit-base || size<0 || size>MAX_SECTION ||
                compression>1 || (compression==0 && size!=length-13) || (header && compression!=0))
                throw new IOException("Invalid M3G section");
            byte[] expanded=compression==0 ? null : new byte[size];
            if (!section(file,base,length,expanded))
                throw new IOException("M3G checksum or compression error");
            if (expanded!=null) { data=expanded; pos=0; }
            int stop=pos+size;
            end=stop;
            if (header) {
                if (u8()!=0 || i32()!=size-5 || u8()!=1 || u8()!=0)
                    throw new IOException("Invalid M3G header");
                if (flag()) throw new IOException("External M3G references unsupported");
                int total=i32();
                if (total<base+length-start || total>file.length-start)
                    throw new IOException("Invalid M3G file length");
                limit=start+total;
                i32(); // approximate content size
                while (u8()!=0) {}
                if (pos!=stop) throw new IOException("Invalid M3G authoring field");
                header=false;
            } else while (pos<stop) {
                int type=u8(), len=count(1);
                end=pos+len;
                Object3D object=readObject(type);
                if (pos!=end) throw new IOException("Wrong M3G object length: "+type);
                objects.addElement(object);
                roots.addElement(object);
                end=stop;
            }
            data=file; pos=base+length; end=limit;
        }
        if (header || roots.size()==0) throw new IOException("Empty M3G file");
        Object3D[] result=new Object3D[roots.size()];
        roots.copyInto(result);
        return result;
    }

    private int u8() throws IOException {
        if (pos>=end) throw new IOException("Truncated M3G object");
        return data[pos++]&255;
    }
    private boolean flag() throws IOException {
        int b=u8();
        if (b>1) throw new IOException("Invalid M3G boolean");
        return b!=0;
    }
    private int u16() throws IOException { return u8() | (u8()<<8); }
    private int i32() throws IOException { return u16() | (u16()<<16); }
    private float f() throws IOException {
        float value=Float.intBitsToFloat(i32());
        if (Float.isNaN(value) || Float.isInfinite(value)) throw new IOException("Invalid M3G float");
        return value;
    }
    private int rgb() throws IOException { return (u8()<<16)|(u8()<<8)|u8(); }
    private int rgba() throws IOException { return rgb()|(u8()<<24); }
    private int count(int stride) throws IOException {
        int n=i32();
        if (n<0 || n>(end-pos)/stride) throw new IOException("Invalid M3G count");
        return n;
    }
    private byte[] bytes() throws IOException {
        byte[] b=new byte[count(1)];
        System.arraycopy(data,pos,b,0,b.length); pos+=b.length;
        return b;
    }
    private Object3D ref() throws IOException {
        int id=i32();
        if (id==0) return null;
        // Index 1 is the header. Each reference consumes a previously defined root.
        if (id<2 || id-2>=objects.size()) throw new IOException("Invalid M3G reference");
        Object3D o=(Object3D)objects.elementAt(id-2);
        roots.removeElement(o);
        return o;
    }
    private Transform matrix() throws IOException {
        Transform t=new Transform();
        for (int i=0;i<16;i++) t.m[i]=f();
        return t;
    }
    private float[] vector() throws IOException { return new float[]{f(),f(),f()}; }

    private Object3D readObject(int type) throws IOException {
        int id=i32();
        if (i32()!=0) throw new IOException("M3G animation tracks unsupported");
        int params=count(8);
        Hashtable user=params==0 ? null : new Hashtable();
        for (int i=0;i<params;i++) user.put(new Integer(i32()),bytes());

        // Mesh and texture constructors require references stored after their base fields.
        boolean node=type==5 || type==9 || type==12 || type==14 || type==22;
        float[] components=null;
        Transform general=null;
        if (node || type==17) {
            if (flag()) {
                components=new float[10];
                for (int i=0;i<10;i++) components[i]=f();
            }
            if (flag()) general=matrix();
        }
        boolean visible=true, pick=true;
        int alpha=255, scope=-1;
        if (node) {
            visible=flag(); pick=flag(); alpha=u8(); scope=i32();
            if (flag()) throw new IOException("M3G node alignment unsupported");
        }
        Object3D object=body(type);
        object.setUserID(id);
        object.setUserObject(user);
        if (components!=null) {
            float[] c=components;
            Transformable t=(Transformable)object;
            t.setTranslation(c[0],c[1],c[2]); t.setScale(c[3],c[4],c[5]);
            t.setOrientation(c[6],c[7],c[8],c[9]);
        }
        if (general!=null) ((Transformable)object).setTransform(general);
        if (node) {
            Node n=(Node)object;
            n.setRenderingEnable(visible); n.setPickingEnable(pick);
            n.setAlphaFactor(alpha/255f); n.setScope(scope);
        }
        return object;
    }

    private Object3D body(int type) throws IOException {
        switch (type) {
        case 3: {
            Appearance a=new Appearance();
            a.setLayer((byte)u8()); a.setCompositingMode((CompositingMode)ref());
            a.setFog((Fog)ref());
            a.setPolygonMode((PolygonMode)ref()); a.setMaterial((Material)ref());
            int n=count(4);
            for (int i=0;i<n;i++) {
                Texture2D texture=(Texture2D)ref();
                if (texture!=null) a.setTexture(i,texture);
            }
            return a;
        }
        case 4: {
            Background b=new Background();
            b.setColor(rgba());
            if (i32()!=0) throw new IOException("M3G background images unsupported");
            u8(); u8(); i32(); i32(); i32(); i32();
            b.setDepthClearEnable(flag()); b.setColorClearEnable(flag());
            return b;
        }
        case 5: {
            Camera c=new Camera();
            int mode=u8();
            if (mode==Camera.GENERIC) c.setGeneric(matrix());
            else if (mode==Camera.PERSPECTIVE) c.setPerspective(f(),f(),f(),f());
            else if (mode==Camera.PARALLEL) c.setParallel(f(),f(),f(),f());
            else throw new IOException("Invalid M3G camera");
            return c;
        }
        case 6: {
            CompositingMode c=new CompositingMode();
            c.setDepthTestEnable(flag()); c.setDepthWriteEnable(flag());
            c.setColorWriteEnable(flag()); c.setAlphaWriteEnable(flag());
            c.setBlending(u8()); c.setAlphaThreshold(u8()/255f);
            c.setDepthOffset(f(),f());
            return c;
        }
        case 7: {
            Fog fog=new Fog();
            fog.setColor(rgb()); fog.setMode(u8());
            if (fog.getMode()==Fog.LINEAR) fog.setLinear(f(),f());
            else fog.setDensity(f());
            return fog;
        }
        case 8: {
            PolygonMode p=new PolygonMode();
            p.setCulling(u8()); p.setShading(u8()); p.setWinding(u8());
            p.setTwoSidedLightingEnable(flag()); p.setLocalCameraLightingEnable(flag());
            p.setPerspectiveCorrectionEnable(flag());
            return p;
        }
        case 9: case 22: {
            Group g=type==22 ? new World() : new Group();
            int n=count(4);
            for (int i=0;i<n;i++) g.addChild((Node)ref());
            if (type==22) {
                ((World)g).setActiveCamera((Camera)ref());
                ((World)g).setBackground((Background)ref());
            }
            return g;
        }
        case 10: {
            int format=u8();
            boolean mutable=flag();
            int w=i32(), h=i32();
            if (mutable) return new Image2D(format,w,h);
            byte[] palette=bytes(), pixels=bytes();
            return palette.length==0 ? new Image2D(format,w,h,pixels) :
                new Image2D(format,w,h,pixels,palette);
        }
        case 11: {
            int encoding=u8(), width=encoding&127;
            if (width>2) throw new IOException("Invalid M3G index encoding");
            if (encoding<128) return new TriangleStripArray(index(width),indices(0));
            return new TriangleStripArray(indices(width),indices(0));
        }
        case 12: {
            Light light=new Light();
            light.setAttenuation(f(),f(),f()); light.setColor(rgb());
            light.setMode(u8()); light.setIntensity(f());
            light.setSpotAngle(f()); light.setSpotExponent(f());
            return light;
        }
        case 13: {
            Material m=new Material();
            m.setColor(Material.AMBIENT,rgb()); m.setColor(Material.DIFFUSE,rgba());
            m.setColor(Material.EMISSIVE,rgb()); m.setColor(Material.SPECULAR,rgb());
            m.setShininess(f()); m.setVertexColorTrackingEnable(flag());
            return m;
        }
        case 14: {
            VertexBuffer v=(VertexBuffer)ref();
            int n=count(8);
            IndexBuffer[] ib=new IndexBuffer[n];
            Appearance[] a=new Appearance[n];
            for (int i=0;i<n;i++) { ib[i]=(IndexBuffer)ref(); a[i]=(Appearance)ref(); }
            return new Mesh(v,ib,a);
        }
        case 17: {
            Texture2D t=new Texture2D((Image2D)ref());
            t.setBlendColor(rgb()); t.setBlending(u8());
            t.setWrapping(u8(),u8()); t.setFiltering(u8(),u8());
            return t;
        }
        case 20: return vertices();
        case 21: {
            VertexBuffer v=new VertexBuffer();
            v.setDefaultColor(rgba());
            VertexArray a=(VertexArray)ref();
            float[] bias=vector();
            v.setPositions(a,f(),bias);
            v.setNormals((VertexArray)ref()); v.setColors((VertexArray)ref());
            int n=count(20);
            for (int i=0;i<n;i++) {
                a=(VertexArray)ref(); bias=vector();
                float scale=f();
                if (a!=null) v.setTexCoords(i,a,scale,bias);
            }
            return v;
        }
        default: throw new IOException("Unsupported M3G object type: "+type);
        }
    }

    private int index(int width) throws IOException {
        return width==1 ? u8() : width==2 ? u16() : i32();
    }
    private int[] indices(int width) throws IOException {
        int[] values=new int[count(width==0 ? 4 : width)];
        for (int i=0;i<values.length;i++) values[i]=index(width);
        return values;
    }
    private VertexArray vertices() throws IOException {
        int width=u8(), size=u8(), encoding=u8(), n=u16();
        if (encoding>1 || (width!=1 && width!=2) || size<2 || size>4 || n*size*width>end-pos)
            throw new IOException("Invalid M3G vertex array");
        VertexArray a=new VertexArray(n,size,width);
        for (int i=0;i<n*size;i++) {
            int value=index(width);
            if (encoding==1 && i>=size) value+=a.data[i-size];
            a.data[i]=width==1 ? (byte)value : (short)value;
        }
        return a;
    }
}
