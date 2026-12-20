import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.game.TiledLayer;

/** Fixed work, no display or frame cap. Run against both classlib/runtime pairs. */
public class TileBench
{
    public static void main(String[] args)
    {
        Image atlas = Image.createImage(32, 8);
        Graphics brush = atlas.getGraphics();
        for (int i = 0; i < 4; i++) {
            brush.setColor(0x224466 * (i + 1));
            brush.fillRect(8 * i, 0, 8, 8);
        }
        TiledLayer layer = new TiledLayer(40, 50, atlas, 8, 8);
        int animated = layer.createAnimatedTile(1);
        for (int y = 0; y < 50; y++)
            for (int x = 0; x < 40; x++)
                layer.setCell(x, y, (x + y) % 5 == 0 ? animated : 1 + (x + y) % 4);
        Image screen = Image.createImage(240, 320);
        Graphics g = screen.getGraphics();
        int[] sample = new int[1];
        int hash = 0;
        long start = System.currentTimeMillis();
        for (int i = 0; i < 1500; i++) {
            layer.setAnimatedTile(animated, 1 + i % 4);
            layer.setPosition(-(i % 80), -(i % 61));
            layer.paint(g);
            screen.getRGB(sample, 0, 1, i % 240, i % 320, 1, 1);
            hash = 31 * hash + sample[0];
        }
        System.out.println("1500 frames: " + (System.currentTimeMillis() - start) + " ms, hash " +
                           hash);
    }
}
