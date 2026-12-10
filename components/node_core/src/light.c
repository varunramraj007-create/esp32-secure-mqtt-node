#include "light.h"

#include "text_match.h"

static const char *const EFFECT_NAMES[LIGHT_EFFECT_COUNT] = {
    [LIGHT_EFFECT_SOLID]   = "solid",
    [LIGHT_EFFECT_BLINK]   = "blink",
    [LIGHT_EFFECT_BREATHE] = "breathe",
};

light_state_t light_default(void)
{
    const light_state_t s = { false, LIGHT_BRIGHTNESS_DEFAULT, LIGHT_EFFECT_SOLID };
    return s;
}

const char *light_effect_name(light_effect_t effect)
{
    return (unsigned)effect < LIGHT_EFFECT_COUNT ? EFFECT_NAMES[effect] : EFFECT_NAMES[0];
}

bool light_effect_parse(const char *text, size_t len, light_effect_t *out)
{
    for (int e = 0; e < LIGHT_EFFECT_COUNT; e++) {
        if (text_equals_ci(text, len, EFFECT_NAMES[e])) {
            if (out != NULL) *out = (light_effect_t)e;
            return true;
        }
    }
    return false;
}

led_mode_t light_led_mode(light_state_t s)
{
    if (!s.on) return LED_MODE_OFF;
    switch (s.effect) {
    case LIGHT_EFFECT_BLINK:   return LED_MODE_BLINK;
    case LIGHT_EFFECT_BREATHE: return LED_MODE_BREATHE;
    default:                   return LED_MODE_ON;
    }
}

int light_led_percent(light_state_t s)
{
    if (!s.on || s.brightness == 0) return 0;
    int pct = (s.brightness * 100 + LIGHT_BRIGHTNESS_MAX / 2) / LIGHT_BRIGHTNESS_MAX;
    return pct > 0 ? pct : 1;                 /* a lit LED never rounds to dark */
}

bool light_equal(light_state_t a, light_state_t b)
{
    return a.on == b.on && a.brightness == b.brightness && a.effect == b.effect;
}
