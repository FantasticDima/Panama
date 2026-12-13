package javax.microedition.io.file;

import java.util.Enumeration;
import java.util.Vector;

public final class FileSystemRegistry {
    private FileSystemRegistry() {}

    public static Enumeration listRoots() {
        Vector roots = new Vector();
        roots.addElement("root/");
        return roots.elements();
    }

    // The virtual volume is mounted for the lifetime of the VM.
    public static boolean addFileSystemListener(FileSystemListener listener) {
        if (listener == null) throw new NullPointerException();
        return false;
    }

    public static boolean removeFileSystemListener(FileSystemListener listener) {
        if (listener == null) throw new NullPointerException();
        return false;
    }
}
