/* mqtt_link.h - the encrypted connection to the MQTT broker (esp-mqtt).
 *
 * TLS: the broker must present a certificate signed by OUR certificate
 * authority (the CA pasted into the setup page) and issued for the exact
 * host/IP in the broker URI. Anything else - another machine pretending to be
 * the broker, an expired certificate - and the connection is refused.
 *
 * Last will: when connecting, the node tells the broker "if I vanish without
 * saying goodbye, publish 'offline' on my status topic for me". That is how
 * Home Assistant shows the device as unavailable after a power cut.
 *
 * Reconnecting is NOT automatic here: the node state machine decides when
 * (back-off), and calls mqtt_link_connect() again.
 *
 * Retained messages on command topics are ignored: a command must be live.
 *
 * Callbacks run on the esp-mqtt task: keep them short (post to a queue).
 */
#ifndef MQTT_LINK_H
#define MQTT_LINK_H

#include <stdbool.h>

#include "command.h"
#include "esp_err.h"
#include "settings.h"

typedef struct {
    void (*on_link)(bool up);
    void (*on_command)(const command_t *cmd);
} mqtt_link_cbs_t;

esp_err_t mqtt_link_init(const node_settings_t *s, const char *device_id,
                         const mqtt_link_cbs_t *cbs);

void mqtt_link_connect(void);       /* start, or reconnect after a failure */
void mqtt_link_drop(void);          /* drop the connection (e.g. Wi-Fi went away); never blocks */
bool mqtt_link_is_connected(void);  /* true between CONNECTED and DISCONNECTED */

/* Return the message id (>= 0) or -1. Call only from the node task. */
int  mqtt_link_publish(const char *topic, const char *payload, int qos, bool retain);
int  mqtt_link_subscribe(const char *topic, int qos);

#endif
