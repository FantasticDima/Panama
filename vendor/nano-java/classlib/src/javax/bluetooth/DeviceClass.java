package javax.bluetooth;

public class DeviceClass {
    private final int bits;
    public DeviceClass(int record) { bits = record; }
    public int getMajorDeviceClass() { return bits & 0x1f00; }
    public int getMinorDeviceClass() { return bits & 0xfc; }
    public int getServiceClasses() { return bits & 0xffe000; }
}
