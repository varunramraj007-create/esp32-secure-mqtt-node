/* net_validate.h - check the broker settings typed into the setup page (and read
 * back from flash) before the firmware uses them. Never trust input. */
#ifndef NET_VALIDATE_H
#define NET_VALIDATE_H

#include <stdbool.h>

#define BROKER_URI_MAX_LEN  127
#define HOSTNAME_MAX_LEN     63
#define MQTT_USER_MAX_LEN    64
#define MQTT_PASS_MAX_LEN    64
#define CA_PEM_MAX_LEN     4096   /* one CA certificate; ours is ~0.7 KB */

/* 1..63 of A-Z a-z 0-9 '.' '-', not starting or ending with '.' or '-'.
 * Also accepts IPv4 addresses ("192.168.1.50"). */
bool validate_hostname(const char *name);

/* "mqtts://<hostname>" or "mqtts://<hostname>:<port>", port 1..65535.
 * Only mqtts (MQTT over TLS) is accepted: this project never sends the
 * broker password unencrypted. No path, user or query parts. */
bool validate_broker_uri(const char *uri);

/* 1..64 printable ASCII characters, no spaces. */
bool validate_mqtt_user(const char *user);

/* 1..64 printable ASCII characters (spaces allowed). */
bool validate_mqtt_password(const char *pass);

/* A PEM certificate: at most CA_PEM_MAX_LEN bytes, only printable ASCII and
 * line breaks, and "-----BEGIN CERTIFICATE-----" before "-----END CERTIFICATE-----". */
bool validate_ca_pem(const char *pem);

#endif
