/* test_topics.c - device id, topic building and command-topic matching. */
#include "test_util.h"
#include "topics.h"

#define ID "espnode-a1b2c3"

static void test_device_id(void)
{
    const uint8_t mac[6] = { 0x24, 0x0A, 0xC4, 0xA1, 0xB2, 0xC3 };
    char id[DEVICE_ID_LEN + 1];
    device_id_from_mac(mac, id);
    CHECK_STR(id, ID);
    CHECK_INT(strlen(id), DEVICE_ID_LEN);
}

static void test_build(void)
{
    char t[TOPIC_MAX_LEN];
    CHECK_INT(topic_build(t, sizeof t, ID, TOPIC_STATUS), (int)strlen("espnode/" ID "/status"));
    CHECK_STR(t, "espnode/" ID "/status");
    topic_build(t, sizeof t, ID, TOPIC_LED_STATE);
    CHECK_STR(t, "espnode/" ID "/led/state");
    topic_build(t, sizeof t, ID, TOPIC_BRIGHTNESS_STATE);
    CHECK_STR(t, "espnode/" ID "/led/brightness");
    topic_build(t, sizeof t, ID, TOPIC_EFFECT_STATE);
    CHECK_STR(t, "espnode/" ID "/led/effect");
    topic_build(t, sizeof t, ID, TOPIC_BUTTON);
    CHECK_STR(t, "espnode/" ID "/button");
    topic_build(t, sizeof t, ID, TOPIC_TELEMETRY);
    CHECK_STR(t, "espnode/" ID "/telemetry");
    topic_build(t, sizeof t, ID, TOPIC_LED_SET);
    CHECK_STR(t, "espnode/" ID "/led/set");
    topic_build(t, sizeof t, ID, TOPIC_BRIGHTNESS_SET);
    CHECK_STR(t, "espnode/" ID "/led/brightness/set");
    topic_build(t, sizeof t, ID, TOPIC_EFFECT_SET);
    CHECK_STR(t, "espnode/" ID "/led/effect/set");
    topic_build(t, sizeof t, ID, TOPIC_SYSTEM_SET);
    CHECK_STR(t, "espnode/" ID "/system/set");

    /* refuses: too small, bad ids (wildcards must never get into a topic), bad topic */
    char small[20];
    CHECK_INT(topic_build(small, sizeof small, ID, TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, "espnode-a1b2c", TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, "espnode-a1b2c3d", TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, "espnode-A1B2C3", TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, "espnode-a1b2+#", TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, "espnodX-a1b2c3", TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, NULL, TOPIC_STATUS), -1);
    CHECK_INT(topic_build(t, sizeof t, ID, TOPIC_COUNT), -1);
}

static cmd_topic_t match(const char *topic)
{
    return topic_match_command(topic, strlen(topic), ID);
}

static void test_match(void)
{
    CHECK_INT(match("espnode/" ID "/led/set"), CMD_TOPIC_LED);
    CHECK_INT(match("espnode/" ID "/led/brightness/set"), CMD_TOPIC_BRIGHTNESS);
    CHECK_INT(match("espnode/" ID "/led/effect/set"), CMD_TOPIC_EFFECT);
    CHECK_INT(match("espnode/" ID "/system/set"), CMD_TOPIC_SYSTEM);

    CHECK_INT(match("espnode/" ID "/led/state"), CMD_TOPIC_UNKNOWN);       /* not a command */
    CHECK_INT(match("espnode/espnode-000000/led/set"), CMD_TOPIC_UNKNOWN); /* other device */
    CHECK_INT(match("espnode/" ID "/led/set/x"), CMD_TOPIC_UNKNOWN);
    CHECK_INT(match("espnode/" ID "/led/se"), CMD_TOPIC_UNKNOWN);
    CHECK_INT(match(""), CMD_TOPIC_UNKNOWN);
    CHECK_INT(topic_match_command(NULL, 5, ID), CMD_TOPIC_UNKNOWN);

    /* esp-mqtt topics are not NUL-terminated: only `len` bytes count */
    const char *buf = "espnode/" ID "/led/setGARBAGE";
    CHECK_INT(topic_match_command(buf, strlen("espnode/" ID "/led/set"), ID), CMD_TOPIC_LED);
}

int main(void)
{
    test_device_id();
    test_build();
    test_match();
    return TEST_REPORT("test_topics");
}
