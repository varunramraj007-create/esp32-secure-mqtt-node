# sub3 - Secure MQTT smart-home node (ESP-IDF project)
# Build:  idf.py build      Flash + watch:  idf.py -p COM5 flash monitor
cmake_minimum_required(VERSION 3.16)

# The firmware version comes from version.txt (ESP-IDF reads it automatically)
# and is reported to Home Assistant as the device's "sw_version".

# Build only "main" and what it needs (faster, smaller). Tested with ESP-IDF v5.4.4.
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(mqtt_node)
