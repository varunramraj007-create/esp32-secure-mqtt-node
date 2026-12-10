#include "command.h"

#include "text_match.h"

#define BRIGHTNESS_MAX_DIGITS 3

static bool parse_brightness(const char *p, size_t len, int *out)
{
    if (len == 0 || len > BRIGHTNESS_MAX_DIGITS) return false;
    int value = 0;
    for (size_t i = 0; i < len; i++) {
        if (p[i] < '0' || p[i] > '9') return false;
        value = value * 10 + (p[i] - '0');
    }
    if (value > LIGHT_BRIGHTNESS_MAX) return false;
    *out = value;
    return true;
}

static command_kind_t parse_led(const char *p, size_t len)
{
    if (text_equals_ci(p, len, "ON")) return CMD_LIGHT_ON;
    if (text_equals_ci(p, len, "OFF")) return CMD_LIGHT_OFF;
    if (text_equals_ci(p, len, "TOGGLE")) return CMD_LIGHT_TOGGLE;
    return CMD_NONE;
}

static command_kind_t parse_system(const char *p, size_t len)
{
    if (text_equals_ci(p, len, "restart")) return CMD_RESTART;
    if (text_equals_ci(p, len, "identify")) return CMD_IDENTIFY;
    return CMD_NONE;
}

bool command_parse(cmd_topic_t topic, const char *payload, size_t len, command_t *out)
{
    if (out == NULL) return false;
    out->kind = CMD_NONE;
    out->value = 0;
    if (payload == NULL || len == 0 || len > COMMAND_PAYLOAD_MAX) return false;

    command_kind_t kind = CMD_NONE;
    int value = 0;
    light_effect_t effect;
    switch (topic) {
    case CMD_TOPIC_LED:
        kind = parse_led(payload, len);
        break;
    case CMD_TOPIC_BRIGHTNESS:
        if (parse_brightness(payload, len, &value)) kind = CMD_BRIGHTNESS;
        break;
    case CMD_TOPIC_EFFECT:
        if (light_effect_parse(payload, len, &effect)) {
            kind = CMD_EFFECT;
            value = (int)effect;
        }
        break;
    case CMD_TOPIC_SYSTEM:
        kind = parse_system(payload, len);
        break;
    default:
        break;
    }
    out->kind = kind;
    out->value = kind == CMD_NONE ? 0 : value;
    return kind != CMD_NONE;
}

light_state_t light_apply(light_state_t s, const command_t *cmd)
{
    light_state_t next = s;                   /* s itself is never modified */
    if (cmd == NULL) return next;
    switch (cmd->kind) {
    case CMD_LIGHT_ON:     next.on = true;     break;
    case CMD_LIGHT_OFF:    next.on = false;    break;
    case CMD_LIGHT_TOGGLE: next.on = !s.on;    break;
    case CMD_BRIGHTNESS:
        if (cmd->value <= 0) {
            next.on = false;                  /* brightness is remembered */
        } else {
            next.on = true;
            next.brightness = (uint8_t)(cmd->value > LIGHT_BRIGHTNESS_MAX
                                        ? LIGHT_BRIGHTNESS_MAX : cmd->value);
        }
        break;
    case CMD_EFFECT:
        if (cmd->value >= 0 && cmd->value < LIGHT_EFFECT_COUNT) {
            next.on = true;
            next.effect = (light_effect_t)cmd->value;
        }
        break;
    default:
        break;
    }
    return next;
}
