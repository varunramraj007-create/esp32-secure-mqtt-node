/* setup_portal.h - the setup page, served only in setup mode (on the board's
 * own hotspot, http://192.168.4.1). One form collects everything the node
 * needs: Wi-Fi, broker address, broker login, the broker's CA certificate and
 * a device name. Saving restarts the board into normal mode.
 *
 *   GET  /            the page
 *   GET  /api/info    device id, name, firmware version
 *   GET  /api/scan    nearby Wi-Fi networks
 *   POST /api/setup   save everything (needs the X-Panel header) and restart
 */
#ifndef SETUP_PORTAL_H
#define SETUP_PORTAL_H

#include "esp_err.h"

esp_err_t setup_portal_start(const char *device_id);

#endif
