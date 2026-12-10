/* node_fsm.h - the node's connection state machine, as pure logic.
 *
 *                 no settings
 *   (start) ────────────────────────────► SETUP  (hotspot + setup page)
 *      │ settings ok
 *      ▼
 *   WIFI_WAIT ──Wi-Fi up──► TIME_WAIT ──clock set──► MQTT_WAIT ──connected──► ONLINE
 *      ▲                    (once per boot)            ▲    │                  │
 *      │                                               │    │ failed           │ lost
 *      └──── Wi-Fi down (from any state but SETUP)     │    ▼                  ▼
 *                                                      └─ BACKOFF ◄────────────┘
 *                                                      (wait 1 s, 2 s, 4 s ... 60 s)
 *
 * Why TIME_WAIT: checking the broker's TLS certificate includes checking its
 * dates, which is impossible while the clock still thinks it is 1970.
 *
 * The firmware feeds events in and performs the actions for the state it
 * lands in; all decisions are made here and unit-tested on the PC.
 */
#ifndef NODE_FSM_H
#define NODE_FSM_H

#include <stdbool.h>

typedef enum {
    NODE_BOOT = 0,
    NODE_SETUP,
    NODE_WIFI_WAIT,
    NODE_TIME_WAIT,
    NODE_MQTT_WAIT,
    NODE_ONLINE,
    NODE_BACKOFF,
} node_state_t;

typedef enum {
    EV_START_CONFIGURED,
    EV_START_UNCONFIGURED,
    EV_WIFI_UP,
    EV_WIFI_DOWN,
    EV_TIME_SYNCED,
    EV_MQTT_UP,
    EV_MQTT_DOWN,
    EV_BACKOFF_DONE,
} node_event_t;

typedef struct {
    node_state_t state;
    bool         time_synced;     /* stays true once the clock was set */
    unsigned     mqtt_failures;   /* in a row; 0 after a successful connect */
} node_fsm_t;

void node_fsm_init(node_fsm_t *f);

/* Feed one event; returns the new state (also in f->state). Events that make
 * no sense in the current state are ignored. */
node_state_t node_fsm_handle(node_fsm_t *f, node_event_t ev);

const char *node_state_name(node_state_t s);
const char *node_event_name(node_event_t ev);

#endif
