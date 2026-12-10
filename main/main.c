/* sub3 - Secure MQTT smart-home node.
 *
 * Boot:
 *   settings incomplete -> SETUP MODE: hotspot "ESP32-Node-XXXX" + setup page
 *   settings complete   -> NORMAL MODE: Wi-Fi -> clock -> MQTT over TLS -> online
 *
 * In normal mode the node task (node.c) runs everything else.
 */
#include "app_config.h"
#include "button.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "led_control.h"
#include "node.h"
#include "settings.h"
#include "setup_portal.h"
#include "system_util.h"
#include "topics.h"
#include "wifi_link.h"

static const char *TAG = "main";

static char s_device_id[DEVICE_ID_LEN + 1];

/* In setup mode the button can still wipe half-finished settings. */
static void on_setup_button(bool long_press)
{
    if (!long_press) return;
    ESP_LOGW(TAG, "button held 5 s: erasing settings");
    if (settings_erase() == ESP_OK) restart_later(NODE_RESTART_DELAY_MS);
}

static void run_setup_mode(void)
{
    char ap_name[33];
    led_control_set(LED_MODE_BLINK, 100);
    ESP_ERROR_CHECK(wifi_link_start_setup_ap(ap_name, sizeof ap_name));
    ESP_ERROR_CHECK(setup_portal_start(s_device_id));
    ESP_ERROR_CHECK(button_start(on_setup_button));
}

void app_main(void)
{
    ESP_ERROR_CHECK(settings_init());
    const node_settings_t *s = settings_get();

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    device_id_from_mac(mac, s_device_id);
    ESP_LOGI(TAG, "sub3 MQTT node v%s, id %s, reset: %s",
             esp_app_get_description()->version, s_device_id, reset_reason_str());

    ESP_ERROR_CHECK(led_control_start());
    ESP_ERROR_CHECK(wifi_link_init(s->name));

    if (!settings_complete(s)) {
        ESP_LOGW(TAG, "not configured yet");
        run_setup_mode();
        return;
    }
    ESP_ERROR_CHECK(node_start(s, s_device_id));
}
