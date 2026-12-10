/* test_fsm.c - connection state machine and reconnect back-off. */
#include "backoff.h"
#include "node_fsm.h"
#include "test_util.h"

static node_fsm_t online_node(void)
{
    node_fsm_t f;
    node_fsm_init(&f);
    node_fsm_handle(&f, EV_START_CONFIGURED);
    node_fsm_handle(&f, EV_WIFI_UP);
    node_fsm_handle(&f, EV_TIME_SYNCED);
    node_fsm_handle(&f, EV_MQTT_UP);
    return f;
}

static void test_happy_path(void)
{
    node_fsm_t f;
    node_fsm_init(&f);
    CHECK_INT(f.state, NODE_BOOT);
    CHECK_INT(node_fsm_handle(&f, EV_START_CONFIGURED), NODE_WIFI_WAIT);
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_UP), NODE_TIME_WAIT);
    CHECK_INT(node_fsm_handle(&f, EV_TIME_SYNCED), NODE_MQTT_WAIT);
    CHECK(f.time_synced);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_UP), NODE_ONLINE);
    CHECK_INT(f.mqtt_failures, 0);
}

static void test_setup_is_final(void)
{
    node_fsm_t f;
    node_fsm_init(&f);
    CHECK_INT(node_fsm_handle(&f, EV_START_UNCONFIGURED), NODE_SETUP);
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_UP), NODE_SETUP);
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_DOWN), NODE_SETUP);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_UP), NODE_SETUP);
    CHECK_INT(node_fsm_handle(&f, EV_START_CONFIGURED), NODE_SETUP);
}

static void test_broker_failures(void)
{
    node_fsm_t f;
    node_fsm_init(&f);
    node_fsm_handle(&f, EV_START_CONFIGURED);
    node_fsm_handle(&f, EV_WIFI_UP);
    node_fsm_handle(&f, EV_TIME_SYNCED);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_DOWN), NODE_BACKOFF);
    CHECK_INT(f.mqtt_failures, 1);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_DOWN), NODE_BACKOFF);   /* duplicate: ignored */
    CHECK_INT(f.mqtt_failures, 1);
    CHECK_INT(node_fsm_handle(&f, EV_BACKOFF_DONE), NODE_MQTT_WAIT);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_DOWN), NODE_BACKOFF);
    CHECK_INT(f.mqtt_failures, 2);
    node_fsm_handle(&f, EV_BACKOFF_DONE);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_UP), NODE_ONLINE);
    CHECK_INT(f.mqtt_failures, 0);

    /* losing a working connection starts the count again at 1 */
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_DOWN), NODE_BACKOFF);
    CHECK_INT(f.mqtt_failures, 1);
}

static void test_wifi_loss(void)
{
    node_fsm_t f = online_node();
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_DOWN), NODE_WIFI_WAIT);
    /* clock already set: skip TIME_WAIT on the way back */
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_UP), NODE_MQTT_WAIT);

    f = online_node();
    node_fsm_handle(&f, EV_MQTT_DOWN);
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_DOWN), NODE_WIFI_WAIT);   /* from BACKOFF too */
    CHECK_INT(node_fsm_handle(&f, EV_BACKOFF_DONE), NODE_WIFI_WAIT); /* stale timer ignored */

    node_fsm_t g;
    node_fsm_init(&g);
    node_fsm_handle(&g, EV_START_CONFIGURED);
    node_fsm_handle(&g, EV_WIFI_UP);
    CHECK_INT(node_fsm_handle(&g, EV_WIFI_DOWN), NODE_WIFI_WAIT);   /* from TIME_WAIT */
    CHECK_INT(node_fsm_handle(&g, EV_WIFI_UP), NODE_TIME_WAIT);     /* still needs the clock */
}

static void test_ignored_events(void)
{
    node_fsm_t f;
    node_fsm_init(&f);
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_UP), NODE_BOOT);           /* before start */
    node_fsm_handle(&f, EV_START_CONFIGURED);
    CHECK_INT(node_fsm_handle(&f, EV_MQTT_UP), NODE_WIFI_WAIT);
    CHECK_INT(node_fsm_handle(&f, EV_TIME_SYNCED), NODE_WIFI_WAIT);
    CHECK(f.time_synced);                         /* ...but the clock is remembered */
    CHECK_INT(node_fsm_handle(&f, EV_WIFI_UP), NODE_MQTT_WAIT);
    CHECK_INT(node_fsm_handle(&f, EV_START_UNCONFIGURED), NODE_MQTT_WAIT);

    node_fsm_t g = online_node();
    CHECK_INT(node_fsm_handle(&g, EV_MQTT_UP), NODE_ONLINE);
    CHECK_INT(node_fsm_handle(&g, EV_WIFI_UP), NODE_ONLINE);
}

static void test_names(void)
{
    CHECK_STR(node_state_name(NODE_ONLINE), "online");
    CHECK_STR(node_state_name(NODE_BACKOFF), "backoff");
    CHECK_STR(node_state_name((node_state_t)99), "?");
    CHECK_STR(node_event_name(EV_MQTT_DOWN), "mqtt-down");
    CHECK_STR(node_event_name((node_event_t)99), "?");
}

static void test_backoff(void)
{
    CHECK_INT(backoff_delay_ms(0, 0), 500);
    CHECK_INT(backoff_delay_ms(0, 500), 1000);
    CHECK_INT(backoff_delay_ms(0, 501), 500);         /* 501 % 501 = 0 */
    CHECK_INT(backoff_delay_ms(1, 0), 1000);
    CHECK_INT(backoff_delay_ms(1, 1000), 2000);
    CHECK_INT(backoff_delay_ms(5, 0), 16000);
    CHECK_INT(backoff_delay_ms(6, 0), 30000);         /* 64 s capped to 60 s */
    CHECK_INT(backoff_delay_ms(6, 30000), 60000);
    CHECK_INT(backoff_delay_ms(40, 0), 30000);        /* no shift overflow */
    CHECK_INT(backoff_delay_ms(1000, 0xFFFFFFFFu) <= BACKOFF_CAP_MS, 1);

    /* every delay is inside [exp/2, exp] */
    int ok = 1;
    for (unsigned a = 0; a < 12; a++) {
        uint32_t exp = BACKOFF_BASE_MS << a;
        if (exp > BACKOFF_CAP_MS) exp = BACKOFF_CAP_MS;
        for (uint32_t r = 0; r < 100000; r += 997) {
            uint32_t d = backoff_delay_ms(a, r * 2654435761u);
            if (d < exp / 2 || d > exp) ok = 0;
        }
    }
    CHECK(ok);
}

int main(void)
{
    test_happy_path();
    test_setup_is_final();
    test_broker_failures();
    test_wifi_loss();
    test_ignored_events();
    test_names();
    test_backoff();
    return TEST_REPORT("test_fsm");
}
