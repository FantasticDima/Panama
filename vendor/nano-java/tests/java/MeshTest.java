import javax.microedition.lcdui.*;
import javax.microedition.m3g.*;

public class MeshTest {
    static int pixel(Image image,int x,int y){
        int[] rgb=new int[1];
        image.getRGB(rgb,0,1,x,y,1,1);
        return rgb[0]&0xffffff;
    }
    static void expect(boolean b){if(!b)throw new RuntimeException("mesh test failed");}
    public static void main(String[] args){
        Image image=Image.createImage(64,64);
        Graphics g=image.getGraphics();
        g.setClip(8,8,48,48);
        Graphics3D r=Graphics3D.getInstance();
        r.bindTarget(g);
        Camera camera=new Camera();
        camera.setPerspective(90,1,1,10);
        camera.setTranslation(0,0,2);
        World world=new World();
        world.addChild(camera);world.setActiveCamera(camera);
        VertexArray positions=new VertexArray(4,3,1);
        positions.set(0,4,new byte[]{-1,-1,0,1,-1,0,-1,1,0,1,1,0});
        VertexBuffer vb=new VertexBuffer();vb.setPositions(positions,1,null);
        vb.setDefaultColor(0xffff0000);
        IndexBuffer ib=new TriangleStripArray(0,new int[]{4});
        Appearance a=new Appearance();
        Mesh mesh=new Mesh(vb,ib,a);
        world.addChild(mesh);
        r.render(world);
        expect(pixel(image,27,27)==0xff0000&&pixel(image,38,38)==0xff0000);
        vb.setDefaultColor(0xff00ff00);
        Transform t=new Transform();t.postTranslate(0,0,-2);t.postScale(6,6,6);
        r.render(vb,ib,a,t);
        expect(pixel(image,24,24)==0xff0000&&pixel(image,10,10)==0xff00);
        expect(pixel(image,7,10)==0xffffff&&pixel(image,56,10)==0xffffff);
        VertexArray uv=new VertexArray(4,2,1);
        uv.set(0,4,new byte[]{0,0,1,0,0,1,1,1});vb.setTexCoords(0,uv,1,null);
        Texture2D tex=new Texture2D(new Image2D(Image2D.RGB,2,1,new byte[]{0,0,-1,-1,-1,0}));
        tex.setBlending(Texture2D.FUNC_REPLACE);a.setTexture(0,tex);
        r.clear(null);r.render(vb,ib,a,null);
        expect(pixel(image,26,32)==255&&pixel(image,39,32)==0xffff00);
        r.releaseTarget();
        System.out.println("mesh OK");
    }
}
