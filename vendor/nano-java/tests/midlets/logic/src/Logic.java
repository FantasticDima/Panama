import javax.microedition.lcdui.*;
import javax.microedition.midlet.MIDlet;

/** Java-only movement, proximity and scoring. No sprites, tiles or M3G. */
public class Logic extends MIDlet {
    protected void startApp() {
        Display.getDisplay(this).setCurrent(new Field());
    }

    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}

    static class Actor {
        int x, y, vx, vy;
        Actor(int seed) {
            x = seed * 31 % 236;
            y = seed * 41 % 316;
            vx = seed % 7 - 3;
            vy = seed % 11 - 5;
        }
        void move() {
            if (x + vx < 0 || x + vx >= 236) vx = -vx;
            if (y + vy < 0 || y + vy >= 316) vy = -vy;
            x += vx;
            y += vy;
        }
        int distance(Actor other) {
            int dx = x - other.x, dy = y - other.y;
            return dx * dx + dy * dy;
        }
    }

    static class Field extends Canvas {
        private final Actor[] actors = new Actor[128];
        private long score;
        Field() {
            setFullScreenMode(true);
            for (int i = 0; i < actors.length; i++) actors[i] = new Actor(i);
        }
        protected void paint(Graphics g) {
            for (int tick = 0; tick < 4; tick++) {
                for (int i = 0; i < actors.length; i++) {
                    Actor a = actors[i];
                    a.move();
                    for (int j = 1; j <= 4; j++) {
                        int distance = a.distance(actors[(i + j * 7) & 127]);
                        if (distance < 4096) score += 4096 - distance;
                    }
                }
            }
            g.setColor((int)score);
            g.fillRect(0, 0, 240, 320);
            g.setColor(0xffffff);
            for (int i = 0; i < actors.length; i++)
                g.fillRect(actors[i].x, actors[i].y, 4, 4);
            repaint();
        }
    }
}
