import java.io.IOException;
import javax.bluetooth.*;
import javax.microedition.io.*;
import javax.wireless.messaging.*;

/** Run only with NJ_LAN_TEST: discovery and packets use IPv4 loopback. */
public class TestLan {
    public static void main(String[] args) throws Exception {
        UUID uuid = new UUID(0x1101);
        StreamConnectionNotifier listener = (StreamConnectionNotifier)
                Connector.open("btspp://localhost:" + uuid + ";name=Test");
        DiscoveryAgent agent = LocalDevice.getLocalDevice().getDiscoveryAgent();
        String url = agent.selectService(uuid, ServiceRecord.NOAUTHENTICATE_NOENCRYPT, false);
        if (url == null) throw new IOException("No service");
        StreamConnection client = (StreamConnection)Connector.open(url);
        StreamConnection server = listener.acceptAndOpen();
        client.openDataOutputStream().writeInt(0x12345678);
        if (server.openDataInputStream().readInt() != 0x12345678) throw new IOException();
        server.openOutputStream().write(255);
        if (client.openInputStream().read() != 255) throw new IOException();
        server.close();
        client.close();
        listener.close();
        System.out.println("PASS serial discovery and streams");

        MessageConnection rx = (MessageConnection)Connector.open("sms://:5000");
        MessageConnection tx = (MessageConnection)Connector.open("sms://1:5000");
        TextMessage text = (TextMessage)tx.newMessage(MessageConnection.TEXT_MESSAGE);
        text.setPayloadText("Panam\u00e1");
        tx.send(text);
        BinaryMessage data = (BinaryMessage)tx.newMessage(MessageConnection.BINARY_MESSAGE);
        data.setPayloadData(new byte[] {0, 1, -1});
        tx.send(data);
        if (!"Panam\u00e1".equals(((TextMessage)rx.receive()).getPayloadText())) throw new IOException();
        if (((BinaryMessage)rx.receive()).getPayloadData()[2] != -1) throw new IOException();
        tx.close();
        rx.close();
        System.out.println("PASS text and binary messages");
    }
}
