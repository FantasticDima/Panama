// Cached field accesses must observe writes and preserve two-slot values.
public class FieldTest {
    static int[] table = { 7, 18, -9 };
    static short[] offsets = { -42, 17 };
    static int center = 120, scale = 200;
    static int[][] entries = new int[7][];
    byte[] bytes = { -1, 0, 42 };

    static boolean member(int a, int b, int c, int d, int value) {
        if (value == 1 || value == 4 || value == 8 || value == 15) return true;
        return false;
    }

    static int entry() {
        int v;
        if ((v = entries[6][1]) != -7) return v;
        return entries[6][3];
    }

    static int blend(int a, int b, int weight) {
        int mask = 0xff0000, result = 0;
        while (mask > 0) {
            result |= (((a & mask) * weight + (b & mask) * (256 - weight)) >> 8) & mask;
            mask >>= 8;
        }
        return result;
    }

    static int byteAt(int a, int b, int c, int d, FieldTest obj, int index) {
        return obj.bytes[index] & 255;
    }

    static int pick(short[] row, int a, int b, int c, short[][] rows, int index) {
        int value;
        try {
            if ((row = rows[index]) != null) {
                if ((value = row[0]) < 0) return -2;
                return value;
            }
            return -1;
        } catch (ArrayIndexOutOfBoundsException expected) {
            return row.length;
        }
    }

    static void points(int x, int z, int y, int a, int d, int b, int u, int w, int v) {
        x = center + x * scale / z;
        y = center - y * scale / z;
        a = center + a * scale / d;
        d = center - b * scale / d;
        z = center + u * scale / w;
        b = center - v * scale / w;
        System.out.println(x + ":" + y + ":" + a + ":" + d + ":" + z + ":" + b);
    }

    static int project(int x, int z, int y, int unused, int w, int d) {
        return (center + x * scale / z) + (center - w * scale / z)
                + (center + y * scale / d) + (center - w * scale / d);
    }

    static int interpolate(int i, int unused, int x, int base, int factor) {
        int a = table[i] - (table[i] - table[i+1]) * factor / 1024;
        int b = base + table[i] - (table[i] - table[i+1]) * factor / 1024;
        return a + b;
    }

    static int lerp(int start, int end, int n, int d) {
        return start + (end - start) * n / d;
    }

    static int vector(int i, int unused, int u, int v, int x, int y, int z) {
        int a = table[i] - (table[i] - table[i+1]) * x / 1024;
        int b = table[i] - (table[i] - table[i+1]) * y / 1024;
        int c = table[i] - (table[i] - table[i+1]) * z / 1024;
        int d = a + table[i] - (table[i] - table[i+1]) * z / 1024;
        int e = b + table[i] - (table[i] - table[i+1]) * x / 1024;
        int f = c + table[i] - (table[i] - table[i+1]) * y / 1024;
        a += -d + table[i] - (table[i] - table[i+1]) * y / 1024;
        b += -e + table[i] - (table[i] - table[i+1]) * z / 1024;
        c += -f + table[i] - (table[i] - table[i+1]) * x / 1024;
        return a * 10000 + b * 100 + c;
    }

    static int translate(short[] coords, int a, int b, int c, int shift) {
        int x = coords[1] + shift;
        int y = coords[6] + shift;
        return x + y;
    }

    static int delta(int i, int unused, int x, int y, int scale) {
        return (table[i] - table[i + 1]) * scale / 1024;
    }

    static int lookup(int a, int b, int c, int d, int index) {
        return offsets[index] + table[index];
    }

    static class Holder {
        static int value = read() + 7;
        static long total = 0x1234567800000000L;
        static Holder current;
        double weight;
        int index;
        int origin;
        int distance() { return index - origin; }
        int getIndex() { return index; }
        Holder self() { return this; }
    }

    static class Offset extends Holder {
        int getIndex() { return index + 10; }
        synchronized Holder self() { return this; }
    }

    static int guarded(Holder h) {
        if (Holder.current != null) return Holder.value;
        return h.getIndex();
    }

    static boolean inRange(int key, int value) {
        return key == -1 && value >= -17 || key == 2 && value < 13 ||
               key == 1 && value <= 9 || key == 4 && value != 40;
    }

    static int read() {
        return Holder.value;
    }

    static int flags(int value) {
        int result = 0;
        if ((scale & 4096) != 0) result++;
        if ((scale & -256) == 0) result += 2;
        if ((value & 8192) != 0) result += 4;
        if ((value & 1024) == 0) result += 8;
        return result;
    }

    static synchronized long accumulate(Holder h) {
        h.weight += 0.5;
        Holder.value += ++h.index;
        Holder.total += read();
        return Holder.total;
    }

    public static void main(String[] args) {
        Holder h = new Holder();
        int hits = 0;
        for (int k = -2; k <= 6; k++)
            for (int j = -50; j <= 50; j++)
                if (inRange(k, j)) hits++;
        System.out.println(hits);
        System.out.println(vector(0, 0, 0, 0, 1024, 512, -512));
        System.out.println(vector(1, 0, 0, 0, -31, 1024, Integer.MAX_VALUE));
        try {
            System.out.println(vector(2, 0, 0, 0, 0, 0, 0));
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println("vector index");
        }
        h.index = 4;
        System.out.println(guarded(h));
        System.out.println(guarded(h));
        h.index = 27;
        if (guarded(h) != 27) throw new RuntimeException("stale getter");
        System.out.println(guarded(new Offset()));
        Holder.current = h;
        if (guarded(h) != Holder.value) throw new RuntimeException("stale guard");
        System.out.println(guarded(null));
        System.out.println(guarded(null));
        Holder.current = null;
        try {
            System.out.println(guarded(null));
        } catch (NullPointerException expected) {
            System.out.println("null receiver");
        }
        h.index = Integer.MIN_VALUE;
        h.origin = 1;
        System.out.println(h.distance());
        System.out.println(h.distance());
        System.out.println(project(3, 5, 6, 0, 1, 10));
        System.out.println(project(-3, 5, 6, 0, -1, 10));
        try {
            System.out.println(project(0, 1, 2, 0, 1, 0));
        } catch (ArithmeticException expected) {
            System.out.println("zero depth");
        }
        System.out.println(lerp(2, 17, 1, 2));
        System.out.println(lerp(0, Integer.MIN_VALUE, 1, -1));
        System.out.println(interpolate(0, 0, 0, 7, 512));
        System.out.println(interpolate(1, 0, 0, -4, 512));
        System.out.println(translate(new short[]{0,-8,0,0,0,0,7}, 0, 0, 0, 40));
        try {
            System.out.println(translate(offsets, 0, 0, 0, 40));
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println("short index");
        }
        System.out.println(read());
        Holder.current = new Holder();
        for (int i = 0; i < 10; i++) accumulate(Holder.current);
        System.out.println(read());
        System.out.println(Holder.total - 0x1234567800000000L);
        System.out.println((int)Holder.current.weight);
        Holder.current = null;
        try {
            accumulate(Holder.current);
        } catch (NullPointerException expected) {
            System.out.println("null");
        }
        System.out.println(accumulate(new Holder()) - 0x1234567800000000L);
        Holder[] values = { new Holder(), new Offset(), new Holder(), new Offset() };
        int total = 0;
        for (int i = 0; i < values.length; i++) {
            values[i].index = i;
            total += values[i].self().getIndex();
        }
        System.out.println(total);
        System.out.println(Math.max(Math.abs(Integer.MIN_VALUE), Math.min(-3, 10)));
        System.out.println(delta(0, 0, 0, 0, 1000));
        System.out.println(delta(1, 0, 0, 0, 512));
        System.out.println(lookup(0, 0, 0, 0, 0));
        table = new int[] { Integer.MAX_VALUE, -1 };
        System.out.println(delta(0, 0, 0, 0, 2));
        try {
            System.out.println(delta(1, 0, 0, 0, 1));
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println("second index");
        }
        table = null;
        try {
            System.out.println(lookup(0, 0, 0, 0, 1));
        } catch (NullPointerException expected) {
            System.out.println("null table");
        }
        scale = 0;
        System.out.println(flags(0));
        scale = 4096;
        System.out.println(flags(9216));
        scale = -1;
        System.out.println(flags(8192));
        scale = 200;
        points(3, 5, -4, 1, 10, 2, 1, -3, -1);
        points(3, 5, -4, 1, 10, 2, 1, -3, -1);
        points(3, 5, -4, 1, 10, 2, 1, 5, -1);
        try {
            points(1, 2, 3, 4, 0, 6, 7, 8, 9);
        } catch (ArithmeticException expected) {
            System.out.println("zero point depth");
        }
        short[][] rows = { null, { -7 }, { 42 }, {} };
        for (int i = 0; i <= rows.length; i++)
            System.out.println(pick(offsets, 0, 0, 0, rows, i));
        entries[6] = new int[] {0, 14};
        System.out.println(entry());
        System.out.println(entry());
        entries[6][1] = -7;
        try {
            System.out.println(entry());
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println("missing fallback");
        }
        entries[6] = new int[] {0, -7, 0, 98};
        System.out.println(entry());
        System.out.println(blend(0xff8000, 0x0080ff, 128));
        System.out.println(blend(0xffffff, 0, 256));
        FieldTest obj = new FieldTest();
        for (int v = -2; v <= 48; v++) {
            boolean present = member(0, 0, 0, 0, v);
            if (present != (v >= 0 && v < 16 && (0x8112 & (1 << v)) != 0))
                throw new RuntimeException("membership");
        }
        System.out.println(byteAt(0, 0, 0, 0, obj, 2));
        System.out.println(byteAt(0, 0, 0, 0, obj, 0));
        try {
            System.out.println(byteAt(0, 0, 0, 0, obj, -1));
        } catch (ArrayIndexOutOfBoundsException expected) {
            System.out.println("byte index");
        }
    }
}
