import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.game.Sprite;
import javax.microedition.lcdui.game.TiledLayer;

/** Exercise all pairs of MIDP transformations on asymmetric atlas frames. */
public class CollisionBench
{
    public static void main(String[] args)
    {
        int[] data = new int[64 * 48];
        for (int i = 0; i < data.length; i++)
            if ((i * 37 + i / 64 * 13) % 89 < 4) data[i] = 0xffffffff;
        Image atlas = Image.createRGBImage(data, 64, 48, true);
        Sprite a = new Sprite(atlas, 32, 24), b = new Sprite(atlas, 32, 24);
        TiledLayer t = new TiledLayer(3, 3, atlas, 32, 24);
        t.fillCells(0, 0, 3, 3, t.createAnimatedTile(4));
        int hash = 0, hits = 0;
        long start = System.currentTimeMillis();
        for (int i = 0; i < 4096; i++) {
            a.setTransform(i & 7);
            b.setTransform((i >> 3) & 7);
            a.setFrame((i >> 5) & 3);
            b.setFrame((i >> 7) & 3);
            a.setPosition(i % 37 - 5, i % 29 - 6);
            b.setPosition(12, 9);
            int result = (a.collidesWith(b, true) ? 1 : 0) |
                         (a.collidesWith(atlas, 9, 13, true) ? 2 : 0) |
                         (a.collidesWith(t, true) ? 4 : 0);
            if (result != 0) hits++;
            hash = hash * 31 + result;
        }
        System.out.println("12288 checks: " + (System.currentTimeMillis() - start) + " ms, hits " +
                           hits + ", hash " + hash);
    }
}
