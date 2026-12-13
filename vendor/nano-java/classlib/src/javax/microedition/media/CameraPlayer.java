package javax.microedition.media;

import javax.microedition.media.control.VideoControl;

/* Still capture only. Camera ownership lasts for a single getSnapshot call. */
final class CameraPlayer extends PlayerImpl implements VideoControl {
    private int x, y, width = 320, height = 240;

    CameraPlayer() { super(null, "video/raw"); }

    public Control[] getControls() {
        getContentType();
        return new Control[] {this};
    }

    public Control getControl(String type) {
        getContentType();
        if (type.equals("VideoControl") || type.equals("javax.microedition.media.control.VideoControl"))
            return this;
        return null;
    }

    public Object initDisplayMode(int mode, Object arg) {
        if (mode != USE_DIRECT_VIDEO) throw new IllegalArgumentException();
        return null;
    }

    public void setDisplayLocation(int x, int y) { this.x = x; this.y = y; }
    public int getDisplayX() { return x; }
    public int getDisplayY() { return y; }
    public int getSourceWidth() { return 320; }
    public int getSourceHeight() { return 240; }
    public int getDisplayWidth() { return width; }
    public int getDisplayHeight() { return height; }
    public void setDisplaySize(int w, int h) {
        if (w < 1 || h < 1) throw new IllegalArgumentException();
        width = w;
        height = h;
    }
    public void setDisplayFullScreen(boolean full) throws MediaException {
        if (full) throw new MediaException("Snapshot only");
    }
    public void setVisible(boolean visible) { /* No continuous viewfinder. */ }

    private static native byte[] capture();

    public synchronized byte[] getSnapshot(String type) throws MediaException {
        if (getState() != STARTED) throw new MediaException("Start the camera first");
        if (type != null && !type.equals("encoding=png") &&
                !type.equals(System.getProperty("video.snapshot.encodings")))
            throw new MediaException("Only 320x240 PNG snapshots are supported");
        byte[] image = capture();
        if (image == null) throw new MediaException("Camera unavailable");
        return image;
    }
}
