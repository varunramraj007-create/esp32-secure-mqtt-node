#include "node_fsm.h"

#include <stddef.h>

void node_fsm_init(node_fsm_t *f)
{
    f->state = NODE_BOOT;
    f->time_synced = false;
    f->mqtt_failures = 0;
}

static node_state_t from_boot(node_event_t ev)
{
    if (ev == EV_START_CONFIGURED) return NODE_WIFI_WAIT;
    if (ev == EV_START_UNCONFIGURED) return NODE_SETUP;
    return NODE_BOOT;
}

/* Every state after BOOT except SETUP. */
static node_state_t running(node_fsm_t *f, node_event_t ev)
{
    node_state_t s = f->state;
    switch (ev) {
    case EV_WIFI_DOWN:
        f->mqtt_failures = 0;                 /* fresh start once Wi-Fi is back */
        return NODE_WIFI_WAIT;
    case EV_WIFI_UP:
        if (s != NODE_WIFI_WAIT) return s;
        return f->time_synced ? NODE_MQTT_WAIT : NODE_TIME_WAIT;
    case EV_TIME_SYNCED:
        f->time_synced = true;
        return s == NODE_TIME_WAIT ? NODE_MQTT_WAIT : s;
    case EV_MQTT_UP:
        if (s != NODE_MQTT_WAIT) return s;
        f->mqtt_failures = 0;
        return NODE_ONLINE;
    case EV_MQTT_DOWN:
        if (s != NODE_MQTT_WAIT && s != NODE_ONLINE) return s;
        f->mqtt_failures++;
        return NODE_BACKOFF;
    case EV_BACKOFF_DONE:
        return s == NODE_BACKOFF ? NODE_MQTT_WAIT : s;
    default:
        return s;                             /* START_* only matter in BOOT */
    }
}

node_state_t node_fsm_handle(node_fsm_t *f, node_event_t ev)
{
    if (f->state == NODE_BOOT) {
        f->state = from_boot(ev);
    } else if (f->state != NODE_SETUP) {      /* SETUP ends only with a restart */
        f->state = running(f, ev);
    }
    return f->state;
}

const char *node_state_name(node_state_t s)
{
    static const char *const NAMES[] = {
        "boot", "setup", "wifi-wait", "time-wait", "mqtt-wait", "online", "backoff",
    };
    return (unsigned)s < sizeof NAMES / sizeof NAMES[0] ? NAMES[s] : "?";
}

const char *node_event_name(node_event_t ev)
{
    static const char *const NAMES[] = {
        "start-configured", "start-unconfigured", "wifi-up", "wifi-down",
        "time-synced", "mqtt-up", "mqtt-down", "backoff-done",
    };
    return (unsigned)ev < sizeof NAMES / sizeof NAMES[0] ? NAMES[ev] : "?";
}
