/* app_config.h - every pin, name and timing used by sub3, in one place. */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Pins (ESP32 DevKit V1) */
#define NODE_LED_GPIO              2       /* on-board blue LED, active high   */
#define NODE_BUTTON_GPIO           0       /* on-board BOOT button, low = held */

/* Names */
#define NODE_DEFAULT_NAME          "esp32-node"
#define NODE_SETUP_AP_PREFIX       "ESP32-Node-"   /* + last 4 hex digits of MAC */
#define NODE_SETUP_AP_CHANNEL      1
#define NODE_SETUP_AP_MAX_CLIENTS  4

/* LED */
#define NODE_LED_PWM_HZ            5000
#define NODE_LED_PWM_BITS          13      /* duty 0..8191 */
#define NODE_LED_UPDATE_MS         20
#define NODE_IDENTIFY_MS           5000    /* "identify": fast blink this long */
#define NODE_IDENTIFY_HALF_MS      100

/* Button */
#define NODE_BUTTON_POLL_MS        10

/* Wi-Fi */
#define NODE_WIFI_RETRY_MS         5000    /* try to rejoin every 5 s, forever */
#define NODE_WIFI_SCAN_MAX         20

/* Clock (needed to check the broker certificate's dates) */
#define NODE_NTP_SERVER            "pool.ntp.org"

/* MQTT */
#define NODE_MQTT_KEEPALIVE_S         30
#define NODE_MQTT_NETWORK_TIMEOUT_MS  10000
#define NODE_MQTT_CONNECT_TIMEOUT_MS  45000  /* give up on one attempt after this */
#define NODE_TELEMETRY_MS             30000
#define NODE_MQTT_BUFFER_SIZE         2048

/* Tasks */
#define NODE_QUEUE_LEN             32
#define NODE_TASK_STACK            6144     /* builds discovery JSON */
#define NODE_TASK_PRIO             5

/* Setup page */
#define NODE_RESTART_DELAY_MS      1500     /* let the HTTP reply reach the browser */
#define NODE_SETUP_BODY_MAX        16384    /* the CA certificate, URL-encoded */

#endif
