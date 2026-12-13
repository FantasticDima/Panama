package javax.bluetooth;

public class DataElement {
    public static final int STRING = 32, UUID = 24, URL = 64;
    private final int type;
    private final Object value;
    public DataElement(int type, Object value) {
        this.type = type;
        this.value = value;
    }
    public int getDataType() { return type; }
    public Object getValue() { return value; }
}
