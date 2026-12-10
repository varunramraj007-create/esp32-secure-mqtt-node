/* test_command.c - strict payload parsing and the light state it drives. */
#include "command.h"
#include "payloads.h"
#include "test_util.h"

static bool parse(cmd_topic_t t, const char *p, command_t *c)
{
    return command_parse(t, p, strlen(p), c);
}

static void test_led_commands(void)
{
    command_t c;
    CHECK(parse(CMD_TOPIC_LED, "ON", &c));
    CHECK_INT(c.kind, CMD_LIGHT_ON);
    CHECK(parse(CMD_TOPIC_LED, "off", &c));
    CHECK_INT(c.kind, CMD_LIGHT_OFF);
    CHECK(parse(CMD_TOPIC_LED, "Toggle", &c));
    CHECK_INT(c.kind, CMD_LIGHT_TOGGLE);
    CHECK(!parse(CMD_TOPIC_LED, "ONN", &c));
    CHECK_INT(c.kind, CMD_NONE);
    CHECK(!parse(CMD_TOPIC_LED, "O", &c));
    CHECK(!parse(CMD_TOPIC_LED, " ON", &c));
    CHECK(!parse(CMD_TOPIC_LED, "", &c));
    CHECK(!command_parse(CMD_TOPIC_LED, "ON", 2, NULL));
    CHECK(!command_parse(CMD_TOPIC_LED, NULL, 2, &c));
    /* only the first `len` bytes count */
    CHECK(command_parse(CMD_TOPIC_LED, "OFFxxxx", 3, &c));
    CHECK_INT(c.kind, CMD_LIGHT_OFF);
}

static void test_brightness_commands(void)
{
    command_t c;
    CHECK(parse(CMD_TOPIC_BRIGHTNESS, "0", &c));
    CHECK_INT(c.kind, CMD_BRIGHTNESS);
    CHECK_INT(c.value, 0);
    CHECK(parse(CMD_TOPIC_BRIGHTNESS, "255", &c));
    CHECK_INT(c.value, 255);
    CHECK(parse(CMD_TOPIC_BRIGHTNESS, "7", &c));
    CHECK_INT(c.value, 7);
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "256", &c));
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "-1", &c));
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "12a", &c));
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "1000", &c));
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "", &c));
    CHECK(!parse(CMD_TOPIC_BRIGHTNESS, "ON", &c));
}

static void test_effect_and_system(void)
{
    command_t c;
    CHECK(parse(CMD_TOPIC_EFFECT, "breathe", &c));
    CHECK_INT(c.kind, CMD_EFFECT);
    CHECK_INT(c.value, LIGHT_EFFECT_BREATHE);
    CHECK(parse(CMD_TOPIC_EFFECT, "SOLID", &c));
    CHECK_INT(c.value, LIGHT_EFFECT_SOLID);
    CHECK(!parse(CMD_TOPIC_EFFECT, "rainbow", &c));
    CHECK(!parse(CMD_TOPIC_EFFECT, "blinkk", &c));

    CHECK(parse(CMD_TOPIC_SYSTEM, "restart", &c));
    CHECK_INT(c.kind, CMD_RESTART);
    CHECK(parse(CMD_TOPIC_SYSTEM, "identify", &c));
    CHECK_INT(c.kind, CMD_IDENTIFY);
    CHECK(!parse(CMD_TOPIC_SYSTEM, "reboot", &c));
    CHECK(!parse(CMD_TOPIC_UNKNOWN, "ON", &c));

    char huge[64];
    memset(huge, 'a', sizeof huge);
    CHECK(!command_parse(CMD_TOPIC_EFFECT, huge, sizeof huge, &c));
}

static light_state_t apply(light_state_t s, command_kind_t k, int v)
{
    const command_t c = { k, v };
    return light_apply(s, &c);
}

static void test_light_apply(void)
{
    light_state_t s = light_default();
    CHECK(!s.on);
    CHECK_INT(s.brightness, LIGHT_BRIGHTNESS_DEFAULT);
    CHECK_INT(s.effect, LIGHT_EFFECT_SOLID);

    light_state_t on = apply(s, CMD_LIGHT_ON, 0);
    CHECK(on.on);
    CHECK(!s.on);                                    /* original untouched */
    CHECK(!apply(on, CMD_LIGHT_OFF, 0).on);
    CHECK(!apply(on, CMD_LIGHT_TOGGLE, 0).on);
    CHECK(apply(s, CMD_LIGHT_TOGGLE, 0).on);

    light_state_t b = apply(s, CMD_BRIGHTNESS, 40);  /* brightness also turns it on */
    CHECK(b.on);
    CHECK_INT(b.brightness, 40);
    light_state_t z = apply(b, CMD_BRIGHTNESS, 0);   /* 0 = off, brightness remembered */
    CHECK(!z.on);
    CHECK_INT(z.brightness, 40);
    CHECK_INT(apply(z, CMD_LIGHT_ON, 0).brightness, 40);
    CHECK_INT(apply(s, CMD_BRIGHTNESS, 999).brightness, 255);

    light_state_t e = apply(s, CMD_EFFECT, LIGHT_EFFECT_BLINK);
    CHECK(e.on);
    CHECK_INT(e.effect, LIGHT_EFFECT_BLINK);
    CHECK(light_equal(apply(s, CMD_EFFECT, 99), s));     /* bad effect ignored */
    CHECK(light_equal(apply(on, CMD_RESTART, 0), on));   /* not a light command */
    CHECK(light_equal(apply(on, CMD_IDENTIFY, 0), on));
    CHECK(!light_equal(on, s));
}

static void test_light_output(void)
{
    light_state_t s = light_default();
    CHECK_INT(light_led_mode(s), LED_MODE_OFF);
    s.on = true;
    CHECK_INT(light_led_mode(s), LED_MODE_ON);
    s.effect = LIGHT_EFFECT_BLINK;
    CHECK_INT(light_led_mode(s), LED_MODE_BLINK);
    s.effect = LIGHT_EFFECT_BREATHE;
    CHECK_INT(light_led_mode(s), LED_MODE_BREATHE);

    s.brightness = 255;
    CHECK_INT(light_led_percent(s), 100);
    s.brightness = 128;
    CHECK_INT(light_led_percent(s), 50);
    s.brightness = 1;
    CHECK_INT(light_led_percent(s), 1);              /* never rounds a lit LED to 0 */

    CHECK_STR(light_effect_name(LIGHT_EFFECT_SOLID), "solid");
    CHECK_STR(light_effect_name(LIGHT_EFFECT_BLINK), "blink");
    CHECK_STR(light_effect_name(LIGHT_EFFECT_BREATHE), "breathe");
    CHECK_STR(light_effect_name(LIGHT_EFFECT_COUNT), "solid");

    CHECK_STR(payload_light_onoff(s), "ON");
    s.on = false;
    CHECK_STR(payload_light_onoff(s), "OFF");
    char b[8];
    s.brightness = 77;
    CHECK_INT(payload_light_brightness(b, sizeof b, s), 2);
    CHECK_STR(b, "77");
    CHECK_INT(payload_light_brightness(b, 2, s), -1);
}

int main(void)
{
    test_led_commands();
    test_brightness_commands();
    test_effect_and_system();
    test_light_apply();
    test_light_output();
    return TEST_REPORT("test_command");
}
