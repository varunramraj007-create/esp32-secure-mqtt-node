/* time_sync.h - set the clock from the internet (SNTP).
 *
 * The board has no battery-backed clock: after power-up it thinks it is 1970.
 * The broker's TLS certificate is only valid between two dates, so the node
 * must know the real date before it can check that certificate. */
#ifndef TIME_SYNC_H
#define TIME_SYNC_H

#include "esp_err.h"

typedef void (*time_sync_cb_t)(void);

/* Start SNTP (once; later calls do nothing). cb runs on every successful sync. */
esp_err_t time_sync_start(time_sync_cb_t cb);

#endif
