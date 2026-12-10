#include "wifi_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"

static const char *TAG = "wifi";

static esp_netif_t *s_sta_netif;
static wifi_link_cb_t s_cb;           /* NULL in setup mode */
static volatile bool s_up;

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_cb != NULL) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *e = data;
        bool was_up = s_up;
        s_up = false;
        if (s_cb == NULL) return;
        if (was_up) ESP_LOGW(TAG, "lost Wi-Fi (reason %d)", e->reason);
        else ESP_LOGD(TAG, "join attempt failed (reason %d)", e->reason);
        s_cb(false);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "connected, IP " IPSTR, IP2STR(&e->ip_info.ip));
        s_up = true;
        if (s_cb != NULL) s_cb(true);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "a phone/laptop joined the setup hotspot");
    }
}

esp_err_t wifi_link_init(const char *hostname)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(s_sta_netif, hostname);           /* name in your router's list */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));  /* we keep creds in NVS */
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL));
    return ESP_OK;
}

esp_err_t wifi_link_start_station(const char *ssid, const char *pass, wifi_link_cb_t cb)
{
    wifi_config_t wc = { 0 };
    memcpy(wc.sta.ssid, ssid, strlen(ssid));                 /* fields are not C strings */
    memcpy(wc.sta.password, pass, strlen(pass));
    wc.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    s_cb = cb;
    ESP_LOGI(TAG, "joining '%s' ...", ssid);
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (err == ESP_OK) err = esp_wifi_start();
    return err;
}

void wifi_link_retry(void)
{
    if (s_up) return;
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) ESP_LOGD(TAG, "connect: %s", esp_err_to_name(err));
}

bool wifi_link_is_up(void)
{
    return s_up;
}

int wifi_link_rssi(void)
{
    wifi_ap_record_t ap;
    return (s_up && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
}

void wifi_link_ip(char out[16])
{
    esp_netif_ip_info_t info;
    out[0] = '\0';
    if (s_up && esp_netif_get_ip_info(s_sta_netif, &info) == ESP_OK) {
        esp_ip4addr_ntoa(&info.ip, out, 16);
    }
}

esp_err_t wifi_link_start_setup_ap(char *ap_name, size_t cap)
{
    uint8_t mac[6];
    wifi_config_t ap = { 0 };

    s_cb = NULL;
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(ap_name, cap, "%s%02X%02X", NODE_SETUP_AP_PREFIX, mac[4], mac[5]);
    size_t len = strnlen(ap_name, sizeof ap.ap.ssid);
    memcpy(ap.ap.ssid, ap_name, len);
    ap.ap.ssid_len = (uint8_t)len;
    ap.ap.channel = NODE_SETUP_AP_CHANNEL;
    ap.ap.max_connection = NODE_SETUP_AP_MAX_CLIENTS;
    ap.ap.authmode = WIFI_AUTH_OPEN;                         /* see README "Limits" */

    /* AP+STA: the hotspot runs while the station side can still scan networks */
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err == ESP_OK) ESP_LOGW(TAG, "SETUP MODE: join Wi-Fi '%s', then open http://192.168.4.1", ap_name);
    return err;
}

int wifi_link_scan(wifi_net_t *out, int max)
{
    uint16_t count = NODE_WIFI_SCAN_MAX;
    wifi_ap_record_t *recs = calloc(count, sizeof *recs);
    if (recs == NULL) return 0;

    int n = 0;
    if (esp_wifi_scan_start(NULL, true) == ESP_OK &&
        esp_wifi_scan_get_ap_records(&count, recs) == ESP_OK) {
        for (uint16_t i = 0; i < count && n < max; i++) {
            if (recs[i].ssid[0] == '\0') continue;           /* hidden network */
            snprintf(out[n].ssid, sizeof out[n].ssid, "%s", (const char *)recs[i].ssid);
            out[n].rssi = recs[i].rssi;
            out[n].secure = recs[i].authmode != WIFI_AUTH_OPEN;
            n++;
        }
    }
    free(recs);
    return n;
}
