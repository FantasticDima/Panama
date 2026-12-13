package javax.bluetooth;

public class UUID {
    private final String hex;

    public UUID(long value) {
        this(Long.toString(value, 16), true);
    }

    public UUID(String value, boolean shortUUID) {
        int size = shortUUID ? 8 : 32;
        if (value.length() == 0 || value.length() > size) throw new IllegalArgumentException();
        for (int i = 0; i < value.length(); i++)
            if (Character.digit(value.charAt(i), 16) < 0) throw new IllegalArgumentException();
        String zeros = "00000000000000000000000000000000";
        hex = zeros.substring(0, size - value.length()) + value.toUpperCase()
                + (shortUUID ? "00001000800000805F9B34FB" : "");
    }
    public String toString() { return hex; }
    public boolean equals(Object other) { return other instanceof UUID && hex.equals(other.toString()); }
    public int hashCode() { return hex.hashCode(); }
}
