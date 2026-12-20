// Cached field accesses must observe writes and preserve two-slot values.
public class FieldTest {
    static class Holder {
        static int value = read() + 7;
        static long total = 0x1234567800000000L;
        static Holder current;
        double weight;
        int index;
        int getIndex() { return index; }
        Holder self() { return this; }
    }

    static class Offset extends Holder {
        int getIndex() { return index + 10; }
        synchronized Holder self() { return this; }
    }

    static int read() {
        return Holder.value;
    }

    static synchronized long accumulate(Holder h) {
        h.weight += 0.5;
        Holder.value += ++h.index;
        Holder.total += read();
        return Holder.total;
    }

    public static void main(String[] args) {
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
    }
}
