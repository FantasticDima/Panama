import com.nokia.mid.ui.*;
import javax.microedition.lcdui.*;

public class PixelTest {
    public static void main(String[] args) {
        Image img = Image.createImage(42, 48);
        Graphics g = img.getGraphics();
        g.translate(2, 1);
        g.setClip(1, 2, 36, 40);
        DirectGraphics dg = DirectUtils.getDirectGraphics(g);
        short[] pixels = new short[44 * 32];
        int[] rgb = new int[pixels.length];
        for (int i = 0; i < pixels.length; i++) {
            pixels[i] = (short)(i * 197);
            rgb[i] = i * 31415927;
        }
        int[] formats = {444, 4444, 555, 1555, 565, 888, 8888};
        int[] result = new int[42 * 48];
        int hash = 0;
        for (int f = 0; f < formats.length; f++) {
            for (int i = 0; i < 16; i++) {
                int op = i % 4 * 90 | ((i & 4) != 0 ? DirectGraphics.FLIP_HORIZONTAL : 0);
                boolean alpha = i < 8;
                int scan = alpha ? -44 : 44, off = alpha ? 31 * 44 : 0;
                if (f < 5) dg.drawPixels(pixels, alpha, off, scan, -1, 0, 41, 32, op, formats[f]);
                else dg.drawPixels(rgb, alpha, off, scan, -1, 0, 41, 32, op, formats[f]);
                img.getRGB(result, 0, 42, 0, 0, 42, 48);
                for (int j = 0; j < result.length; j++) hash = 31 * hash + result[j];
            }
        }
        System.out.println(hash);
    }
}
