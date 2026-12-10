/* led_control.h - drive the on-board LED with PWM (LEDC peripheral).
 * A small task redraws the LED every 20 ms from the current mode/brightness. */
#ifndef LED_CONTROL_H
#define LED_CONTROL_H

#include <stdint.h>

#include "esp_err.h"
#include "led_curve.h"

esp_err_t led_control_start(void);
void      led_control_set(led_mode_t mode, int brightness_pct);

/* Blink fast for duration_ms, on top of whatever is set ("which board is it?"). */
void      led_control_identify(uint32_t duration_ms);

#endif
