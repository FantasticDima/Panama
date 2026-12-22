import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

public class GraphicsStateTest {
    static void fill(Graphics g, int x, int y, int w, int h) {
        g.fillRect(x, y, w, h);
    }

    public static void main(String[] args) {
        Image image = Image.createImage(8, 8);
        Graphics g = image.getGraphics();
        g.translate(2, 1);
        g.setClip(0, 0, 0, 0);
        g.setClip(-1, -2, 9, 6);
        g.clipRect(1, 1, 3, 5);
        g.setColor(0x55ff0000);
        if (g.getColor() != 0xff0000 || g.getClipX() != 1 || g.getClipY() != 1 ||
            g.getClipWidth() != 3 || g.getClipHeight() != 3)
            throw new RuntimeException("translated clip");
        fill(g, -2, -1, 8, 8);
        g.setColor(0, 0, 255);
        fill(g, -2, -1, 8, 8);
        g.setColor(0xff0000);
        fill(g, -2, -1, 8, 8);
        try {
            fill(null, -2, -1, 8, 8);
            throw new RuntimeException("null receiver");
        } catch (NullPointerException expected) {}
        g.clipRect(0, 0, -1, 4);
        g.setColor(0, 0, 255);
        g.fillRect(-2, -1, 8, 8);
        int[] pixels = new int[64];
        image.getRGB(pixels, 0, 8, 0, 0, 8, 8);
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                boolean red = x >= 3 && x < 6 && y >= 2 && y < 5;
                if (pixels[y * 8 + x] != (red ? 0xffff0000 : 0xffffffff))
                    throw new RuntimeException("unexpected pixel");
            }
        }
        System.out.println("graphics state OK");
    }
}
