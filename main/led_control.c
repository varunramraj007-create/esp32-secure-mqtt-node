#include "led_control.h"

#include "app_config.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "system_util.h"

static const char *TAG = "led";

#define LED_SPEED_MODE LEDC_LOW_SPEED_MODE
#define LED_TIMER      LEDC_TIMER_0
#define LED_CHANNEL    LEDC_CHANNEL_0

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static led_mode_t s_mode = LED_MODE_OFF;
static int s_brightness;
static uint32_t s_identify_until;      /* uptime_ms(); 0 = not identifying */

static esp_err_t pwm_init(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LED_SPEED_MODE,
        .duty_resolution = (ledc_timer_bit_t)NODE_LED_PWM_BITS,
        .timer_num = LED_TIMER,
        .freq_hz = NODE_LED_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t channel = {
        .gpio_num = NODE_LED_GPIO,
        .speed_mode = LED_SPEED_MODE,
        .channel = LED_CHANNEL,
        .timer_sel = LED_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    esp_err_t err = ledc_timer_config(&timer);
    return err == ESP_OK ? ledc_channel_config(&channel) : err;
}

/* Brightness the LED should have right now (0..100 %). */
static int current_level(uint32_t now)
{
    portENTER_CRITICAL(&s_lock);
    led_mode_t mode = s_mode;
    int brightness = s_brightness;
    uint32_t until = s_identify_until;
    portEXIT_CRITICAL(&s_lock);

    if (until != 0 && (int32_t)(until - now) > 0) {        /* wrap-safe compare */
        return ((now / NODE_IDENTIFY_HALF_MS) % 2u) ? 100 : 0;
    }
    return led_level_at(mode, brightness, now);
}

static void led_task(void *arg)
{
    (void)arg;
    uint32_t last_duty = UINT32_MAX;
    for (;;) {
        uint32_t duty = led_percent_to_duty(current_level(uptime_ms()), NODE_LED_PWM_BITS);
        if (duty != last_duty) {                 /* only touch hardware on change */
            ledc_set_duty(LED_SPEED_MODE, LED_CHANNEL, duty);
            ledc_update_duty(LED_SPEED_MODE, LED_CHANNEL);
            last_duty = duty;
        }
        vTaskDelay(pdMS_TO_TICKS(NODE_LED_UPDATE_MS));
    }
}

esp_err_t led_control_start(void)
{
    esp_err_t err = pwm_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PWM init failed: %s", esp_err_to_name(err));
        return err;
    }
    if (xTaskCreate(led_task, "led", 2048, NULL, 3, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}

void led_control_set(led_mode_t mode, int brightness_pct)
{
    if ((unsigned)mode >= LED_MODE_COUNT) mode = LED_MODE_OFF;
    if (brightness_pct < 0) brightness_pct = 0;
    if (brightness_pct > 100) brightness_pct = 100;
    portENTER_CRITICAL(&s_lock);
    s_mode = mode;
    s_brightness = brightness_pct;
    portEXIT_CRITICAL(&s_lock);
}

void led_control_identify(uint32_t duration_ms)
{
    uint32_t until = uptime_ms() + duration_ms;
    if (until == 0) until = 1;                   /* 0 means "not identifying" */
    portENTER_CRITICAL(&s_lock);
    s_identify_until = until;
    portEXIT_CRITICAL(&s_lock);
}
