/* topics.h - every MQTT topic this node uses, built from its device id.
 *
 * MQTT is publish/subscribe: devices send messages to TOPICS (paths like
 * "espnode/espnode-a1b2c3/led/state") and anyone SUBSCRIBED to a topic gets
 * them. The broker in the middle only routes messages.
 *
 *   espnode/<id>/status               "online" / "offline"      (retained, last will)
 *   espnode/<id>/led/state            "ON" / "OFF"              (retained)
 *   espnode/<id>/led/brightness       "0".."255"                (retained)
 *   espnode/<id>/led/effect           "solid" / "blink" / ...   (retained)
 *   espnode/<id>/button               {"event_type":"press"}    (event)
 *   espnode/<id>/telemetry            {"rssi":-55,...}          (every 30 s)
 *   espnode/<id>/led/set              <- "ON" / "OFF" / "TOGGLE"
 *   espnode/<id>/led/brightness/set   <- "0".."255"
 *   espnode/<id>/led/effect/set       <- "solid" / "blink" / "breathe"
 *   espnode/<id>/system/set           <- "restart" / "identify"
 */
#ifndef TOPICS_H
#define TOPICS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TOPIC_ROOT       "espnode"
#define TOPIC_MAX_LEN    96
#define DEVICE_ID_LEN    14          /* "espnode-a1b2c3" */

typedef enum {
    TOPIC_STATUS,
    TOPIC_LED_STATE,
    TOPIC_BRIGHTNESS_STATE,
    TOPIC_EFFECT_STATE,
    TOPIC_BUTTON,
    TOPIC_TELEMETRY,
    TOPIC_LED_SET,
    TOPIC_BRIGHTNESS_SET,
    TOPIC_EFFECT_SET,
    TOPIC_SYSTEM_SET,
    TOPIC_COUNT,
} topic_id_t;

/* Which command an incoming message is (only the *_SET topics are commands). */
typedef enum {
    CMD_TOPIC_UNKNOWN = 0,
    CMD_TOPIC_LED,
    CMD_TOPIC_BRIGHTNESS,
    CMD_TOPIC_EFFECT,
    CMD_TOPIC_SYSTEM,
} cmd_topic_t;

/* "espnode-" + the last 3 bytes of the MAC in lowercase hex. */
void device_id_from_mac(const uint8_t mac[6], char out[DEVICE_ID_LEN + 1]);

/* true for exactly "espnode-" + 6 lowercase hex digits (so no MQTT wildcard
 * or "/" can ever end up inside a topic). */
bool device_id_valid(const char *device_id);

/* Write the full topic; returns its length, or -1 if it does not fit or the
 * id is invalid. */
int topic_build(char *out, size_t cap, const char *device_id, topic_id_t id);

/* Classify an incoming topic (NOT NUL-terminated, as esp-mqtt delivers it).
 * Anything that is not exactly one of OUR command topics is UNKNOWN. */
cmd_topic_t topic_match_command(const char *topic, size_t len, const char *device_id);

#endif
