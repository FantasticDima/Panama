package javax.microedition.io.file;

import java.io.IOException;
import java.io.OutputStream;
import java.util.Enumeration;
import javax.microedition.io.StreamConnection;

public interface FileConnection extends StreamConnection {
    boolean isOpen();
    OutputStream openOutputStream(long offset) throws IOException;
    long totalSize();
    long availableSize();
    long usedSize();
    long directorySize(boolean recursive) throws IOException;
    long fileSize() throws IOException;
    boolean canRead();
    boolean canWrite();
    boolean isHidden();
    void setReadable(boolean value) throws IOException;
    void setWritable(boolean value) throws IOException;
    void setHidden(boolean value) throws IOException;
    Enumeration list() throws IOException;
    Enumeration list(String filter, boolean includeHidden) throws IOException;
    void create() throws IOException;
    void mkdir() throws IOException;
    boolean exists();
    boolean isDirectory();
    void delete() throws IOException;
    void rename(String name) throws IOException;
    void truncate(long offset) throws IOException;
    void setFileConnection(String name) throws IOException;
    String getName();
    String getPath();
    String getURL();
    long lastModified();
}
