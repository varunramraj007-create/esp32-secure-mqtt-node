/* payloads.h - the messages the node publishes (besides discovery). */
#ifndef PAYLOADS_H
#define PAYLOADS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "light.h"

#define PAYLOAD_ONLINE   "online"
#define PAYLOAD_OFFLINE  "offline"
#define TELEMETRY_MAX    160

typedef struct {
    int         rssi;         /* dBm */
    uint32_t    uptime_s;
    uint32_t    heap_free;
    uint32_t    heap_min;     /* lowest free heap since boot */
    const char *ip;           /* dotted IPv4 */
} telemetry_t;

/* {"rssi":-55,"uptime":12,"heap":123,"heap_min":100,"ip":"192.168.1.20"}
 * Returns the length, or -1 if it does not fit. */
int payload_telemetry(char *out, size_t cap, const telemetry_t *t);

/* {"event_type":"press"} or {"event_type":"long_press"} */
const char *payload_button_event(bool long_press);

/* "ON" / "OFF" */
const char *payload_light_onoff(light_state_t s);

/* "1".."255": the remembered brightness, also while off (on/off has its own
 * topic). Returns the length, or -1 if it does not fit. */
int payload_light_brightness(char *out, size_t cap, light_state_t s);

#endif
