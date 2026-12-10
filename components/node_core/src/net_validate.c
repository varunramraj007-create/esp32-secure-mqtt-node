#include "net_validate.h"

#include <stddef.h>
#include <string.h>

#define URI_SCHEME     "mqtts://"
#define PORT_MAX_DIGITS 5
#define PORT_MAX    65535L
#define PEM_BEGIN "-----BEGIN CERTIFICATE-----"
#define PEM_END   "-----END CERTIFICATE-----"

static bool is_alnum(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/* Length of s, but stop counting after limit + 1 (no need to scan huge input). */
static size_t bounded_len(const char *s, size_t limit)
{
    size_t n = 0;
    while (n <= limit && s[n] != '\0') n++;
    return n;
}

static bool hostname_n(const char *name, size_t len)
{
    if (len == 0 || len > HOSTNAME_MAX_LEN) return false;
    char first = name[0], last = name[len - 1];
    if (first == '-' || first == '.' || last == '-' || last == '.') return false;
    for (size_t i = 0; i < len; i++) {
        if (!is_alnum(name[i]) && name[i] != '-' && name[i] != '.') return false;
    }
    return true;
}

bool validate_hostname(const char *name)
{
    if (name == NULL) return false;
    return hostname_n(name, bounded_len(name, HOSTNAME_MAX_LEN));
}

static bool port_ok(const char *p)
{
    size_t len = strlen(p);
    if (len == 0 || len > PORT_MAX_DIGITS) return false;
    long value = 0;
    for (size_t i = 0; i < len; i++) {
        if (p[i] < '0' || p[i] > '9') return false;
        value = value * 10 + (p[i] - '0');
    }
    return value >= 1 && value <= PORT_MAX;
}

bool validate_broker_uri(const char *uri)
{
    if (uri == NULL) return false;
    if (bounded_len(uri, BROKER_URI_MAX_LEN) > BROKER_URI_MAX_LEN) return false;
    size_t scheme = strlen(URI_SCHEME);
    if (strncmp(uri, URI_SCHEME, scheme) != 0) return false;

    const char *host = uri + scheme;
    const char *colon = strchr(host, ':');
    size_t host_len = colon ? (size_t)(colon - host) : strlen(host);
    if (!hostname_n(host, host_len)) return false;
    return colon == NULL || port_ok(colon + 1);
}

static bool printable_run(const char *s, size_t max, bool allow_space)
{
    size_t len = bounded_len(s, max);
    if (len == 0 || len > max) return false;
    char lowest = allow_space ? 0x20 : 0x21;
    for (size_t i = 0; i < len; i++) {
        if (s[i] < lowest || s[i] > 0x7E) return false;
    }
    return true;
}

bool validate_mqtt_user(const char *user)
{
    return user != NULL && printable_run(user, MQTT_USER_MAX_LEN, false);
}

bool validate_mqtt_password(const char *pass)
{
    return pass != NULL && printable_run(pass, MQTT_PASS_MAX_LEN, true);
}

bool validate_ca_pem(const char *pem)
{
    if (pem == NULL) return false;
    size_t len = bounded_len(pem, CA_PEM_MAX_LEN);
    if (len == 0 || len > CA_PEM_MAX_LEN) return false;
    for (size_t i = 0; i < len; i++) {
        char c = pem[i];
        if (c == '\n' || c == '\r') continue;
        if (c < 0x20 || c > 0x7E) return false;
    }
    const char *begin = strstr(pem, PEM_BEGIN);
    return begin != NULL && strstr(begin + strlen(PEM_BEGIN), PEM_END) != NULL;
}
