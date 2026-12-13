package javax.bluetooth;

import java.io.*;
import javax.microedition.io.*;
import nanojava.Lan;

/** RFCOMM-style byte streams for the single advertised service in a room. */
public final class SerialLink implements StreamConnection {
    private final int id;
    private volatile boolean closed;

    private SerialLink(int id) { this.id = id; }

    static final class Record implements ServiceRecord {
        final RemoteDevice host;
        final String uuid;
        DataElement name = new DataElement(DataElement.STRING, "Panama");
        Record(RemoteDevice host, String uuid) { this.host = host; this.uuid = uuid; }
        public RemoteDevice getHostDevice() { return host; }
        public String getConnectionURL(int security, boolean master) {
            if (security != NOAUTHENTICATE_NOENCRYPT) return null;
            return "btspp://" + (host == null ? "localhost:" + uuid : host.getBluetoothAddress() + ":1");
        }
        public int[] getAttributeIDs() { return new int[] {0x100}; }
        public DataElement getAttributeValue(int attr) { return attr == 0x100 ? name : null; }
        public boolean setAttributeValue(int attr, DataElement value) {
            if (host != null || attr != 0x100) return false;
            name = value;
            return true;
        }
    }

    static final class Server implements StreamConnectionNotifier {
        final Record record;
        volatile boolean closed;
        Server(String uuid) throws IOException {
            if (!Lan.listen(uuid)) throw new IOException("Service unavailable");
            record = new Record(null, uuid);
        }
        public StreamConnection acceptAndOpen() throws IOException {
            while (!closed) {
                int id = Lan.accept();
                if (id < 0) break;
                if (id > 0) return new SerialLink(id);
                Lan.pause();
            }
            throw new IOException("Listener closed");
        }
        public synchronized void close() {
            if (!closed) Lan.close(0);
            closed = true;
        }
    }

    public static Connection open(String url) throws IOException {
        String lower = url.toLowerCase();
        if (lower.indexOf(";encrypt=true") >= 0 || lower.indexOf(";authenticate=true") >= 0)
            throw new IOException("Wi-Fi rooms do not provide Bluetooth security");
        int end = url.indexOf(';');
        if (end >= 0) url = url.substring(0, end);
        if (url.startsWith("localhost:")) {
            String value = url.substring(10);
            return new Server(new UUID(value, value.length() <= 8).toString());
        }
        if (!url.equals(RemoteDevice.PEER.getBluetoothAddress() + ":1"))
            throw new ConnectionNotFoundException(url);
        int id = Lan.connect(true);
        try {
            for (int i = 0; id == 0 && i < 300; i++) {
                Lan.pause();
                id = Lan.connect(false);
            }
        } finally {
            if (id == 0) Lan.close(1);
        }
        if (id <= 0) throw new IOException("Peer connection failed");
        return new SerialLink(id);
    }

    private int transfer(byte[] b, int off, int len, boolean write) throws IOException {
        if (off < 0 || len < 0 || off > b.length - len) throw new IndexOutOfBoundsException();
        if (len == 0) return 0;
        while (!closed) {
            int n = Lan.transfer(id, b, off, len, write);
            if (n > 0 || (!write && n == -1)) return n;
            if (n < 0) break;
            Lan.pause();
        }
        throw new IOException("Stream closed");
    }

    public InputStream openInputStream() {
        return new InputStream() {
            public int read() throws IOException {
                byte[] b = new byte[1];
                return read(b, 0, 1) < 0 ? -1 : b[0] & 255;
            }
            public int read(byte[] b, int off, int len) throws IOException {
                return transfer(b, off, len, false);
            }
        };
    }
    public OutputStream openOutputStream() {
        return new OutputStream() {
            public void write(int v) throws IOException { write(new byte[] {(byte)v}, 0, 1); }
            public void write(byte[] b, int off, int len) throws IOException {
                while (len > 0) {
                    int n = transfer(b, off, len, true);
                    off += n;
                    len -= n;
                }
            }
        };
    }
    public DataInputStream openDataInputStream() { return new DataInputStream(openInputStream()); }
    public DataOutputStream openDataOutputStream() { return new DataOutputStream(openOutputStream()); }
    public synchronized void close() {
        if (!closed) Lan.close(id);
        closed = true;
    }
}
