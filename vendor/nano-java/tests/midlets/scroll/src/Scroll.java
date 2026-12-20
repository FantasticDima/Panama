import javax.microedition.lcdui.*;
import javax.microedition.lcdui.game.*;
import javax.microedition.midlet.MIDlet;

/** Uncapped 240x320 scrolling workload with partial tiles and masked sprites. */
public class Scroll extends MIDlet {
    protected void startApp() {
        Display.getDisplay(this).setCurrent(new Scene());
    }

    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}

    static class Scene extends Canvas {
        private final TiledLayer map;
        private final Image sprite;
        private int frame;

        Scene() {
            setFullScreenMode(true);
            Image atlas = Image.createImage(64, 32);
            Graphics g = atlas.getGraphics();
            for (int i = 0; i < 32; i++) {
                g.setColor(0x102040 + i * 0x030605);
                g.fillRect(i % 8 * 8, i / 8 * 8, 8, 8);
            }
            map = new TiledLayer(32, 42, atlas, 8, 8);
            for (int y = 0; y < 42; y++)
                for (int x = 0; x < 32; x++)
                    map.setCell(x, y, (x * 7 + y * 13) % 32 + 1);
            int[] mask = new int[24 * 24];
            for (int i = 0; i < mask.length; i++) {
                int x = i % 24 - 12, y = i / 24 - 12;
                if (x*x + y*y < 100) mask[i] = 0xfffedc50 + x * 2;
            }
            sprite = Image.createRGBImage(mask, 24, 24, true);
        }

        protected void paint(Graphics g) {
            map.setPosition(-(frame % 16), -(frame * 3 % 16));
            map.paint(g);
            for (int i = 0; i < 48; i++)
                g.drawImage(sprite, (i*37 + frame*3) % 252 - 12, (i*59 + frame) % 332 - 12, 0);
            frame++;
            repaint();
        }
    }
}
