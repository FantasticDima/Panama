package javax.wireless.messaging;

import java.io.IOException;
import java.util.Date;
import javax.microedition.io.Connector;
import nanojava.Lan;

/** WMA text and binary datagrams. The room peer replaces the phone number;
 * the application port is preserved. */
public final class LanMessages implements MessageConnection, Runnable {
    private final String address;
    private final int port, mode;
    private volatile boolean closed;
    private MessageListener listener;
    private Message pending;
    private boolean watching;

    private static abstract class Envelope implements Message {
        String address;
        Date time;
        public String getAddress() { return address; }
        public void setAddress(String a) { address = a; }
        public Date getTimestamp() { return time; }
    }
    private static final class Text extends Envelope implements TextMessage {
        String text;
        public String getPayloadText() { return text; }
        public void setPayloadText(String s) { text = s; }
    }
    private static final class Binary extends Envelope implements BinaryMessage {
        byte[] bytes;
        public byte[] getPayloadData() { return bytes; }
        public void setPayloadData(byte[] b) { bytes = b; }
    }

    private static int portOf(String url) {
        if (url == null || !url.startsWith("sms://")) throw new IllegalArgumentException();
        int i = url.indexOf(':', 6);
        int port = i < 0 ? 0 : Integer.parseInt(url.substring(i + 1));
        if (port < 0 || port > 65535) throw new IllegalArgumentException();
        return port;
    }

    public LanMessages(String url, int mode) {
        port = portOf(url);
        address = url.startsWith("sms://:") ? null : url;
        this.mode = mode;
    }

    public Message newMessage(String type) { return newMessage(type, address); }
    public Message newMessage(String type, String dest) {
        Envelope msg;
        if (TEXT_MESSAGE.equals(type)) msg = new Text();
        else if (BINARY_MESSAGE.equals(type)) msg = new Binary();
        else throw new IllegalArgumentException();
        msg.address = dest;
        return msg;
    }

    private byte[] payload(Message m) throws IOException {
        if (m instanceof BinaryMessage) return ((BinaryMessage)m).getPayloadData();
        String s = ((TextMessage)m).getPayloadText();
        return s == null ? null : s.getBytes("UTF-8");
    }

    public int numberOfSegments(Message m) {
        try {
            byte[] b = payload(m);
            if (b == null || b.length > 1024) return 0;
            return b.length <= 140 ? 1 : (b.length + 133) / 134;
        } catch (IOException e) { return 0; }
    }

    public void send(Message m) throws IOException {
        if (closed || (mode & Connector.WRITE) == 0) throw new IOException();
        byte[] data = payload(m);
        if (data == null || data.length > 1024) throw new IllegalArgumentException();
        int dest = portOf(m.getAddress());
        for (int i = 0; i < 150 && Lan.status() < 2 && !closed; i++) Lan.pause();
        if (closed || !Lan.send(dest, m instanceof BinaryMessage, data))
            throw new IOException("No Wi-Fi peer");
    }

    private synchronized Message poll(boolean take) throws IOException {
        if (closed || (mode & Connector.READ) == 0) throw new IOException();
        if (pending == null) {
            byte[] raw = Lan.receive(port);
            if (raw == null) return null;
            Envelope m;
            if (raw[0] == 1) {
                Text text = new Text();
                text.text = new String(raw, 1, raw.length - 1, "UTF-8");
                m = text;
            } else {
                Binary binary = new Binary();
                binary.bytes = new byte[raw.length - 1];
                System.arraycopy(raw, 1, binary.bytes, 0, binary.bytes.length);
                m = binary;
            }
            m.time = new Date();
            m.address = "sms://1:" + port;
            pending = m;
        }
        Message result = pending;
        if (take) pending = null;
        return result;
    }

    public Message receive() throws IOException {
        Message m;
        while ((m = poll(true)) == null) Lan.pause();
        return m;
    }

    public synchronized void setMessageListener(MessageListener l) throws IOException {
        if (closed || (mode & Connector.READ) == 0) throw new IOException();
        listener = l;
        if (!watching && l != null) {
            watching = true;
            new Thread(this).start();
        }
    }

    public void run() {
        Message notified = null;
        try {
            while (!closed) {
                MessageListener l;
                synchronized (this) {
                    l = listener;
                    if (l == null) { watching = false; return; }
                }
                Message m = poll(false);
                if (m != null && m != notified) l.notifyIncomingMessage(this);
                notified = m;
                Lan.pause();
            }
        } catch (IOException stopped) {
            // Closing the connection interrupts polling.
        }
    }

    public synchronized void close() {
        closed = true;
        listener = null;
    }
}
