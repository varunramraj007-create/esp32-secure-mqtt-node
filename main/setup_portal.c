#include "setup_portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "form.h"
#include "json_util.h"
#include "settings.h"
#include "system_util.h"
#include "topics.h"
#include "wifi_link.h"

static const char *TAG = "setup";

extern const char setup_html_start[] asm("_binary_setup_html_start");
extern const char setup_html_end[]   asm("_binary_setup_html_end");

#define BAD_REQUEST "400 Bad Request"
#define FORBIDDEN   "403 Forbidden"
#define SERVER_ERR  "500 Internal Server Error"
#define MAX_RECV_TIMEOUTS 3

static char s_device_id[DEVICE_ID_LEN + 1];

static esp_err_t reply_json(httpd_req_t *req, const char *status, const char *json)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t reply_error(httpd_req_t *req, const char *status, const char *message)
{
    char json[200];
    snprintf(json, sizeof json, "{\"ok\":false,\"error\":\"%s\"}", message); /* our own text */
    return reply_json(req, status, json);
}

static esp_err_t page_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, setup_html_start, setup_html_end - setup_html_start - 1);
}

static esp_err_t info_handler(httpd_req_t *req)
{
    char json[160];
    snprintf(json, sizeof json, "{\"ok\":true,\"id\":\"%s\",\"name\":\"%s\",\"version\":\"%s\"}",
             s_device_id, settings_get()->name,                /* both validated: no escaping */
             esp_app_get_description()->version);
    return reply_json(req, "200 OK", json);
}

static esp_err_t scan_handler(httpd_req_t *req)
{
    const size_t cap = 4096;
    wifi_net_t *nets = calloc(NODE_WIFI_SCAN_MAX, sizeof *nets);
    char *json = malloc(cap);
    if (nets == NULL || json == NULL) {
        free(nets);
        free(json);
        return reply_error(req, SERVER_ERR, "out of memory");
    }
    int n = wifi_link_scan(nets, NODE_WIFI_SCAN_MAX);
    size_t used = (size_t)snprintf(json, cap, "{\"ok\":true,\"networks\":[");
    for (int i = 0; i < n && used < cap - 128; i++) {
        char ssid[200];
        if (json_escape(nets[i].ssid, ssid, sizeof ssid) < 0) continue;
        used += (size_t)snprintf(json + used, cap - used, "%s{\"ssid\":\"%s\",\"rssi\":%d,\"secure\":%s}",
                                 i ? "," : "", ssid, nets[i].rssi, nets[i].secure ? "true" : "false");
    }
    snprintf(json + used, cap - used, "]}");
    esp_err_t err = reply_json(req, "200 OK", json);
    free(nets);
    free(json);
    return err;
}

/* Read the whole body into a new heap buffer (caller frees). NULL on error. */
static char *read_body(httpd_req_t *req)
{
    if (req->content_len == 0 || req->content_len >= NODE_SETUP_BODY_MAX) return NULL;
    char *body = malloc(req->content_len + 1);
    if (body == NULL) return NULL;
    size_t got = 0;
    int timeouts = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= MAX_RECV_TIMEOUTS) continue;
        if (n <= 0) {
            free(body);
            return NULL;
        }
        got += (size_t)n;
    }
    body[got] = '\0';
    return body;
}

/* Overwrite secrets before giving the memory back (volatile: not optimised away). */
static void wipe_free(void *p, size_t len)
{
    if (p == NULL) return;
    volatile unsigned char *v = p;
    while (len--) *v++ = 0;
    free(p);
}

/* Copy one form field; missing or broken -> "" (validation then rejects it). */
static void field(const char *body, const char *key, char *out, size_t size)
{
    if (form_get_field(body, strlen(body), key, out, size) < 0) out[0] = '\0';
}

/* Which field is wrong, in words for the page; NULL when everything is valid. */
static const char *first_problem(const node_settings_t *s)
{
    if (!validate_ssid(s->ssid)) return "Wi-Fi name must be 1-32 characters";
    if (!validate_wifi_password(s->wifi_pass)) return "Wi-Fi password must be empty or 8-63 characters";
    if (!validate_broker_uri(s->broker_uri)) return "broker must look like mqtts://192.168.1.50:8883";
    if (!validate_mqtt_user(s->mqtt_user)) return "MQTT user: 1-64 characters, no spaces";
    if (!validate_mqtt_password(s->mqtt_pass)) return "MQTT password: 1-64 printable characters";
    if (!validate_device_name(s->name)) return "name: 1-24 of a-z, 0-9 and '-'";
    if (!validate_ca_pem(s->ca_pem)) return "paste the whole CA certificate (BEGIN ... END CERTIFICATE)";
    return NULL;
}

static esp_err_t setup_handler(httpd_req_t *req)
{
    if (httpd_req_get_hdr_value_len(req, "X-Panel") == 0) {
        return reply_error(req, FORBIDDEN, "missing X-Panel header");
    }
    char *body = read_body(req);
    node_settings_t *s = calloc(1, sizeof *s);
    if (body == NULL || s == NULL) {
        free(body);
        free(s);
        return reply_error(req, BAD_REQUEST, "body missing, too large or interrupted");
    }
    field(body, "ssid", s->ssid, sizeof s->ssid);
    field(body, "pass", s->wifi_pass, sizeof s->wifi_pass);
    field(body, "uri", s->broker_uri, sizeof s->broker_uri);
    field(body, "user", s->mqtt_user, sizeof s->mqtt_user);
    field(body, "mpass", s->mqtt_pass, sizeof s->mqtt_pass);
    field(body, "name", s->name, sizeof s->name);
    field(body, "ca", s->ca_pem, sizeof s->ca_pem);
    wipe_free(body, req->content_len);    /* also bytes after an embedded NUL */

    const char *problem = first_problem(s);
    esp_err_t err = problem ? ESP_ERR_INVALID_ARG : settings_save(s);
    wipe_free(s, sizeof *s);               /* it held the passwords */
    if (problem != NULL) return reply_error(req, BAD_REQUEST, problem);
    if (err != ESP_OK) return reply_error(req, SERVER_ERR, "could not save");

    ESP_LOGI(TAG, "settings saved; restarting into normal mode");
    restart_later(NODE_RESTART_DELAY_MS);
    return reply_json(req, "200 OK", "{\"ok\":true,\"restarting\":true}");
}

static const httpd_uri_t ROUTES[] = {
    { .uri = "/",           .method = HTTP_GET,  .handler = page_handler  },
    { .uri = "/api/info",   .method = HTTP_GET,  .handler = info_handler  },
    { .uri = "/api/scan",   .method = HTTP_GET,  .handler = scan_handler  },
    { .uri = "/api/setup",  .method = HTTP_POST, .handler = setup_handler },
};

esp_err_t setup_portal_start(const char *device_id)
{
    snprintf(s_device_id, sizeof s_device_id, "%s", device_id);
    httpd_handle_t server = NULL;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = sizeof ROUTES / sizeof ROUTES[0] + 2;
    cfg.stack_size = 8192;                 /* scan + JSON building need room */
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 10;            /* seconds */

    esp_err_t err = httpd_start(&server, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not start the web server: %s", esp_err_to_name(err));
        return err;
    }
    for (size_t i = 0; i < sizeof ROUTES / sizeof ROUTES[0]; i++) {
        httpd_register_uri_handler(server, &ROUTES[i]);
    }
    return ESP_OK;
}
