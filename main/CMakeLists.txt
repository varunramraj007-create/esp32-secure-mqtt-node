idf_component_register(
    SRCS "main.c" "settings.c" "led_control.c" "button.c" "wifi_link.c"
         "setup_portal.c" "time_sync.c" "mqtt_link.c" "node.c" "system_util.c"
    INCLUDE_DIRS "."
    # The setup page is baked into the firmware as a byte array
    EMBED_TXTFILES "www/setup.html"
    PRIV_REQUIRES node_core esp_wifi esp_netif esp_event nvs_flash esp_http_server
                  mqtt esp_app_format esp_driver_ledc esp_driver_gpio esp_timer)
