#include "node.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "backoff.h"
#include "button.h"
#include "command.h"
#include "discovery.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "led_control.h"
#include "mqtt_link.h"
#include "node_fsm.h"
#include "payloads.h"
#include "system_util.h"
#include "time_sync.h"
#include "topics.h"
#include "wifi_link.h"

static const char *TAG = "node";

#define TICK_MS 1000u                      /* timed duties are checked this often */

typedef enum { MSG_EVENT, MSG_COMMAND, MSG_BUTTON } msg_kind_t;

typedef struct {
    msg_kind_t kind;
    union {
        node_event_t event;
        command_t    command;
        bool         long_press;
    };
} node_msg_t;

static QueueHandle_t s_queue;
static node_fsm_t s_fsm;
static light_state_t s_light;
static const node_settings_t *s_settings;
static char s_id[DEVICE_ID_LEN + 1];
static uint32_t s_state_since;             /* uptime_ms() when the state was entered */
static uint32_t s_last_wifi_retry;
static uint32_t s_last_telemetry;
static uint32_t s_backoff_ms;

/* ---------- reports from other tasks (they only enqueue) ---------- */

static void post(const node_msg_t *m)
{
    if (s_queue == NULL || xQueueSend(s_queue, m, 0) != pdTRUE) {
        ESP_LOGW(TAG, "queue full: dropped message kind %d", (int)m->kind);
    }
}

static void post_event(node_event_t ev)
{
    const node_msg_t m = { .kind = MSG_EVENT, .event = ev };
    post(&m);
}

static void on_wifi(bool up)       { post_event(up ? EV_WIFI_UP : EV_WIFI_DOWN); }
static void on_mqtt(bool up)       { post_event(up ? EV_MQTT_UP : EV_MQTT_DOWN); }
static void on_time(void)          { post_event(EV_TIME_SYNCED); }

static void on_command(const command_t *cmd)
{
    const node_msg_t m = { .kind = MSG_COMMAND, .command = *cmd };
    post(&m);
}

static void on_button(bool long_press)
{
    const node_msg_t m = { .kind = MSG_BUTTON, .long_press = long_press };
    post(&m);
}

/* ---------- publishing (node task only) ---------- */

static bool online(void)
{
    return s_fsm.state == NODE_ONLINE;
}

static void publish(topic_id_t t, const char *payload, int qos, bool retain)
{
    char topic[TOPIC_MAX_LEN];
    if (topic_build(topic, sizeof topic, s_id, t) < 0) return;
    if (mqtt_link_publish(topic, payload, qos, retain) < 0) {
        ESP_LOGW(TAG, "publish to %s failed", topic);
    }
}

static void publish_light(void)
{
    char brightness[8];
    if (!online()) return;
    publish(TOPIC_LED_STATE, payload_light_onoff(s_light), 1, true);
    if (payload_light_brightness(brightness, sizeof brightness, s_light) > 0) {
        publish(TOPIC_BRIGHTNESS_STATE, brightness, 1, true);
    }
    publish(TOPIC_EFFECT_STATE, light_effect_name(s_light.effect), 1, true);
}

static void publish_telemetry(void)
{
    char ip[16], json[TELEMETRY_MAX];
    wifi_link_ip(ip);
    const telemetry_t t = {
        .rssi = wifi_link_rssi(),
        .uptime_s = (uint32_t)(esp_timer_get_time() / 1000000),   /* no 49-day wrap */
        .heap_free = esp_get_free_heap_size(),
        .heap_min = esp_get_minimum_free_heap_size(),
        .ip = ip,
    };
    if (payload_telemetry(json, sizeof json, &t) > 0) publish(TOPIC_TELEMETRY, json, 0, false);
    s_last_telemetry = uptime_ms();
}

/* Discovery configs; empty = "remove this entity" (used before a reset). */
static void publish_discovery(bool remove)
{
    const disc_device_t dev = { s_id, s_settings->name, esp_app_get_description()->version };
    char topic[128], payload[DISCOVERY_PAYLOAD_MAX] = "";
    for (int e = 0; e < DISC_COUNT; e++) {
        if (discovery_topic(topic, sizeof topic, &dev, (disc_entity_t)e) < 0) continue;
        if (remove) payload[0] = '\0';
        else if (discovery_payload(payload, sizeof payload, &dev, (disc_entity_t)e) < 0) continue;
        mqtt_link_publish(topic, payload, 1, true);
    }
}

static void announce(void)
{
    static const topic_id_t COMMANDS[] = {
        TOPIC_LED_SET, TOPIC_BRIGHTNESS_SET, TOPIC_EFFECT_SET, TOPIC_SYSTEM_SET,
    };
    char topic[TOPIC_MAX_LEN];
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
        if (topic_build(topic, sizeof topic, s_id, COMMANDS[i]) > 0) mqtt_link_subscribe(topic, 1);
    }
    publish(TOPIC_STATUS, PAYLOAD_ONLINE, 1, true);
    publish_discovery(false);
    publish_light();
    publish_telemetry();
    ESP_LOGI(TAG, "online as %s (Home Assistant: device '%s')", s_id, s_settings->name);
}

/* ---------- the state machine ---------- */

static void enter(node_state_t state)
{
    uint32_t now = uptime_ms();
    s_state_since = now;
    switch (state) {
    case NODE_WIFI_WAIT:
        mqtt_link_drop();                  /* the old TCP connection is dead anyway */
        s_last_wifi_retry = now;
        break;
    case NODE_TIME_WAIT:
        time_sync_start(on_time);
        break;
    case NODE_MQTT_WAIT:
        mqtt_link_connect();
        break;
    case NODE_ONLINE:
        announce();
        break;
    case NODE_BACKOFF:
        s_backoff_ms = backoff_delay_ms(s_fsm.mqtt_failures - 1u, esp_random());
        ESP_LOGW(TAG, "broker unreachable (failure %u): retrying in %u ms",
                 s_fsm.mqtt_failures, (unsigned)s_backoff_ms);
        break;
    default:
        break;
    }
}

static void feed(node_event_t ev)
{
    node_state_t before = s_fsm.state;
    node_state_t after = node_fsm_handle(&s_fsm, ev);
    if (after == before) return;
    ESP_LOGI(TAG, "%s --%s--> %s", node_state_name(before), node_event_name(ev),
             node_state_name(after));
    enter(after);
}

/* Events can be lost (queue full) or arrive late. Once a second, compare the
 * state machine with what Wi-Fi and MQTT really are, and feed the difference. */
static void reconcile(void)
{
    node_state_t s = s_fsm.state;
    bool needs_wifi = s == NODE_TIME_WAIT || s == NODE_MQTT_WAIT ||
                      s == NODE_ONLINE || s == NODE_BACKOFF;
    bool wifi = wifi_link_is_up();
    if (needs_wifi && !wifi) feed(EV_WIFI_DOWN);
    else if (s == NODE_WIFI_WAIT && wifi) feed(EV_WIFI_UP);

    s = s_fsm.state;
    bool mqtt = mqtt_link_is_connected();
    if (s == NODE_MQTT_WAIT && mqtt) feed(EV_MQTT_UP);
    else if (s == NODE_ONLINE && !mqtt) feed(EV_MQTT_DOWN);
}

/* Timed duties, checked about once a second. */
static void tick(void)
{
    reconcile();
    uint32_t now = uptime_ms();
    uint32_t in_state = now - s_state_since;
    switch (s_fsm.state) {
    case NODE_WIFI_WAIT:
        if (now - s_last_wifi_retry >= NODE_WIFI_RETRY_MS) {
            s_last_wifi_retry = now;
            wifi_link_retry();
        }
        break;
    case NODE_TIME_WAIT:
        time_sync_start(on_time);          /* no-op once started; retries a failed init */
        break;
    case NODE_MQTT_WAIT:
        if (in_state >= NODE_MQTT_CONNECT_TIMEOUT_MS) {
            ESP_LOGW(TAG, "connect attempt timed out");
            mqtt_link_drop();
            feed(EV_MQTT_DOWN);
        }
        break;
    case NODE_BACKOFF:
        if (in_state >= s_backoff_ms) feed(EV_BACKOFF_DONE);
        break;
    case NODE_ONLINE:
        if (now - s_last_telemetry >= NODE_TELEMETRY_MS) publish_telemetry();
        break;
    default:
        break;
    }
}

/* ---------- commands and the button ---------- */

static void set_light(light_state_t next)
{
    s_light = next;
    led_control_set(light_led_mode(s_light), light_led_percent(s_light));
    publish_light();                       /* also when unchanged: HA expects an echo */
}

static void say_goodbye(void)
{
    if (online()) publish(TOPIC_STATUS, PAYLOAD_OFFLINE, 1, true);
    restart_later(NODE_RESTART_DELAY_MS);
}

static void handle_command(const command_t *cmd)
{
    switch (cmd->kind) {
    case CMD_RESTART:
        ESP_LOGW(TAG, "restart requested over MQTT");
        say_goodbye();
        break;
    case CMD_IDENTIFY:
        led_control_identify(NODE_IDENTIFY_MS);
        break;
    default:
        set_light(light_apply(s_light, cmd));
        break;
    }
}

static void handle_button(bool long_press)
{
    if (online()) publish(TOPIC_BUTTON, payload_button_event(long_press), 0, false);
    if (!long_press) {
        const command_t toggle = { CMD_LIGHT_TOGGLE, 0 };
        set_light(light_apply(s_light, &toggle));
        return;
    }
    ESP_LOGW(TAG, "button held 5 s: erasing settings, restarting into setup mode");
    if (settings_erase() != ESP_OK) {
        ESP_LOGE(TAG, "could not erase settings");
        return;
    }
    led_control_identify(NODE_RESTART_DELAY_MS * 2u);
    if (online()) publish_discovery(true);   /* remove this device from Home Assistant */
    say_goodbye();
}

static void node_task(void *arg)
{
    (void)arg;
    node_msg_t m;
    feed(EV_START_CONFIGURED);
    for (;;) {
        if (xQueueReceive(s_queue, &m, pdMS_TO_TICKS(TICK_MS)) == pdTRUE) {
            if (m.kind == MSG_EVENT) feed(m.event);
            else if (m.kind == MSG_COMMAND) handle_command(&m.command);
            else handle_button(m.long_press);
        }
        tick();
    }
}

esp_err_t node_start(const node_settings_t *settings, const char *device_id)
{
    s_settings = settings;
    snprintf(s_id, sizeof s_id, "%s", device_id);
    node_fsm_init(&s_fsm);
    s_light = light_default();
    led_control_set(light_led_mode(s_light), light_led_percent(s_light));

    s_queue = xQueueCreate(NODE_QUEUE_LEN, sizeof(node_msg_t));
    if (s_queue == NULL) return ESP_ERR_NO_MEM;

    const mqtt_link_cbs_t cbs = { .on_link = on_mqtt, .on_command = on_command };
    esp_err_t err = mqtt_link_init(settings, s_id, &cbs);
    if (err == ESP_OK) err = button_start(on_button);
    if (err == ESP_OK) err = wifi_link_start_station(settings->ssid, settings->wifi_pass, on_wifi);
    if (err != ESP_OK) return err;
    if (xTaskCreate(node_task, "node", NODE_TASK_STACK, NULL, NODE_TASK_PRIO, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
