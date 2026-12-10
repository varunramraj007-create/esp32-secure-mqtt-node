/* node.h - the node task: the one place where decisions are made.
 *
 * Wi-Fi, the clock, MQTT and the button only REPORT things (through a queue);
 * this task feeds those reports into the state machine (node_fsm.c) and does
 * what the new state needs: join Wi-Fi, set the clock, connect to the broker,
 * announce itself to Home Assistant, wait and retry.
 *
 * Because only this task touches the LED state and publishes, there is no
 * shared data to lock.
 */
#ifndef NODE_H
#define NODE_H

#include "esp_err.h"
#include "settings.h"

esp_err_t node_start(const node_settings_t *settings, const char *device_id);

#endif
