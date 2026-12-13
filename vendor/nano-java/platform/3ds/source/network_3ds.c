#include <3ds.h>
#include <malloc.h>
#include <stdlib.h>
#include "../../../src/midp/lan.h"

static void *context;

int lan_platform_start(uint32_t *local, uint32_t *broadcast)
{
    context = memalign(4096, 1 << 20);
    if (!context) return 0;
    if (R_FAILED(socInit(context, 1 << 20))) {
        free(context);
        context = NULL;
        return 0;
    }
    SOCU_IPInfo info = {0};
    socklen_t len = sizeof info;
    if (SOCU_GetNetworkOpt(SOL_CONFIG, NETOPT_IP_INFO, &info, &len) < 0 ||
        !info.ip.s_addr || !info.broadcast.s_addr) {
        lan_platform_stop();
        return 0;
    }
    *local = info.ip.s_addr;
    *broadcast = info.broadcast.s_addr;
    return 1;
}

void lan_platform_stop(void)
{
    if (context) {
        socExit();
        free(context);
        context = NULL;
    }
}
