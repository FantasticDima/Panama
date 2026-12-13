package javax.bluetooth;

import javax.microedition.io.Connection;
import java.io.IOException;

public class RemoteDevice {
    static final RemoteDevice PEER = new RemoteDevice("020000000002");
    private final String address;
    protected RemoteDevice(String address) {
        if (address.length() != 12) throw new IllegalArgumentException();
        this.address = address.toUpperCase();
    }
    public String getBluetoothAddress() { return address; }
    public String getFriendlyName(boolean ask) throws IOException { return "Panama peer"; }
    public static RemoteDevice getRemoteDevice(Connection c) throws IOException {
        if (!(c instanceof SerialLink)) throw new IllegalArgumentException();
        return PEER;
    }
    public boolean equals(Object o) {
        return o instanceof RemoteDevice && address.equals(((RemoteDevice)o).address);
    }
    public int hashCode() { return address.hashCode(); }
    public boolean isTrustedDevice() { return false; }
    public boolean isAuthenticated() { return false; }
    public boolean isEncrypted() { return false; }
}
