#include "settings.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "settings";

#define NVS_NS     "node"
#define KEY_SSID   "ssid"
#define KEY_WPASS  "wpass"
#define KEY_URI    "uri"
#define KEY_MUSER  "muser"
#define KEY_MPASS  "mpass"
#define KEY_NAME   "name"
#define KEY_CA     "ca"        /* blob: NVS strings stop at 4000 bytes */

static node_settings_t s_settings;

static void load_str(nvs_handle_t h, const char *key, char *out, size_t size)
{
    size_t len = size;
    if (nvs_get_str(h, key, out, &len) != ESP_OK) out[0] = '\0';
}

static void load_ca(nvs_handle_t h, char *out)
{
    size_t len = CA_PEM_MAX_LEN;
    if (nvs_get_blob(h, KEY_CA, out, &len) != ESP_OK) len = 0;
    out[len] = '\0';
}

esp_err_t settings_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS needs formatting (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) return err;

    memset(&s_settings, 0, sizeof s_settings);
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {    /* fails on first boot */
        load_str(h, KEY_SSID, s_settings.ssid, sizeof s_settings.ssid);
        load_str(h, KEY_WPASS, s_settings.wifi_pass, sizeof s_settings.wifi_pass);
        load_str(h, KEY_URI, s_settings.broker_uri, sizeof s_settings.broker_uri);
        load_str(h, KEY_MUSER, s_settings.mqtt_user, sizeof s_settings.mqtt_user);
        load_str(h, KEY_MPASS, s_settings.mqtt_pass, sizeof s_settings.mqtt_pass);
        load_str(h, KEY_NAME, s_settings.name, sizeof s_settings.name);
        load_ca(h, s_settings.ca_pem);
        nvs_close(h);
    }
    if (!validate_device_name(s_settings.name)) {
        snprintf(s_settings.name, sizeof s_settings.name, "%s", NODE_DEFAULT_NAME);
    }
    return ESP_OK;
}

const node_settings_t *settings_get(void)
{
    return &s_settings;
}

bool settings_complete(const node_settings_t *s)
{
    return validate_ssid(s->ssid) && validate_wifi_password(s->wifi_pass) &&
           validate_broker_uri(s->broker_uri) && validate_mqtt_user(s->mqtt_user) &&
           validate_mqtt_password(s->mqtt_pass) && validate_device_name(s->name) &&
           validate_ca_pem(s->ca_pem);
}

static esp_err_t write_all(nvs_handle_t h, const node_settings_t *s)
{
    esp_err_t err = nvs_set_str(h, KEY_SSID, s->ssid);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_WPASS, s->wifi_pass);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_URI, s->broker_uri);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_MUSER, s->mqtt_user);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_MPASS, s->mqtt_pass);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_NAME, s->name);
    if (err == ESP_OK) err = nvs_set_blob(h, KEY_CA, s->ca_pem, strlen(s->ca_pem));
    if (err == ESP_OK) err = nvs_commit(h);
    return err;
}

esp_err_t settings_save(const node_settings_t *s)
{
    if (!settings_complete(s)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = write_all(h, s);
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "save failed: %s", esp_err_to_name(err));
        return err;
    }
    memcpy(&s_settings, s, sizeof s_settings);
    ESP_LOGI(TAG, "saved (Wi-Fi '%s', broker %s)", s->ssid, s->broker_uri);
    return ESP_OK;
}

esp_err_t settings_erase(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_erase_all(h);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
