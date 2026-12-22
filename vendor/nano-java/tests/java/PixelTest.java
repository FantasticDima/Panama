import com.nokia.mid.ui.*;
import javax.microedition.lcdui.*;

public class PixelTest {
    static void regionAlpha() {
        int[] pixels = new int[20];
        for (int i = 0; i < pixels.length; i++) pixels[i] = (i * 11 << 24) | 0xffffff;
        Image src = Image.createRGBImage(pixels, 5, 4, true);
        int[][] order = {
            {6,7,8,11,12,13}, {11,12,13,6,7,8}, {8,7,6,13,12,11}, {13,12,11,8,7,6},
            {6,11,7,12,8,13}, {11,6,12,7,13,8}, {8,13,7,12,6,11}, {13,8,12,7,11,6}
        };
        int[] out = new int[6];
        for (int tr = 0; tr < 8; tr++) {
            Image crop = Image.createImage(src, 1, 1, 3, 2, tr);
            int w = tr < 4 ? 3 : 2;
            crop.getRGB(out, 0, w, 0, 0, w, 6 / w);
            for (int i = 0; i < 6; i++)
                if (out[i] != pixels[order[tr][i]]) throw new RuntimeException("region alpha");
        }
    }

    public static void main(String[] args) {
        regionAlpha();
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
