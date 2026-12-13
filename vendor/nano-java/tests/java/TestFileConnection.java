import java.io.*;
import javax.microedition.io.*;
import javax.microedition.io.file.*;

public class TestFileConnection {
    public static void main(String[] args) throws Exception {
        String root = "file:///" + FileSystemRegistry.listRoots().nextElement();
        FileConnection dir = (FileConnection)Connector.open(root + "test-dir/");
        dir.mkdir();
        FileConnection file = (FileConnection)Connector.open(dir.getURL() + "test.bin");
        file.create();
        DataOutputStream out = file.openDataOutputStream();
        out.writeInt(0x01020304);
        out.close();
        OutputStream patch = file.openOutputStream(1);
        patch.write(42);
        patch.close();
        file.truncate(3);
        file.rename("save.bin");
        file.close();
        System.out.println(dir.list("*.bin", false).nextElement());
        System.out.println(dir.directorySize(true));
        dir.setFileConnection("save.bin");
        InputStream in = dir.openInputStream();
        System.out.println(in.read() + " " + in.read() + " " + in.read() + " " + in.read());
        in.close();
        dir.delete();
        dir.close();
        ((FileConnection)Connector.open(root + "test-dir/")).delete();
        try {
            Connector.open(root + "../other");
        } catch (IOException expected) {
            System.out.println("Traversal rejected");
        }
    }
}
