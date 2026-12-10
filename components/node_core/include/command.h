/* command.h - turn an incoming MQTT message into a command, strictly.
 *
 * Anyone allowed to publish on our topics can send us anything, so a payload
 * is only accepted if it is EXACTLY one of the expected words or a plain
 * number in range. Everything else is rejected (and logged by the firmware).
 */
#ifndef COMMAND_H
#define COMMAND_H

#include <stdbool.h>
#include <stddef.h>

#include "light.h"
#include "topics.h"

#define COMMAND_PAYLOAD_MAX 16   /* longest valid payload is "breathe" */

typedef enum {
    CMD_NONE = 0,
    CMD_LIGHT_ON,
    CMD_LIGHT_OFF,
    CMD_LIGHT_TOGGLE,
    CMD_BRIGHTNESS,      /* value: 0..255 (0 = off, like Home Assistant) */
    CMD_EFFECT,          /* value: light_effect_t */
    CMD_RESTART,
    CMD_IDENTIFY,        /* blink fast for a few seconds: "which board is it?" */
} command_kind_t;

typedef struct {
    command_kind_t kind;
    int            value;
} command_t;

/* Payload is NOT NUL-terminated. Returns false (and kind = CMD_NONE) if invalid. */
bool command_parse(cmd_topic_t topic, const char *payload, size_t len, command_t *out);

/* Apply a light command; returns the new state. Non-light commands return s unchanged. */
light_state_t light_apply(light_state_t s, const command_t *cmd);

#endif
