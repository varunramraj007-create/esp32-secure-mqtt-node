/* test_discovery.c - Home Assistant discovery messages and telemetry JSON. */
#include "discovery.h"
#include "payloads.h"
#include "test_util.h"

#define ID "espnode-a1b2c3"
static const disc_device_t DEV = { ID, "esp32-node", "1.0.0" };

/* Very small JSON sanity check: braces/brackets balance outside strings,
 * strings are closed, and nothing follows the final '}'. */
static int json_balanced(const char *s)
{
    int depth = 0, in_str = 0;
    for (const char *p = s; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') {
            if (--depth < 0) return 0;
            if (depth == 0 && p[1] != '\0') return 0;
        }
    }
    return depth == 0 && !in_str;
}

static int has(const char *hay, const char *needle)
{
    return strstr(hay, needle) != NULL;
}

static void test_topics(void)
{
    char t[128];
    CHECK(discovery_topic(t, sizeof t, &DEV, DISC_LIGHT) > 0);
    CHECK_STR(t, "homeassistant/light/" ID "/led/config");
    discovery_topic(t, sizeof t, &DEV, DISC_RSSI);
    CHECK_STR(t, "homeassistant/sensor/" ID "/rssi/config");
    discovery_topic(t, sizeof t, &DEV, DISC_UPTIME);
    CHECK_STR(t, "homeassistant/sensor/" ID "/uptime/config");
    discovery_topic(t, sizeof t, &DEV, DISC_HEAP);
    CHECK_STR(t, "homeassistant/sensor/" ID "/heap/config");
    discovery_topic(t, sizeof t, &DEV, DISC_BUTTON_EVENT);
    CHECK_STR(t, "homeassistant/event/" ID "/button/config");
    discovery_topic(t, sizeof t, &DEV, DISC_RESTART);
    CHECK_STR(t, "homeassistant/button/" ID "/restart/config");
    discovery_topic(t, sizeof t, &DEV, DISC_IDENTIFY);
    CHECK_STR(t, "homeassistant/button/" ID "/identify/config");
    CHECK_INT(discovery_topic(t, sizeof t, &DEV, DISC_COUNT), -1);
    CHECK_INT(discovery_topic(t, 10, &DEV, DISC_LIGHT), -1);
    const disc_device_t bad = { "espnode-#", "x", "1" };
    CHECK_INT(discovery_topic(t, sizeof t, &bad, DISC_LIGHT), -1);
}

static void test_every_payload_is_sane(void)
{
    char p[DISCOVERY_PAYLOAD_MAX];
    for (int e = 0; e < DISC_COUNT; e++) {
        int n = discovery_payload(p, sizeof p, &DEV, (disc_entity_t)e);
        CHECK(n > 0 && n < (int)sizeof p);
        CHECK(json_balanced(p));
        CHECK(has(p, "\"unique_id\":\"" ID "_"));
        CHECK(has(p, "\"availability_topic\":\"espnode/" ID "/status\""));
        CHECK(has(p, "\"identifiers\":[\"" ID "\"]"));
        CHECK(has(p, "\"sw_version\":\"1.0.0\""));
        CHECK(has(p, "\"name\":\"esp32-node\""));
    }
}

static void test_light_payload(void)
{
    char p[DISCOVERY_PAYLOAD_MAX];
    discovery_payload(p, sizeof p, &DEV, DISC_LIGHT);
    CHECK(has(p, "\"command_topic\":\"espnode/" ID "/led/set\""));
    CHECK(has(p, "\"state_topic\":\"espnode/" ID "/led/state\""));
    CHECK(has(p, "\"brightness_command_topic\":\"espnode/" ID "/led/brightness/set\""));
    CHECK(has(p, "\"brightness_state_topic\":\"espnode/" ID "/led/brightness\""));
    CHECK(has(p, "\"brightness_scale\":255"));
    CHECK(has(p, "\"effect_list\":[\"solid\",\"blink\",\"breathe\"]"));
    CHECK(has(p, "\"unique_id\":\"" ID "_led\""));
}

static void test_other_payloads(void)
{
    char p[DISCOVERY_PAYLOAD_MAX];
    discovery_payload(p, sizeof p, &DEV, DISC_RSSI);
    CHECK(has(p, "\"state_topic\":\"espnode/" ID "/telemetry\""));
    CHECK(has(p, "{{ value_json.rssi }}"));
    CHECK(has(p, "\"unit_of_measurement\":\"dBm\""));
    CHECK(has(p, "\"entity_category\":\"diagnostic\""));

    discovery_payload(p, sizeof p, &DEV, DISC_BUTTON_EVENT);
    CHECK(has(p, "\"state_topic\":\"espnode/" ID "/button\""));
    CHECK(has(p, "\"event_types\":[\"press\",\"long_press\"]"));

    discovery_payload(p, sizeof p, &DEV, DISC_RESTART);
    CHECK(has(p, "\"command_topic\":\"espnode/" ID "/system/set\""));
    CHECK(has(p, "\"payload_press\":\"restart\""));
    discovery_payload(p, sizeof p, &DEV, DISC_IDENTIFY);
    CHECK(has(p, "\"payload_press\":\"identify\""));
}

static void test_escaping_and_limits(void)
{
    char p[DISCOVERY_PAYLOAD_MAX];
    const disc_device_t quoted = { ID, "my \"node\"", "1.0\\beta" };
    CHECK(discovery_payload(p, sizeof p, &quoted, DISC_LIGHT) > 0);
    CHECK(has(p, "\"name\":\"my \\\"node\\\"\""));
    CHECK(has(p, "\"sw_version\":\"1.0\\\\beta\""));
    CHECK(json_balanced(p));

    CHECK_INT(discovery_payload(p, 100, &DEV, DISC_LIGHT), -1);
    CHECK_INT(discovery_payload(p, sizeof p, &DEV, DISC_COUNT), -1);
    CHECK_INT(discovery_payload(p, sizeof p, NULL, DISC_LIGHT), -1);
}

static void test_telemetry(void)
{
    char out[TELEMETRY_MAX];
    const telemetry_t t = { -55, 12, 123456, 100000, "192.168.1.20" };
    int n = payload_telemetry(out, sizeof out, &t);
    CHECK_STR(out, "{\"rssi\":-55,\"uptime\":12,\"heap\":123456,\"heap_min\":100000,"
                   "\"ip\":\"192.168.1.20\"}");
    CHECK_INT(n, (int)strlen(out));
    CHECK_INT(payload_telemetry(out, 20, &t), -1);
    const telemetry_t evil = { 0, 0, 0, 0, "1\"}" };
    CHECK(payload_telemetry(out, sizeof out, &evil) > 0);
    CHECK(json_balanced(out));

    CHECK_STR(payload_button_event(false), "{\"event_type\":\"press\"}");
    CHECK_STR(payload_button_event(true), "{\"event_type\":\"long_press\"}");
}

int main(void)
{
    test_topics();
    test_every_payload_is_sane();
    test_light_payload();
    test_other_payloads();
    test_escaping_and_limits();
    test_telemetry();
    return TEST_REPORT("test_discovery");
}
