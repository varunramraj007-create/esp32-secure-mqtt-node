/* discovery.h - Home Assistant MQTT discovery messages.
 *
 * Home Assistant listens on "homeassistant/#". When a device publishes a
 * (retained) JSON "config" message there, HA creates the entity by itself:
 * no YAML, no manual setup. One message per entity:
 *
 *   homeassistant/light/<id>/led/config           the LED (on/off, brightness, effects)
 *   homeassistant/sensor/<id>/rssi/config         Wi-Fi signal   (dBm)
 *   homeassistant/sensor/<id>/uptime/config       uptime         (s)
 *   homeassistant/sensor/<id>/heap/config         free memory    (bytes)
 *   homeassistant/event/<id>/button/config        BOOT button presses
 *   homeassistant/button/<id>/restart/config      restart button
 *   homeassistant/button/<id>/identify/config     identify button
 *
 * All of them point at the topics in topics.h and share one "device" block,
 * so HA groups them under a single device card.
 */
#ifndef DISCOVERY_H
#define DISCOVERY_H

#include <stddef.h>

#define DISCOVERY_PREFIX       "homeassistant"
#define DISCOVERY_PAYLOAD_MAX  1024

typedef enum {
    DISC_LIGHT,
    DISC_RSSI,
    DISC_UPTIME,
    DISC_HEAP,
    DISC_BUTTON_EVENT,
    DISC_RESTART,
    DISC_IDENTIFY,
    DISC_COUNT,
} disc_entity_t;

typedef struct {
    const char *device_id;    /* "espnode-a1b2c3" */
    const char *name;         /* shown in HA, e.g. "esp32-node" */
    const char *fw_version;   /* "1.0.0" */
} disc_device_t;

/* Both return the length written, or -1 if it does not fit / bad input. */
int discovery_topic(char *out, size_t cap, const disc_device_t *dev, disc_entity_t e);
int discovery_payload(char *out, size_t cap, const disc_device_t *dev, disc_entity_t e);

#endif
