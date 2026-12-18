package javax.microedition.m3g;

public class PolygonMode extends Object3D {
    public static final int CULL_BACK=160,CULL_FRONT=161,CULL_NONE=162;
    public static final int SHADE_FLAT=164,SHADE_SMOOTH=165,WINDING_CCW=168,WINDING_CW=169;
    private int cull=CULL_BACK,winding=WINDING_CCW,shade=SHADE_SMOOTH;
    private boolean twoSided,local,perspective;
    public void setTwoSidedLightingEnable(boolean b){twoSided=b;}
    public boolean isTwoSidedLightingEnabled(){return twoSided;}
    public void setLocalCameraLightingEnable(boolean b){local=b;}
    public boolean isLocalCameraLightingEnabled(){return local;}
    public void setPerspectiveCorrectionEnable(boolean b){perspective=b;}
    public boolean isPerspectiveCorrectionEnabled(){return perspective;}
    public void setCulling(int mode){
        if(mode<160||mode>162)throw new IllegalArgumentException();cull=mode;
    }
    public int getCulling(){return cull;}
    public void setWinding(int mode){
        if(mode!=168&&mode!=169)throw new IllegalArgumentException();winding=mode;
    }
    public int getWinding(){return winding;}
    public void setShading(int mode){
        if(mode!=164&&mode!=165)throw new IllegalArgumentException();shade=mode;
    }
    public int getShading(){return shade;}
}
