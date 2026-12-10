#include "time_sync.h"

#include <stdbool.h>
#include <sys/time.h>
#include <time.h>

#include "app_config.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"

static const char *TAG = "time";

static time_sync_cb_t s_cb;
static bool s_started;

static void on_sync(struct timeval *tv)
{
    struct tm utc;
    char text[32];
    gmtime_r(&tv->tv_sec, &utc);
    strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &utc);
    ESP_LOGI(TAG, "clock set: %s UTC", text);
    if (s_cb != NULL) s_cb();
}

esp_err_t time_sync_start(time_sync_cb_t cb)
{
    if (s_started) return ESP_OK;
    s_cb = cb;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(NODE_NTP_SERVER);
    cfg.sync_cb = on_sync;
    esp_err_t err = esp_netif_sntp_init(&cfg);              /* starts by default */
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SNTP init failed: %s", esp_err_to_name(err));
        return err;
    }
    s_started = true;
    ESP_LOGI(TAG, "asking %s for the time ...", NODE_NTP_SERVER);
    return ESP_OK;
}
