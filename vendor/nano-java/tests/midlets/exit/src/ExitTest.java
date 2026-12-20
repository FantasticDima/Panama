import javax.microedition.lcdui.*;
import javax.microedition.media.Manager;
import javax.microedition.midlet.MIDlet;

public class ExitTest extends MIDlet {
    protected void startApp() {
        Display.getDisplay(this).setCurrent(new Canvas() {
            protected void paint(Graphics g) {
                g.fillRect(0,0,getWidth(),getHeight());
            }
            protected void keyPressed(int key) {
                if (key == -7) {
                    System.out.println("right soft key");
                    notifyDestroyed();
                }
            }
        });
        try {
            Manager.playTone(60,3000,30);
        } catch (Exception e) {
            throw new RuntimeException(e.toString());
        }
    }
    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}
}
