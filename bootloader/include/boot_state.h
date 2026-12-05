#ifndef BOOT_STATE_H
#define BOOT_STATE_H

#include "status.h"
#include <stdint.h>

typedef enum {
    BOOT_STATE_UNKNOWN = 0U,
    BOOT_STATE_UPDATE_IN_PROGRESS,
    BOOT_STATE_UPDATE_COMPLETED
} boot_state_t;

status_t boot_state_init();
status_t boot_state_set(boot_state_t state);
boot_state_t boot_state_get(void);

#endif // BOOT_STATE_H