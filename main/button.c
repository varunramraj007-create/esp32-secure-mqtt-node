#include "button.h"

#include "app_config.h"
#include "button_fsm.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "system_util.h"

static button_cb_t s_on_press;

static void button_task(void *arg)
{
    (void)arg;
    btn_fsm_t fsm;
    btn_fsm_init(&fsm, uptime_ms());
    for (;;) {
        bool pressed = gpio_get_level(NODE_BUTTON_GPIO) == 0;   /* active low */
        btn_event_t evt = btn_fsm_update(&fsm, pressed, uptime_ms());
        if (evt == BTN_EVT_SHORT) s_on_press(false);
        else if (evt == BTN_EVT_LONG) s_on_press(true);
        vTaskDelay(pdMS_TO_TICKS(NODE_BUTTON_POLL_MS));
    }
}

esp_err_t button_start(button_cb_t on_press)
{
    if (on_press == NULL) return ESP_ERR_INVALID_ARG;
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << NODE_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    s_on_press = on_press;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;
    if (xTaskCreate(button_task, "button", 3072, NULL, 4, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
