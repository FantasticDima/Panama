package nanojava;

import java.io.IOException;

/** One peer per Wi-Fi room. Native operations never block the VM scheduler. */
public final class Lan {
    private Lan() {}
    public static native int status();
    public static native String service();
    public static native boolean listen(String uuid);
    public static native int accept();
    public static native int connect(boolean begin);
    public static native int transfer(int id, byte[] buf, int off, int len, boolean write);
    public static native void close(int id);
    public static native boolean send(int port, boolean binary, byte[] body);
    public static native byte[] receive(int port);

    public static boolean enabled() {
        return "1".equals(System.getProperty("panama.lan")) && status() > 0;
    }

    public static void pause() throws IOException {
        try {
            Thread.sleep(16);
        } catch (InterruptedException e) {
            throw new IOException("Interrupted");
        }
    }
}
