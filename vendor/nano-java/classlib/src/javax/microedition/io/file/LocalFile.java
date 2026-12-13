package javax.microedition.io.file;

import java.io.*;
import java.util.Enumeration;
import java.util.Vector;
import javax.microedition.io.Connector;
import javax.microedition.io.IllegalModeException;
import nanojava.Storage;

/* A virtual SD volume. Storage hex-encodes keys, so a URL never becomes a
 * native filesystem path. Directory markers have a trailing slash. */
public final class LocalFile implements FileConnection {
    private static final String ROOT = "/root/";
    private static final String PREFIX = "/files";
    private String path;
    private final int mode;
    private boolean open = true;

    public LocalFile(String url, int mode) throws IOException {
        this.mode = mode;
        path = url.substring(7);
        if (path.startsWith("localhost/")) path = path.substring(9);
        validate(path);
        if (!path.endsWith("/") && present(path + "/")) path += "/";
    }

    private static void validate(String p) throws IOException {
        if (!p.startsWith(ROOT) || p.indexOf("//") >= 0 || p.indexOf('\\') >= 0
                || p.indexOf(':') >= 0 || p.indexOf('\0') >= 0
                || (p + "/").indexOf("/../") >= 0 || (p + "/").indexOf("/./") >= 0
                || p.getBytes("UTF-8").length > 116)
            throw new IOException("Invalid file path");
    }

    private void check(int required) {
        if (!open) throw new ConnectionClosedException();
        if ((mode & required) != required) throw new IllegalModeException();
    }

    private static boolean present(String p) {
        return ROOT.equals(p) || Storage.read(PREFIX + p) != null;
    }

    private static void save(String p, byte[] bytes) throws IOException {
        if (!Storage.write(PREFIX + p, bytes)) throw new IOException("Write failed");
    }

    private byte[] contents() throws IOException {
        byte[] data = Storage.read(PREFIX + path);
        if (data == null || path.endsWith("/")) throw new IOException("Not a file");
        return data;
    }

    public boolean isOpen() { return open; }
    public void close() { open = false; }
    public boolean exists() { check(Connector.READ); return present(path); }
    public boolean isDirectory() { return exists() && path.endsWith("/"); }
    public String getURL() { return "file://" + path; }
    public String getPath() {
        if (path.equals(ROOT)) return "/";
        return path.substring(0, path.lastIndexOf('/', path.length() - 2) + 1);
    }
    public String getName() { return path.equals(ROOT) ? "" : path.substring(getPath().length()); }
    public long totalSize() { return -1; }
    public long availableSize() { return -1; }
    public long usedSize() { return -1; }
    public long lastModified() { return 0; }
    public boolean canRead() { return exists(); }
    public boolean canWrite() { return exists(); }
    public boolean isHidden() { check(Connector.READ); return getName().startsWith("."); }
    public void setReadable(boolean v) throws IOException { check(Connector.WRITE); if (!v) throw new IOException(); }
    public void setWritable(boolean v) throws IOException { check(Connector.WRITE); if (!v) throw new IOException(); }
    public void setHidden(boolean v) throws IOException {
        check(Connector.WRITE);
        if (v != getName().startsWith(".")) throw new IOException();
    }

    public void create() throws IOException {
        check(Connector.WRITE);
        if (path.endsWith("/") || present(path) || present(path + "/") || !present(getPath()))
            throw new IOException("Cannot create file");
        save(path, new byte[0]);
    }

    public void mkdir() throws IOException {
        check(Connector.WRITE);
        String dir = path.endsWith("/") ? path : path + "/";
        validate(dir);
        if (present(dir) || present(dir.substring(0, dir.length()-1)) || !present(getPath()))
            throw new IOException("Cannot create directory");
        save(dir, new byte[0]);
        path = dir;
    }

    public long fileSize() throws IOException {
        check(Connector.READ);
        return present(path) ? contents().length : -1;
    }

    public long directorySize(boolean recursive) throws IOException {
        if (!isDirectory()) throw new IOException();
        long size = 0;
        String[] keys = Storage.list();
        String prefix = PREFIX + path;
        for (int i = 0; i < keys.length; i++) {
            String k = keys[i];
            if (k.startsWith(prefix) && !k.endsWith("/") &&
                    (recursive || k.indexOf('/', prefix.length()) < 0))
                size += Storage.read(k).length;
        }
        return size;
    }

    private static boolean matches(String pattern, String name) {
        int i = 0, j = 0, star = -1, restart = 0;
        while (j < name.length()) {
            if (i < pattern.length() && pattern.charAt(i) == '*') {
                star = i++;
                restart = j;
            } else if (i < pattern.length() && pattern.charAt(i) == name.charAt(j)) {
                i++;
                j++;
            } else if (star >= 0) {
                i = star + 1;
                j = ++restart;
            } else return false;
        }
        while (i < pattern.length() && pattern.charAt(i) == '*') i++;
        return i == pattern.length();
    }

    public Enumeration list() throws IOException { return list("*", false); }

    public Enumeration list(String filter, boolean hidden) throws IOException {
        if (!isDirectory()) throw new IOException("Not a directory");
        Vector files = new Vector();
        String[] keys = Storage.list();
        String prefix = PREFIX + path;
        for (int i = 0; i < keys.length; i++) {
            if (!keys[i].startsWith(prefix)) continue;
            String name = keys[i].substring(prefix.length());
            if (name.length() == 0 || (!hidden && name.startsWith("."))) continue;
            int slash = name.indexOf('/');
            if ((slash < 0 || slash == name.length()-1) && matches(filter, name))
                files.addElement(name);
        }
        return files.elements();
    }

    public void delete() throws IOException {
        check(Connector.WRITE);
        if (path.equals(ROOT)) throw new IOException();
        if (path.endsWith("/")) {
            String[] keys = Storage.list();
            for (int i = 0; i < keys.length; i++)
                if (keys[i].startsWith(PREFIX + path) && !keys[i].equals(PREFIX + path))
                    throw new IOException("Directory not empty");
        }
        if (!Storage.delete(PREFIX + path)) throw new IOException("Delete failed");
    }

    public void rename(String name) throws IOException {
        check(Connector.WRITE);
        if (name.indexOf('/') >= 0 || name.length() == 0) throw new IOException();
        String dest = getPath() + name;
        validate(dest);
        if (present(dest) || present(dest + "/")) throw new IOException();
        save(dest, contents());
        if (!Storage.delete(PREFIX + path)) {
            Storage.delete(PREFIX + dest);
            throw new IOException("Rename failed");
        }
        path = dest;
    }

    public void setFileConnection(String name) throws IOException {
        if (!isDirectory()) throw new IOException();
        String dest = name.equals("..") ? getPath() : path + name;
        validate(dest);
        if (!present(dest)) {
            dest += "/";
            if (!present(dest)) throw new IOException();
        }
        path = dest;
    }

    public void truncate(long size) throws IOException {
        check(Connector.WRITE);
        if (size < 0) throw new IllegalArgumentException();
        byte[] old = contents();
        if (size >= old.length) return;
        byte[] data = new byte[(int)size];
        System.arraycopy(old, 0, data, 0, data.length);
        save(path, data);
    }

    public InputStream openInputStream() throws IOException {
        check(Connector.READ);
        return new ByteArrayInputStream(contents());
    }

    public DataInputStream openDataInputStream() throws IOException {
        return new DataInputStream(openInputStream());
    }

    public OutputStream openOutputStream() throws IOException { return openOutputStream(0); }

    public OutputStream openOutputStream(long offset) throws IOException {
        check(Connector.WRITE);
        if (offset < 0) throw new IllegalArgumentException();
        final byte[] original = contents();
        final String dest = path;
        final int start = offset > original.length ? original.length : (int)offset;
        ByteArrayOutputStream stream = new ByteArrayOutputStream() {
            public synchronized void flush() throws IOException {
                byte[] result = new byte[Math.max(original.length, count)];
                System.arraycopy(original, 0, result, 0, original.length);
                System.arraycopy(buf, 0, result, 0, count);
                save(dest, result);
            }
            public void close() throws IOException { flush(); }
        };
        stream.write(original, 0, start);
        return stream;
    }

    public DataOutputStream openDataOutputStream() throws IOException {
        return new DataOutputStream(openOutputStream());
    }
}
