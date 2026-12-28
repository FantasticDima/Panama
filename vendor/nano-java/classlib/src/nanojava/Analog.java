package nanojava;

/** Raw 3DS axes, positive right/up. Digital game actions remain available. */
public final class Analog {
    public static final int CIRCLE_X = 0, CIRCLE_Y = 1;
    private Analog() {}
    public static native int read(int axis);
}
