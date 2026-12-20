// Fixed-point sampling, including an out-of-range palette entry partway
// through a row. The exception must see the exact updated local variables.
public class SamplingTest {
    static int sample(byte[] src, int[] palette, int[] dst, int index,
                      int count, int limit, int pos, int step) {
        try {
            while (--count >= limit) {
                --index;
                dst[index] = palette[src[pos >> 8] & 255];
                pos += step;
            }
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println(index);
            System.out.println(count);
        }
        return pos;
    }

    static void direct(int[] src, int[] dst, int index, int count,
                       int limit, int pos, int step) {
        while (--count >= limit) {
            ++index;
            dst[index] = src[pos >> 8];
            pos += step;
        }
    }

    static int math(int a, int b, int c, int d, int x, int y, int z) {
        return (x - y) * z / 1024;
    }

    public static void main(String[] args) {
        byte[] source = { 0, 1, 2, -1 };
        int[] palette = { 4, 5, 6 };
        int[] row = new int[8];
        System.out.println(sample(source, palette, row, 8, 8, 0, 0, 128));
        for (int i = 0; i < row.length; i++) System.out.print(row[i]);
        System.out.println();
        int[] large = new int[9000];
        direct(palette, large, -1, 9000, 0, 256, 0);
        System.out.println(large[8999]);
        System.out.println(math(0,0,0,0, -2051, 2, 1));
        System.out.println(math(0,0,0,0, 0x7fffffff, -1, 3));
    }
}
