import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.media.Manager;
import javax.microedition.midlet.MIDlet;

/** Force multiple audio ring wraps without a single present or sleep. */
public class MixerTest extends MIDlet {
    protected void startApp() {
        Display.getDisplay(this).setCurrent(new Canvas() {
            protected void paint(Graphics g) {
                try {
                    Manager.playTone(60, 3000, 30);
                } catch (Exception e) {
                    throw new RuntimeException(e.toString());
                }
                int x = 1;
                for (int i = 0; i < 400000; i++) x = x * 31 + i;
                g.setColor(x & 0xffffff);
                g.fillRect(0, 0, getWidth(), getHeight());
            }
        });
    }

    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}
}
