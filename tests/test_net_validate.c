/* test_net_validate.c - broker URI, hostname, MQTT login and CA certificate checks. */
#include <stdlib.h>

#include "form.h"
#include "net_validate.h"
#include "test_util.h"

static void test_hostname(void)
{
    CHECK(validate_hostname("broker"));
    CHECK(validate_hostname("espnode-broker"));
    CHECK(validate_hostname("my.broker.lan"));
    CHECK(validate_hostname("192.168.1.50"));
    CHECK(validate_hostname("a"));
    CHECK(validate_hostname("Dell-Ubuntu"));
    CHECK(!validate_hostname(""));
    CHECK(!validate_hostname(NULL));
    CHECK(!validate_hostname("-a"));
    CHECK(!validate_hostname("a-"));
    CHECK(!validate_hostname(".a"));
    CHECK(!validate_hostname("a."));
    CHECK(!validate_hostname("a b"));
    CHECK(!validate_hostname("a_b"));
    CHECK(!validate_hostname("a/b"));
    char max[65];
    memset(max, 'h', 63);
    max[63] = '\0';
    CHECK(validate_hostname(max));
    max[63] = 'h';
    max[64] = '\0';
    CHECK(!validate_hostname(max));
}

static void test_broker_uri(void)
{
    CHECK(validate_broker_uri("mqtts://192.168.1.50:8883"));
    CHECK(validate_broker_uri("mqtts://broker"));
    CHECK(validate_broker_uri("mqtts://broker:1"));
    CHECK(validate_broker_uri("mqtts://broker:65535"));
    CHECK(!validate_broker_uri("mqtts://broker:65536"));
    CHECK(!validate_broker_uri("mqtts://broker:0"));
    CHECK(!validate_broker_uri("mqtts://broker:"));
    CHECK(!validate_broker_uri("mqtts://broker:88a"));
    CHECK(!validate_broker_uri("mqtts://broker:123456"));
    CHECK(!validate_broker_uri("mqtt://broker"));          /* no plain-text MQTT */
    CHECK(!validate_broker_uri("MQTTS://broker"));
    CHECK(!validate_broker_uri("mqtts://"));
    CHECK(!validate_broker_uri("mqtts://bro ker"));
    CHECK(!validate_broker_uri("mqtts://broker/path"));
    CHECK(!validate_broker_uri("mqtts://user@broker"));
    CHECK(!validate_broker_uri("mqtts://:8883"));
    CHECK(!validate_broker_uri(""));
    CHECK(!validate_broker_uri(NULL));

    char longuri[200] = "mqtts://";
    memset(longuri + 8, 'h', 60);
    strcpy(longuri + 68, ".");
    memset(longuri + 69, 'h', 60);
    longuri[129] = '\0';                                   /* 129 > 127 */
    CHECK(!validate_broker_uri(longuri));
}

static void test_mqtt_login(void)
{
    CHECK(validate_mqtt_user("esp32"));
    CHECK(validate_mqtt_user("a"));
    CHECK(!validate_mqtt_user(""));
    CHECK(!validate_mqtt_user("a b"));
    CHECK(!validate_mqtt_user("tab\t"));
    CHECK(!validate_mqtt_user("caf\xc3\xa9"));
    CHECK(!validate_mqtt_user(NULL));
    char s[66];
    memset(s, 'u', 64);
    s[64] = '\0';
    CHECK(validate_mqtt_user(s));
    CHECK(validate_mqtt_password(s));
    s[64] = 'u';
    s[65] = '\0';
    CHECK(!validate_mqtt_user(s));
    CHECK(!validate_mqtt_password(s));

    CHECK(validate_mqtt_password("secret pass 123!"));
    CHECK(!validate_mqtt_password(""));
    CHECK(!validate_mqtt_password("del\x7f"));
    CHECK(!validate_mqtt_password("line\nbreak"));
    CHECK(!validate_mqtt_password(NULL));
}

#define BEGIN "-----BEGIN CERTIFICATE-----"
#define END   "-----END CERTIFICATE-----"

static void test_ca_pem(void)
{
    CHECK(validate_ca_pem(BEGIN "\nMIIBszCCAVmgAwIBAgIUQ+abc/def=\n" END "\n"));
    CHECK(validate_ca_pem(BEGIN "\r\nMIIB\r\n" END "\r\n"));     /* Windows line ends */
    CHECK(validate_ca_pem("\n  " BEGIN "\nMIIB\n" END));          /* leading blank */
    CHECK(!validate_ca_pem(BEGIN "\nMIIB\n"));                    /* no END */
    CHECK(!validate_ca_pem(END "\nMIIB\n" BEGIN "\n"));           /* wrong order */
    CHECK(!validate_ca_pem("-----BEGIN PRIVATE KEY-----\nMIIB\n-----END PRIVATE KEY-----\n"));
    CHECK(!validate_ca_pem(BEGIN "\nMI\x01IB\n" END "\n"));       /* control byte */
    CHECK(!validate_ca_pem(""));
    CHECK(!validate_ca_pem(NULL));

    /* exactly at the size limit is fine, one byte more is not */
    size_t fixed = strlen(BEGIN "\n") + strlen("\n" END);
    char *pem = malloc(CA_PEM_MAX_LEN + 2);
    CHECK(pem != NULL);
    if (pem != NULL) {
        size_t fill = CA_PEM_MAX_LEN - fixed;
        strcpy(pem, BEGIN "\n");
        memset(pem + strlen(pem), 'A', fill);
        strcpy(pem + strlen(BEGIN "\n") + fill, "\n" END);
        CHECK(strlen(pem) == CA_PEM_MAX_LEN);
        CHECK(validate_ca_pem(pem));
        memmove(pem + 1, pem, CA_PEM_MAX_LEN + 1);
        pem[0] = '\n';
        CHECK(!validate_ca_pem(pem));
        free(pem);
    }
}

/* The setup page sends the CA through URLSearchParams: newline -> %0A,
 * '+' -> %2B, '/' -> %2F, '=' -> %3D, space -> '+'. The board must get the
 * exact PEM back and accept it. */
static void test_setup_form_roundtrip(void)
{
    const char *body =
        "ssid=Home&uri=mqtts%3A%2F%2F192.168.1.50%3A8883&user=esp32"
        "&ca=-----BEGIN+CERTIFICATE-----%0AMIIB%2Bab%2Fcd%3D%3D%0D%0A-----END+CERTIFICATE-----"
        "&name=desk-lamp";
    char ca[CA_PEM_MAX_LEN + 1], uri[BROKER_URI_MAX_LEN + 1];
    CHECK(form_get_field(body, strlen(body), "ca", ca, sizeof ca) > 0);
    CHECK_STR(ca, BEGIN "\nMIIB+ab/cd==\r\n" END);
    CHECK(validate_ca_pem(ca));
    CHECK(form_get_field(body, strlen(body), "uri", uri, sizeof uri) > 0);
    CHECK_STR(uri, "mqtts://192.168.1.50:8883");
    CHECK(validate_broker_uri(uri));

    /* a PEM bigger than the buffer is refused, not truncated into something valid */
    char small[16];
    CHECK_INT(form_get_field(body, strlen(body), "ca", small, sizeof small), FORM_ERR_TOO_LONG);
}

int main(void)
{
    test_hostname();
    test_broker_uri();
    test_mqtt_login();
    test_ca_pem();
    test_setup_form_roundtrip();
    return TEST_REPORT("test_net_validate");
}
