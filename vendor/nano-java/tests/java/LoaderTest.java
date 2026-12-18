import java.io.IOException;
import javax.microedition.lcdui.Image;
import javax.microedition.m3g.*;

public class LoaderTest {
    private static void check(boolean ok,String message) {
        if (!ok) throw new RuntimeException(message);
    }

    public static void main(String[] args) throws IOException {
        Object3D[] roots=Loader.load("/scene.m3g");
        check(roots.length==1 && roots[0] instanceof World,"root objects");
        World world=(World)roots[0];
        Mesh mesh=(Mesh)world.find(42);
        check(world.getChildCount()==3 && mesh!=null,"scene graph");
        Image image=Image.createImage(64,64);
        Graphics3D g=Graphics3D.getInstance();
        g.bindTarget(image.getGraphics());
        g.render(world);
        check(g.getLightCount()==1 && MeshTest.pixel(image,32,32)==0xff0000,"lit mesh");
        check(MeshTest.pixel(image,10,10)==0,"camera");
        Light light=(Light)world.getChild(2);
        light.setOrientation(180,0,1,0);
        g.render(world);
        check(MeshTest.pixel(image,32,32)==0,"rotated light");
        light.setMode(Light.AMBIENT);
        Appearance a=mesh.getAppearance(0);
        a.getMaterial().setUserID(121);
        check(world.find(121)==a.getMaterial(),"material lookup");
        a.getMaterial().setColor(Material.AMBIENT,0x00ff00);
        CompositingMode cm=new CompositingMode();
        a.setCompositingMode(cm);
        cm.setBlending(CompositingMode.ALPHA);
        mesh.setAlphaFactor(.5f);
        g.render(world);
        int green=MeshTest.pixel(image,32,32)>>8;
        check(green>=120 && green<=136,"ambient alpha");
        for (int x=18;x<46;x++)
            check(MeshTest.pixel(image,x,32)==(green<<8),"shared edge");
        cm.setAlphaThreshold(.75f);
        g.render(world);
        check(MeshTest.pixel(image,32,32)==0,"alpha threshold");
        g.releaseTarget();

        byte[] raw=nanojava.Resources.read("scene.m3g");
        byte[] prefixed=new byte[raw.length+7];
        System.arraycopy(raw,0,prefixed,7,raw.length);
        check(Loader.load(prefixed,7).length==1,"offset");
        prefixed[prefixed.length-5]^=1;
        try {
            Loader.load(prefixed,7);
            throw new RuntimeException("accepted damaged section");
        } catch (IOException expected) {}
        try {
            Loader.load(new byte[8],0);
            throw new RuntimeException("accepted bad identifier");
        } catch (IOException expected) {}
        System.out.println("loader OK");
    }
}
