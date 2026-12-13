package javax.bluetooth;

import nanojava.Lan;

public class DiscoveryAgent {
    public static final int CACHED = 0, PREKNOWN = 1, NOT_DISCOVERABLE = 0,
            GIAC = 0x9e8b33, LIAC = 0x9e8b00;
    private volatile DiscoveryListener inquiry;
    private volatile int search;
    private int sequence;

    DiscoveryAgent() {}

    public RemoteDevice[] retrieveDevices(int option) {
        return Lan.status() == 2 ? new RemoteDevice[] {RemoteDevice.PEER} : null;
    }

    public synchronized boolean startInquiry(int code, final DiscoveryListener listener)
            throws BluetoothStateException {
        if (listener == null) throw new NullPointerException();
        if (inquiry != null) return false;
        inquiry = listener;
        new Thread(new Runnable() {
            public void run() {
                for (int i = 0; i < 50 && inquiry == listener && Lan.status() != 2; i++) {
                    try { Thread.sleep(100); } catch (InterruptedException e) { break; }
                }
                if (inquiry == listener && Lan.status() == 2)
                    listener.deviceDiscovered(RemoteDevice.PEER, new DeviceClass(0x0100));
                boolean done = inquiry == listener;
                if (done) inquiry = null;
                listener.inquiryCompleted(done ? DiscoveryListener.INQUIRY_COMPLETED
                        : DiscoveryListener.INQUIRY_TERMINATED);
            }
        }).start();
        return true;
    }

    public boolean cancelInquiry(DiscoveryListener listener) {
        if (inquiry != listener) return false;
        inquiry = null;
        return true;
    }

    private ServiceRecord find(UUID[] ids, int id) {
        for (int i = 0; i < 40 && (id == 0 || search == id); i++) {
            String service = Lan.service();
            if (service != null && Lan.status() == 2) {
                for (int j = 0; j < ids.length; j++)
                    if (service.equals(ids[j].toString()))
                        return new SerialLink.Record(RemoteDevice.PEER, service);
            }
            try { Thread.sleep(100); } catch (InterruptedException e) { break; }
        }
        return null;
    }

    public synchronized int searchServices(int[] attrs, final UUID[] ids, RemoteDevice device,
            final DiscoveryListener listener) throws BluetoothStateException {
        if (search != 0) throw new BluetoothStateException("Search in progress");
        final int id = ++sequence;
        search = id;
        new Thread(new Runnable() {
            public void run() {
                ServiceRecord record = find(ids, id);
                boolean done = search == id;
                if (done) search = 0;
                if (done && record != null)
                    listener.servicesDiscovered(id, new ServiceRecord[] {record});
                listener.serviceSearchCompleted(id, !done ? DiscoveryListener.SERVICE_SEARCH_TERMINATED
                        : record == null ? DiscoveryListener.SERVICE_SEARCH_NO_RECORDS
                        : DiscoveryListener.SERVICE_SEARCH_COMPLETED);
            }
        }).start();
        return id;
    }

    public boolean cancelServiceSearch(int id) {
        if (id == 0 || search != id) return false;
        search = 0;
        return true;
    }

    public String selectService(UUID uuid, int security, boolean master) throws BluetoothStateException {
        ServiceRecord record = find(new UUID[] {uuid}, 0);
        return record == null ? null : record.getConnectionURL(security, master);
    }
}
