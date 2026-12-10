#include "topics.h"

#include <stdio.h>
#include <string.h>

#define ID_PREFIX     "espnode-"
#define ID_HEX_DIGITS 6

static const char *const SUFFIX[TOPIC_COUNT] = {
    [TOPIC_STATUS]           = "status",
    [TOPIC_LED_STATE]        = "led/state",
    [TOPIC_BRIGHTNESS_STATE] = "led/brightness",
    [TOPIC_EFFECT_STATE]     = "led/effect",
    [TOPIC_BUTTON]           = "button",
    [TOPIC_TELEMETRY]        = "telemetry",
    [TOPIC_LED_SET]          = "led/set",
    [TOPIC_BRIGHTNESS_SET]   = "led/brightness/set",
    [TOPIC_EFFECT_SET]       = "led/effect/set",
    [TOPIC_SYSTEM_SET]       = "system/set",
};

static const struct {
    topic_id_t  topic;
    cmd_topic_t cmd;
} COMMANDS[] = {
    { TOPIC_LED_SET,        CMD_TOPIC_LED        },
    { TOPIC_BRIGHTNESS_SET, CMD_TOPIC_BRIGHTNESS },
    { TOPIC_EFFECT_SET,     CMD_TOPIC_EFFECT     },
    { TOPIC_SYSTEM_SET,     CMD_TOPIC_SYSTEM     },
};

void device_id_from_mac(const uint8_t mac[6], char out[DEVICE_ID_LEN + 1])
{
    snprintf(out, DEVICE_ID_LEN + 1, ID_PREFIX "%02x%02x%02x", mac[3], mac[4], mac[5]);
}

bool device_id_valid(const char *id)
{
    size_t prefix = strlen(ID_PREFIX);
    if (id == NULL || strlen(id) != DEVICE_ID_LEN) return false;
    if (strncmp(id, ID_PREFIX, prefix) != 0) return false;
    for (size_t i = prefix; i < prefix + ID_HEX_DIGITS; i++) {
        char c = id[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

int topic_build(char *out, size_t cap, const char *device_id, topic_id_t id)
{
    if (out == NULL || cap == 0) return -1;
    out[0] = '\0';
    if ((unsigned)id >= TOPIC_COUNT || !device_id_valid(device_id)) return -1;
    int n = snprintf(out, cap, TOPIC_ROOT "/%s/%s", device_id, SUFFIX[id]);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return -1;
    }
    return n;
}

cmd_topic_t topic_match_command(const char *topic, size_t len, const char *device_id)
{
    if (topic == NULL) return CMD_TOPIC_UNKNOWN;
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
        char want[TOPIC_MAX_LEN];
        int n = topic_build(want, sizeof want, device_id, COMMANDS[i].topic);
        if (n > 0 && (size_t)n == len && memcmp(want, topic, len) == 0) return COMMANDS[i].cmd;
    }
    return CMD_TOPIC_UNKNOWN;
}
