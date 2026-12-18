import javax.microedition.lcdui.*;
import javax.microedition.lcdui.game.GameCanvas;
import javax.microedition.m3g.*;
import javax.microedition.midlet.MIDlet;

/** Hardware smoke test: six instances of a face loaded from the packaged scene. */
public class Prism extends MIDlet {
    private Preview preview;
    protected void startApp() {
        if (preview==null) {
            preview=new Preview();
            Display.getDisplay(this).setCurrent(preview);
            new Thread(preview).start();
        }
        preview.paused=false;
    }
    protected void pauseApp() { preview.paused=true; }
    protected void destroyApp(boolean unconditional) { preview.stopped=true; }
}

class Preview extends GameCanvas implements Runnable {
    volatile boolean paused, stopped;
    private final Group cube=new Group();
    private final int[] colors={0x25eed2,0xff784d,0x6996ff,0xffbf39,0xec669f,0x884cff};

    Preview() {
        super(true);
        setFullScreenMode(true);
    }

    private World scene() throws java.io.IOException {
        World world=(World)Loader.load("/scene.m3g")[0];
        Mesh face=(Mesh)world.find(42);
        world.removeChild(face);
        VertexBuffer vertices=face.getVertexBuffer();
        VertexArray uv=new VertexArray(4,2,1);
        uv.set(0,4,new byte[]{0,0,4,0,0,4,4,4});
        vertices.setTexCoords(0,uv,1,null);
        byte[] palette={-1,-1,-1,-89,-89,-89};
        Texture2D grid=new Texture2D(new Image2D(Image2D.RGB,2,2,new byte[]{0,1,1,0},palette));
        for (int i=0;i<6;i++) {
            Material material=new Material();
            material.setColor(Material.DIFFUSE,0xff000000|colors[i]);
            material.setColor(Material.EMISSIVE,(colors[i]&0xfcfcfc)>>2);
            Appearance style=new Appearance();
            style.setMaterial(material);
            style.setTexture(0,grid);
            Mesh side=new Mesh(vertices,face.getIndexBuffer(0),style);
            Transform pose=new Transform();
            if (i<4) pose.postRotate(i*90,0,1,0);
            else pose.postRotate(i==4 ? 90 : -90,1,0,0);
            pose.postTranslate(0,0,1);
            side.setTransform(pose);
            cube.addChild(side);
        }
        world.addChild(cube);
        Camera camera=world.getActiveCamera();
        camera.setTranslation(0,0,6);
        camera.setPerspective(48,(float)getWidth()/getHeight(),1,20);
        Background bg=new Background();
        bg.setColor(0xff10132a);
        world.setBackground(bg);
        return world;
    }

    public void run() {
        try {
            World world=scene();
            Graphics3D r=Graphics3D.getInstance();
            Graphics g=getGraphics();
            long start=System.currentTimeMillis();
            int angle=0,frames=0,fps=0;
            boolean hold=false,pressed=false;
            while (!stopped) {
                if (paused || !isShown()) { Thread.sleep(100); start=System.currentTimeMillis(); frames=0; continue; }
                boolean fire=(getKeyStates()&FIRE_PRESSED)!=0;
                if (fire && !pressed) hold=!hold;
                pressed=fire;
                if (!hold) angle=(int)(System.currentTimeMillis()/24%360);
                cube.setOrientation(angle,1,2,1);
                r.bindTarget(g);
                try { r.render(world); } finally { r.releaseTarget(); }
                g.setColor(0xffffff);
                g.drawString("PRISM    /    M3G",getWidth()/2,8,Graphics.TOP|Graphics.HCENTER);
                g.setColor(0x55efcf);
                g.drawString(fps+" FPS    A: "+(hold?"spin":"hold"),getWidth()/2,getHeight()-8,
                             Graphics.BOTTOM|Graphics.HCENTER);
                flushGraphics();
                frames++;
                long now=System.currentTimeMillis();
                if (now-start>=1000) {
                    fps=(int)(frames*1000L/(now-start));
                    frames=0;start=now;
                }
                Thread.yield();
            }
        } catch (Exception e) {
            throw new RuntimeException(e.toString());
        }
    }
}
