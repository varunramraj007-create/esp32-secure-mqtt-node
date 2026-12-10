#include "discovery.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>

#include "json_util.h"
#include "light.h"
#include "topics.h"

#define ESCAPED_MAX 128

typedef struct {
    const char *component;   /* HA platform: light, sensor, event, button */
    const char *object;      /* last part of the unique id */
} entity_info_t;

static const entity_info_t ENTITIES[DISC_COUNT] = {
    [DISC_LIGHT]        = { "light",  "led"      },
    [DISC_RSSI]         = { "sensor", "rssi"     },
    [DISC_UPTIME]       = { "sensor", "uptime"   },
    [DISC_HEAP]         = { "sensor", "heap"     },
    [DISC_BUTTON_EVENT] = { "event",  "button"   },
    [DISC_RESTART]      = { "button", "restart"  },
    [DISC_IDENTIFY]     = { "button", "identify" },
};

/* Append-only text buffer: once something does not fit, ok stays false. */
typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    bool   ok;
} sbuf_t;

static void sb_add(sbuf_t *b, const char *fmt, ...)
{
    if (!b->ok) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b->buf + b->len, b->cap - b->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= b->cap - b->len) {
        b->ok = false;
        return;
    }
    b->len += (size_t)n;
}

/* ,"<key>":"espnode/<id>/<topic>" */
static void sb_topic(sbuf_t *b, const char *key, const char *id, topic_id_t t)
{
    char topic[TOPIC_MAX_LEN];
    if (topic_build(topic, sizeof topic, id, t) < 0) {
        b->ok = false;
        return;
    }
    sb_add(b, ",\"%s\":\"%s\"", key, topic);
}

int discovery_topic(char *out, size_t cap, const disc_device_t *dev, disc_entity_t e)
{
    if (out == NULL || cap == 0) return -1;
    out[0] = '\0';
    if (dev == NULL || (unsigned)e >= DISC_COUNT || !device_id_valid(dev->device_id)) return -1;
    int n = snprintf(out, cap, DISCOVERY_PREFIX "/%s/%s/%s/config",
                     ENTITIES[e].component, dev->device_id, ENTITIES[e].object);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return -1;
    }
    return n;
}

static void add_light(sbuf_t *b, const char *id)
{
    sb_add(b, ",\"name\":\"LED\"");
    sb_topic(b, "command_topic", id, TOPIC_LED_SET);
    sb_topic(b, "state_topic", id, TOPIC_LED_STATE);
    sb_add(b, ",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"");
    sb_topic(b, "brightness_command_topic", id, TOPIC_BRIGHTNESS_SET);
    sb_topic(b, "brightness_state_topic", id, TOPIC_BRIGHTNESS_STATE);
    sb_add(b, ",\"brightness_scale\":%d", LIGHT_BRIGHTNESS_MAX);
    sb_topic(b, "effect_command_topic", id, TOPIC_EFFECT_SET);
    sb_topic(b, "effect_state_topic", id, TOPIC_EFFECT_STATE);
    sb_add(b, ",\"effect_list\":[");
    for (int i = 0; i < LIGHT_EFFECT_COUNT; i++) {
        sb_add(b, "%s\"%s\"", i ? "," : "", light_effect_name((light_effect_t)i));
    }
    sb_add(b, "]");
}

static void add_sensor(sbuf_t *b, const char *id, const char *name, const char *field,
                       const char *unit, const char *device_class, const char *state_class)
{
    sb_add(b, ",\"name\":\"%s\"", name);
    sb_topic(b, "state_topic", id, TOPIC_TELEMETRY);
    sb_add(b, ",\"value_template\":\"{{ value_json.%s }}\",\"unit_of_measurement\":\"%s\""
              ",\"device_class\":\"%s\",\"state_class\":\"%s\""
              ",\"entity_category\":\"diagnostic\"",
           field, unit, device_class, state_class);
}

static void add_button(sbuf_t *b, const char *id, const char *name, const char *press,
                       const char *category)
{
    sb_add(b, ",\"name\":\"%s\"", name);
    sb_topic(b, "command_topic", id, TOPIC_SYSTEM_SET);
    sb_add(b, ",\"payload_press\":\"%s\",\"device_class\":\"%s\",\"entity_category\":\"%s\"",
           press, press, category);
}

static void add_entity(sbuf_t *b, const char *id, disc_entity_t e)
{
    switch (e) {
    case DISC_LIGHT:
        add_light(b, id);
        break;
    case DISC_RSSI:
        add_sensor(b, id, "Wi-Fi signal", "rssi", "dBm", "signal_strength", "measurement");
        break;
    case DISC_UPTIME:
        add_sensor(b, id, "Uptime", "uptime", "s", "duration", "total_increasing");
        break;
    case DISC_HEAP:
        add_sensor(b, id, "Free memory", "heap", "B", "data_size", "measurement");
        break;
    case DISC_BUTTON_EVENT:
        sb_add(b, ",\"name\":\"BOOT button\"");
        sb_topic(b, "state_topic", id, TOPIC_BUTTON);
        sb_add(b, ",\"event_types\":[\"press\",\"long_press\"]");
        break;
    case DISC_RESTART:
        add_button(b, id, "Restart", "restart", "config");
        break;
    case DISC_IDENTIFY:
        add_button(b, id, "Identify", "identify", "diagnostic");
        break;
    default:
        b->ok = false;
        break;
    }
}

int discovery_payload(char *out, size_t cap, const disc_device_t *dev, disc_entity_t e)
{
    char name[ESCAPED_MAX], version[ESCAPED_MAX];
    if (out == NULL || cap == 0) return -1;
    out[0] = '\0';
    if (dev == NULL || (unsigned)e >= DISC_COUNT || !device_id_valid(dev->device_id)) return -1;
    if (json_escape(dev->name ? dev->name : "", name, sizeof name) < 0 ||
        json_escape(dev->fw_version ? dev->fw_version : "", version, sizeof version) < 0) {
        return -1;
    }

    const char *id = dev->device_id;
    sbuf_t b = { out, cap, 0, true };
    sb_add(&b, "{\"unique_id\":\"%s_%s\"", id, ENTITIES[e].object);
    add_entity(&b, id, e);
    sb_topic(&b, "availability_topic", id, TOPIC_STATUS);
    sb_add(&b, ",\"payload_available\":\"online\",\"payload_not_available\":\"offline\"");
    sb_add(&b, ",\"device\":{\"identifiers\":[\"%s\"],\"name\":\"%s\","
               "\"manufacturer\":\"Espressif\",\"model\":\"ESP32\",\"sw_version\":\"%s\"}}",
           id, name, version);
    if (!b.ok) {
        out[0] = '\0';
        return -1;
    }
    return (int)b.len;
}
