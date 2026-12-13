#ifndef NJ_LAN_H
#define NJ_LAN_H

#include <stdint.h>

void lan_start(int room);
void lan_poll(void);
int lan_status(void);
void lan_stop(void);
int lan_platform_start(uint32_t *local, uint32_t *broadcast);
void lan_platform_stop(void);

#endif
