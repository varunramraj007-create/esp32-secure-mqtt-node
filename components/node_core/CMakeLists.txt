# node_core: plain C logic with no ESP-IDF calls, so the same code is unit-tested
# on your PC (see ../../tests) and used in the firmware.
idf_component_register(SRCS "src/form.c" "src/json_util.c" "src/validate.c"
                            "src/button_fsm.c" "src/led_curve.c" "src/text_match.c"
                            "src/net_validate.c" "src/topics.c" "src/light.c"
                            "src/command.c" "src/backoff.c" "src/node_fsm.c"
                            "src/discovery.c" "src/payloads.c"
                       INCLUDE_DIRS "include")
