/* wifi_link.h - the Wi-Fi radio, in one of two roles:
 *
 *   station  - joins the saved home Wi-Fi and reports "link up / link down"
 *              through a callback. It never gives up by itself: the node task
 *              asks it to retry every few seconds (a router reboot must not
 *              push a working sensor back into setup mode).
 *   setup    - opens the hotspot "ESP32-Node-XXXX" for the setup page, and can
 *              still scan for nearby networks.
 */
#ifndef WIFI_LINK_H
#define WIFI_LINK_H

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef void (*wifi_link_cb_t)(bool up);

typedef struct {
    char ssid[33];
    int  rssi;
    bool secure;
} wifi_net_t;

/* Network interfaces, event loop and the Wi-Fi driver. Call once. */
esp_err_t wifi_link_init(const char *hostname);

esp_err_t wifi_link_start_station(const char *ssid, const char *pass, wifi_link_cb_t cb);
void      wifi_link_retry(void);                    /* station: try to (re)join now */
bool      wifi_link_is_up(void);                    /* station has an IP address */
int       wifi_link_rssi(void);                     /* dBm, 0 if not connected */
void      wifi_link_ip(char out[16]);               /* "" if not connected */

/* Writes the hotspot name to ap_name. */
esp_err_t wifi_link_start_setup_ap(char *ap_name, size_t cap);

/* Scan nearby networks (blocks ~2 s). Returns how many were written to out. */
int       wifi_link_scan(wifi_net_t *out, int max);

#endif
