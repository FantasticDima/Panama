package javax.bluetooth;

import javax.microedition.io.Connection;
import nanojava.Lan;

public class LocalDevice {
    private static final LocalDevice LOCAL = new LocalDevice();
    private final DiscoveryAgent agent = new DiscoveryAgent();
    private LocalDevice() {}
    public static LocalDevice getLocalDevice() throws BluetoothStateException {
        if (!Lan.enabled()) throw new BluetoothStateException("Wi-Fi room unavailable");
        return LOCAL;
    }
    public static boolean isPowerOn() { return Lan.enabled(); }
    public static String getProperty(String key) { return System.getProperty(key); }
    public String getBluetoothAddress() { return "020000000001"; }
    public String getFriendlyName() { return "Panama"; }
    public DeviceClass getDeviceClass() { return new DeviceClass(0x0100); }
    public DiscoveryAgent getDiscoveryAgent() { return agent; }
    public int getDiscoverable() { return DiscoveryAgent.GIAC; }
    public boolean setDiscoverable(int mode) throws BluetoothStateException {
        return mode == DiscoveryAgent.GIAC;
    }
    public ServiceRecord getRecord(Connection c) {
        if (!(c instanceof SerialLink.Server)) throw new IllegalArgumentException();
        return ((SerialLink.Server)c).record;
    }
}
