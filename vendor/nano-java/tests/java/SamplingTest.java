// Fixed-point sampling, including an out-of-range palette entry partway
// through a row. The exception must see the exact updated local variables.
public class SamplingTest {
    static int[] output;

    static void expand(int unused, byte[] input, int pos, int count, int[] colors, int index) {
        try {
            while (--count >= 0) output[index++] = colors[input[pos++] & 255];
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println(index + ":" + pos + ":" + count);
        }
    }

    static void stretch(int[] dst, byte[] src, int[] colors, int stride, int pitch,
                        int step, int limit, int out) {
        int pos = 0, index = -pitch, previous = -1, color = 0;
        int i = 0;
        try {
            for (; i < limit; i++) {
                int column = pos >> 8;
                if (previous != column) {
                    index += (column - previous) * pitch;
                    color = colors[src[index] & 255];
                    previous = column;
                }
                dst[out] = color;
                out += stride;
                pos += step;
            }
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println(i + ":" + out + ":" + index + ":" + previous + ":" + color);
        }
    }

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

    static void mirror(int[] src, int w, int h, int count, int[] dst, int index, int pos) {
        try {
            while (--count >= 0) dst[--index] = src[pos++];
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println(index + ":" + pos + ":" + count);
        }
    }

    static int math(int a, int b, int c, int d, int x, int y, int z) {
        return (x - y) * z / 1024;
    }

    static int ranges(int a, int b, int c, int d, int start) {
        int sum = 0;
        while (start < -8) {
            if (start != -12) sum += start;
            start++;
        }
        for (; start < 12; start++) {
            if (start == -1) continue;
            if (start != 3) sum += start;
        }
        return sum;
    }

    static void clear(int[] dst, int step, int a, int b, int index, int count) {
        try {
            while (count >= 0) {
                dst[index] = 0;
                index -= step;
                count--;
            }
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println(index + ":" + count);
        }
    }

    static void translate(short[] src, int a, int b, int c, int offset) {
        int x = 0, y = 0, z = 0;
        try {
            x = src[0] + offset;
            y = src[2] + offset;
            z = src[6] + offset;
            System.out.println(x + ":" + y + ":" + z);
            x = src[1] + offset;
            y = src[7] + offset;
            z = src[9] + offset;
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.print("partial ");
        }
        System.out.println(x + ":" + y + ":" + z);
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
        int[] overlap = {1, 2, 3, 4, 5, 6};
        mirror(overlap, 0, 0, 6, overlap, 6, 0);
        for (int i = 0; i < overlap.length; i++) System.out.print(overlap[i]);
        System.out.println();
        mirror(palette, 0, 0, 5, row, 5, 0);
        int[] full = new int[256];
        full[255] = 9;
        System.out.println(sample(source, full, row, 4, 4, 0, 768, -256));
        System.out.println(row[3]);
        output = row;
        expand(0, source, 0, 4, palette, 0);
        expand(0, source, 0, 4, full, 6);
        stretch(row, source, palette, -1, 1, 128, 8, 7);
        for (int i = 0; i < row.length; i++) System.out.print(row[i]);
        System.out.println();
        stretch(large, source, full, 1, 1, 0, 9000, 0);
        System.out.println(large[8999]);
        // A zero-trip loop cannot dereference a null array. A first-pixel
        // failure must expose both pre-decrements, even after a cache hit.
        System.out.println(sample(null, null, null, 0, 0, 0, 123, 1));
        System.out.println(sample(source, palette, row, 0, 2, 0, 256, 1));
        System.out.println(ranges(0, 0, 0, 0, -14));
        short[] coords = { -7, 2, 1, 3, 0, 0, 9, 8, 7, -6 };
        translate(coords, 0, 0, 0, 1);
        translate(new short[3], 0, 0, 0, 17);
        translate(new short[8], 0, 0, 0, -12);
        clear(null, 1, 0, 0, 0, -1);
        clear(large, 1, 0, 0, 8999, 9001);
        System.out.println(large[8999]);
        clear(row, -2, 0, 0, 1, 5);
        for (int i = 0; i < row.length; i++) System.out.print(row[i]);
        System.out.println();
    }
}
