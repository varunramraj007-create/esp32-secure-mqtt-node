/* light.h - the LED as Home Assistant sees it: on/off, brightness 1..255 and
 * an effect. Updates return a NEW state (the old one is never modified), which
 * keeps the firmware's "what changed?" logic simple and testable. */
#ifndef LIGHT_H
#define LIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "led_curve.h"

#define LIGHT_BRIGHTNESS_MAX     255
#define LIGHT_BRIGHTNESS_DEFAULT 128

typedef enum {
    LIGHT_EFFECT_SOLID = 0,
    LIGHT_EFFECT_BLINK,
    LIGHT_EFFECT_BREATHE,
    LIGHT_EFFECT_COUNT,
} light_effect_t;

typedef struct {
    bool           on;
    uint8_t        brightness;   /* 1..255, kept while off so ON restores it */
    light_effect_t effect;
} light_state_t;

light_state_t light_default(void);     /* off, brightness 128, solid */

const char *light_effect_name(light_effect_t effect);   /* "solid", ... */
/* Parse a (not NUL-terminated) effect name, case-insensitive. */
bool light_effect_parse(const char *text, size_t len, light_effect_t *out);

/* For the PWM driver: which led_curve mode, and how bright (0..100 %). */
led_mode_t light_led_mode(light_state_t s);
int        light_led_percent(light_state_t s);

bool light_equal(light_state_t a, light_state_t b);

#endif
