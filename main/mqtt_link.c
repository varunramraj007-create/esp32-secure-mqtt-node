#include "mqtt_link.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "esp_log.h"
#include "mqtt_client.h"
#include "payloads.h"
#include "topics.h"

static const char *TAG = "mqtt";

static esp_mqtt_client_handle_t s_client;
static mqtt_link_cbs_t s_cbs;
static char s_device_id[DEVICE_ID_LEN + 1];
static char s_will_topic[TOPIC_MAX_LEN];
static bool s_started;            /* esp_mqtt_client_start() done (never stopped) */
static atomic_bool s_connected;   /* written by the esp-mqtt task, read by the node task */

static void log_error(const esp_mqtt_error_codes_t *e)
{
    if (e == NULL) return;
    if (e->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
        ESP_LOGW(TAG, "network/TLS error: esp-tls 0x%x, TLS stack 0x%x, socket errno %d",
                 (unsigned)e->esp_tls_last_esp_err, (unsigned)e->esp_tls_stack_err,
                 e->esp_transport_sock_errno);
    } else if (e->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
        ESP_LOGW(TAG, "broker refused the login (code %d): check user/password and ACL",
                 e->connect_return_code);
    }
}

/* Commands are tiny: anything split over several events is not one of ours. */
static void handle_data(const esp_mqtt_event_handle_t e)
{
    if (e->current_data_offset != 0 || e->data_len != e->total_data_len) return;
    if (e->retain) {
        /* A retained command would run again on every connect: a stray
         * retained "restart" would be a boot loop. Commands must be live. */
        ESP_LOGW(TAG, "ignored retained message on %.*s", e->topic_len, e->topic);
        return;
    }
    cmd_topic_t topic = topic_match_command(e->topic, (size_t)e->topic_len, s_device_id);
    command_t cmd;
    if (!command_parse(topic, e->data, (size_t)e->data_len, &cmd)) {
        ESP_LOGW(TAG, "ignored message on %.*s (%d bytes)", e->topic_len, e->topic, e->data_len);
        return;
    }
    s_cbs.on_command(&cmd);
}

static void on_mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t e = data;
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "connected to the broker (TLS)");
        atomic_store(&s_connected, true);
        s_cbs.on_link(true);
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "disconnected from the broker");
        atomic_store(&s_connected, false);
        s_cbs.on_link(false);
        break;
    case MQTT_EVENT_ERROR:
        log_error(e->error_handle);
        break;
    case MQTT_EVENT_DATA:
        handle_data(e);
        break;
    default:
        break;
    }
}

esp_err_t mqtt_link_init(const node_settings_t *s, const char *device_id,
                         const mqtt_link_cbs_t *cbs)
{
    if (cbs == NULL || cbs->on_link == NULL || cbs->on_command == NULL) return ESP_ERR_INVALID_ARG;
    s_cbs = *cbs;
    snprintf(s_device_id, sizeof s_device_id, "%s", device_id);
    if (topic_build(s_will_topic, sizeof s_will_topic, device_id, TOPIC_STATUS) < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    const esp_mqtt_client_config_t cfg = {
        .broker.address.uri = s->broker_uri,
        .broker.verification.certificate = s->ca_pem,           /* PEM: length incl. NUL */
        .broker.verification.certificate_len = strlen(s->ca_pem) + 1,
        .credentials.username = s->mqtt_user,
        .credentials.client_id = s_device_id,
        .credentials.authentication.password = s->mqtt_pass,
        .session.last_will.topic = s_will_topic,
        .session.last_will.msg = PAYLOAD_OFFLINE,
        .session.last_will.qos = 1,
        .session.last_will.retain = 1,
        .session.keepalive = NODE_MQTT_KEEPALIVE_S,
        .network.disable_auto_reconnect = true,
        .network.timeout_ms = NODE_MQTT_NETWORK_TIMEOUT_MS,
        .buffer.size = NODE_MQTT_BUFFER_SIZE,                  /* discovery JSON is ~750 B */
        .buffer.out_size = NODE_MQTT_BUFFER_SIZE,
    };
    s_client = esp_mqtt_client_init(&cfg);
    if (s_client == NULL) return ESP_ERR_NO_MEM;
    return esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, on_mqtt_event, NULL);
}

/* One client for the whole run: started once, never stopped. (Stopping and
 * restarting esp-mqtt races with its task start-up, and stop() blocks.) */
void mqtt_link_connect(void)
{
    if (s_client == NULL) return;
    if (!s_started) {
        esp_err_t err = esp_mqtt_client_start(s_client);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "start failed: %s", esp_err_to_name(err));
            return;                        /* the node's connect timeout retries */
        }
        s_started = true;
        return;
    }
    /* Works only while the client waits to reconnect. Otherwise it is busy
     * connecting or still connected; it reports CONNECTED or DISCONNECTED
     * soon, and the node's connect timeout is the backstop. */
    if (esp_mqtt_client_reconnect(s_client) != ESP_OK) {
        ESP_LOGD(TAG, "reconnect not possible right now (client busy)");
    }
}

void mqtt_link_drop(void)
{
    if (s_client == NULL || !s_started) return;
    esp_mqtt_client_disconnect(s_client);  /* only sets a flag: never blocks */
}

bool mqtt_link_is_connected(void)
{
    return atomic_load(&s_connected);
}

int mqtt_link_publish(const char *topic, const char *payload, int qos, bool retain)
{
    if (s_client == NULL) return -1;
    return esp_mqtt_client_publish(s_client, topic, payload, 0, qos, retain ? 1 : 0);
}

int mqtt_link_subscribe(const char *topic, int qos)
{
    if (s_client == NULL) return -1;
    return esp_mqtt_client_subscribe_single(s_client, topic, qos);
}
