#include "led_web.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"

#define AP_SSID "Light"
#define AP_PASSWORD "26114514"

extern const unsigned char web_index_start[] asm("_binary_web_index_html_start");
extern const unsigned char web_index_end[] asm("_binary_web_index_html_end");

static const char *const mode_names[] = {
    [LED_MODE_RIPPLE] = "ripple",
    [LED_MODE_REACTOR] = "reactor",
    [LED_MODE_EARTH] = "earth",
    [LED_MODE_SOLID] = "solid",
    [LED_MODE_BREATHE] = "breathe",
    [LED_MODE_ORBIT] = "orbit",
    [LED_MODE_RAINBOW] = "rainbow",
    [LED_MODE_TRAIL] = "trail",
    [LED_MODE_OCEAN] = "ocean",
    [LED_MODE_LAVA] = "lava",
};

static portMUX_TYPE state_lock = portMUX_INITIALIZER_UNLOCKED;
static led_web_state_t state = {
    .power = true,
    .mode = LED_MODE_IDLE,
    .brightness = (BASE_RED_LEVEL * 100U + WEB_MAX_LEVEL / 2U) / WEB_MAX_LEVEL,
    .color = {255, 0, 0},
};

led_web_state_t led_web_read_state(void)
{
    taskENTER_CRITICAL(&state_lock);
    led_web_state_t snapshot = state;
    taskEXIT_CRITICAL(&state_lock);
    return snapshot;
}

static uint32_t milliseconds(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void led_web_select_button(led_mode_t mode)
{
    const unsigned level = mode == LED_MODE_EARTH ? EARTH_MAX_LEVEL : REACTOR_MAX_LEVEL;
    taskENTER_CRITICAL(&state_lock);
    state.brightness = (level * 100U + WEB_MAX_LEVEL / 2U) / WEB_MAX_LEVEL;
    state.button_preset = true;
    state.power = true;
    state.mode = mode;
    state.started_ms = milliseconds();
    ++state.revision;
    taskEXIT_CRITICAL(&state_lock);
}

static void update_state(led_web_state_t updated)
{
    taskENTER_CRITICAL(&state_lock);
    const led_mode_t displayed_mode = state.mode == LED_MODE_IDLE ? LED_MODE_SOLID : state.mode;
    if (state.button_preset || updated.power != state.power || updated.mode != displayed_mode ||
        updated.brightness != state.brightness ||
        updated.color.red != state.color.red || updated.color.green != state.color.green ||
        updated.color.blue != state.color.blue) {
        updated.started_ms = state.started_ms;
        if (updated.mode != displayed_mode || (updated.power && !state.power)) {
            updated.started_ms = milliseconds();
        }
        updated.revision = state.revision + 1;
        state = updated;
    }
    taskEXIT_CRITICAL(&state_lock);
}

static bool read_number(const cJSON *field, unsigned minimum, unsigned maximum, uint8_t *out)
{
    if (!cJSON_IsNumber(field) ||
        !(field->valuedouble >= minimum && field->valuedouble <= maximum) ||
        field->valuedouble != field->valueint) {
        return false;
    }
    *out = (uint8_t)field->valueint;
    return true;
}

static bool read_state(const cJSON *json, led_web_state_t *out)
{
    const cJSON *power = cJSON_GetObjectItemCaseSensitive(json, "power");
    const cJSON *mode = cJSON_GetObjectItemCaseSensitive(json, "mode");
    const cJSON *brightness = cJSON_GetObjectItemCaseSensitive(json, "brightness");
    const cJSON *color = cJSON_GetObjectItemCaseSensitive(json, "color");
    if (!cJSON_IsObject(json) || !cJSON_IsBool(power) || !cJSON_IsString(mode) ||
        !cJSON_IsArray(color) || cJSON_GetArraySize(color) != 3 ||
        !read_number(brightness, 1, 100, &out->brightness) ||
        !read_number(cJSON_GetArrayItem(color, 0), 0, 255, &out->color.red) ||
        !read_number(cJSON_GetArrayItem(color, 1), 0, 255, &out->color.green) ||
        !read_number(cJSON_GetArrayItem(color, 2), 0, 255, &out->color.blue)) {
        return false;
    }

    for (led_mode_t i = LED_MODE_RIPPLE; i <= LED_MODE_LAVA; ++i) {
        if (strcmp(mode->valuestring, mode_names[i]) == 0) {
            out->mode = i;
            out->power = cJSON_IsTrue(power);
            return true;
        }
    }
    return false;
}

static esp_err_t send_state(httpd_req_t *request)
{
    const led_web_state_t s = led_web_read_state();
    const led_mode_t mode = s.mode == LED_MODE_IDLE ? LED_MODE_SOLID : s.mode;
    char json[128];
    const int size = snprintf(json, sizeof(json),
                              "{\"power\":%s,\"mode\":\"%s\",\"brightness\":%u,\"color\":[%u,%u,%u]}",
                              s.power ? "true" : "false", mode_names[mode], (unsigned)s.brightness,
                              (unsigned)s.color.red, (unsigned)s.color.green, (unsigned)s.color.blue);
    if (size < 0 || (size_t)size >= sizeof(json)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, NULL);
    }
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, json, size);
}

static esp_err_t post_state(httpd_req_t *request)
{
    char body[192];
    if (request->content_len == 0 || request->content_len >= sizeof(body)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid state body size");
        return ESP_FAIL;
    }

    size_t received = 0;
    while (received < request->content_len) {
        const int got = httpd_req_recv(request, body + received, request->content_len - received);
        if (got <= 0) {
            httpd_resp_send_err(request, got == HTTPD_SOCK_ERR_TIMEOUT ?
                                HTTPD_408_REQ_TIMEOUT : HTTPD_400_BAD_REQUEST, "Incomplete state body");
            return ESP_FAIL;
        }
        received += (size_t)got;
    }
    if (memchr(body, '\0', received)) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid JSON");
    }
    body[received] = '\0';

    cJSON *json = cJSON_ParseWithLengthOpts(body, received + 1, NULL, true);
    led_web_state_t updated = {0};
    const bool valid = json && read_state(json, &updated);
    cJSON_Delete(json);
    if (!valid) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid lamp state");
    }

    update_state(updated);
    return send_state(request);
}

static esp_err_t get_index(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-cache");
    return httpd_resp_send(request, (const char *)web_index_start,
                           (size_t)(web_index_end - web_index_start));
}

esp_err_t led_web_start(void)
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), "lamp-web", "netif initialization failed");
    const esp_err_t event_result = esp_event_loop_create_default();
    if (event_result != ESP_OK && event_result != ESP_ERR_INVALID_STATE) {
        return event_result;
    }
    if (esp_netif_create_default_wifi_ap() == NULL) {
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t wifi = WIFI_INIT_CONFIG_DEFAULT();
    wifi.nvs_enable = 0;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&wifi), "lamp-web", "Wi-Fi initialization failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), "lamp-web", "Wi-Fi storage failed");
    wifi_config_t ap = {
        .ap = {
            .ssid = AP_SSID,
            .password = AP_PASSWORD,
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 4,
        },
    };
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_AP), "lamp-web", "AP mode failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &ap), "lamp-web", "AP config failed");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), "lamp-web", "AP start failed");

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    httpd_handle_t server;
    esp_err_t result = httpd_start(&server, &config);
    if (result != ESP_OK) {
        return result;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_index},
        {.uri = "/index.html", .method = HTTP_GET, .handler = get_index},
        {.uri = "/api/state", .method = HTTP_GET, .handler = send_state},
        {.uri = "/api/state", .method = HTTP_POST, .handler = post_state},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        result = httpd_register_uri_handler(server, &routes[i]);
        if (result != ESP_OK) {
            httpd_stop(server);
            return result;
        }
    }
    ESP_LOGI("lamp-web", "%s ready at http://192.168.4.1", AP_SSID);
    return ESP_OK;
}
