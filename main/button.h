/* button.h - the on-board BOOT button.
 *   short press      -> callback(false): the node toggles the LED and tells Home Assistant
 *   held 5 seconds   -> callback(true):  the node erases its settings (back to setup mode)
 */
#ifndef BUTTON_H
#define BUTTON_H

#include <stdbool.h>

#include "esp_err.h"

typedef void (*button_cb_t)(bool long_press);

esp_err_t button_start(button_cb_t on_press);

#endif
