#include "payloads.h"

#include <stdio.h>

#include "json_util.h"

#define IP_ESCAPED_MAX 64

int payload_telemetry(char *out, size_t cap, const telemetry_t *t)
{
    char ip[IP_ESCAPED_MAX];
    if (out == NULL || cap == 0 || t == NULL) return -1;
    out[0] = '\0';
    if (json_escape(t->ip ? t->ip : "", ip, sizeof ip) < 0) return -1;
    int n = snprintf(out, cap,
                     "{\"rssi\":%d,\"uptime\":%lu,\"heap\":%lu,\"heap_min\":%lu,\"ip\":\"%s\"}",
                     t->rssi, (unsigned long)t->uptime_s, (unsigned long)t->heap_free,
                     (unsigned long)t->heap_min, ip);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return -1;
    }
    return n;
}

const char *payload_button_event(bool long_press)
{
    return long_press ? "{\"event_type\":\"long_press\"}" : "{\"event_type\":\"press\"}";
}

const char *payload_light_onoff(light_state_t s)
{
    return s.on ? "ON" : "OFF";
}

int payload_light_brightness(char *out, size_t cap, light_state_t s)
{
    if (out == NULL || cap == 0) return -1;
    int n = snprintf(out, cap, "%u", (unsigned)s.brightness);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return -1;
    }
    return n;
}
