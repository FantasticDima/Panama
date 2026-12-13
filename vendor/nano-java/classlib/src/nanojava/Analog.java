package nanojava;

/** Raw 3DS axes, positive right/up. Digital game actions remain available. */
public final class Analog {
    public static final int CIRCLE_X = 0, CIRCLE_Y = 1, STICK_X = 2, STICK_Y = 3;
    private Analog() {}
    public static native int read(int axis);
}
