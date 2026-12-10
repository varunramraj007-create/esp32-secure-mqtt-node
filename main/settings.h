/* settings.h - everything the setup page saves, kept in NVS (a small key-value
 * store in flash) so it survives power cycles and firmware updates.
 *
 * The settings are written only by the setup page, which then restarts the
 * board, so while the node runs they never change: settings_get() returns a
 * read-only view that every module may keep a pointer to. */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>

#include "esp_err.h"
#include "net_validate.h"
#include "validate.h"

typedef struct {
    char ssid[SSID_MAX_LEN + 1];
    char wifi_pass[WIFI_PASS_MAX_LEN + 1];
    char broker_uri[BROKER_URI_MAX_LEN + 1];
    char mqtt_user[MQTT_USER_MAX_LEN + 1];
    char mqtt_pass[MQTT_PASS_MAX_LEN + 1];
    char name[DEVICE_NAME_MAX_LEN + 1];
    char ca_pem[CA_PEM_MAX_LEN + 1];
} node_settings_t;

/* Open NVS (formats it if needed) and load the settings. */
esp_err_t settings_init(void);

const node_settings_t *settings_get(void);

/* true when every field needed to run is present and valid. */
bool settings_complete(const node_settings_t *s);

/* Validate everything, then write it all to flash. ESP_ERR_INVALID_ARG if any
 * field is invalid (nothing is written then). */
esp_err_t settings_save(const node_settings_t *s);

/* Erase everything (BOOT button held 5 s): next boot opens the setup hotspot. */
esp_err_t settings_erase(void);

#endif
