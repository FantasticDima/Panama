#include <3ds.h>
#include "ctr_platform.h"
#include "snapshot.h"

bool ctr_snapshot(uint8_t *png)
{
    if (R_FAILED(camInit())) return false;
    const unsigned size = 320 * 240 * 2;
    uint16_t *frame = linearAlloc(size);
    Handle event = 0;
    u32 bytes;
    bool ok = false;
    if (!frame) goto done;
    if (R_FAILED(CAMU_SetSize(SELECT_OUT1, SIZE_QVGA, CONTEXT_A)) ||
        R_FAILED(CAMU_SetOutputFormat(SELECT_OUT1, OUTPUT_RGB_565, CONTEXT_A)) ||
        R_FAILED(CAMU_GetMaxBytes(&bytes, 320, 240)) ||
        R_FAILED(CAMU_SetTransferBytes(PORT_CAM1, bytes, 320, 240)) ||
        R_FAILED(CAMU_Activate(SELECT_OUT1))) goto done;
    if (R_SUCCEEDED(CAMU_ClearBuffer(PORT_CAM1)) &&
        R_SUCCEEDED(CAMU_SetReceiving(&event, frame, PORT_CAM1, size, bytes)) &&
        R_SUCCEEDED(CAMU_StartCapture(PORT_CAM1))) {
        ok = R_SUCCEEDED(svcWaitSynchronization(event, 2000000000LL));
        CAMU_StopCapture(PORT_CAM1);
    }
    CAMU_Activate(SELECT_NONE);
    if (event) svcCloseHandle(event);
    if (ok) {
        CAMU_PlayShutterSound(SHUTTER_SOUND_TYPE_NORMAL);
        GSPGPU_InvalidateDataCache(frame, size);
        snapshot_png(png, frame);
    }
done:
    camExit();
    if (frame) linearFree(frame);
    return ok;
}
