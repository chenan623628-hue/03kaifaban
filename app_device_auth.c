#include "app_device_auth.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_settings.h"
#include "app_wifi.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "sdkconfig.h"

#ifndef CONFIG_SMART_PANEL_API_BASE_URL
#define CONFIG_SMART_PANEL_API_BASE_URL ""
#endif

static const char *TAG = "app_device_auth";

static bool s_initialized;

static esp_err_t http_client_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
    case HTTP_EVENT_ERROR:
        ESP_LOGD(TAG, "HTTP_EVENT_ERROR");
        break;
    case HTTP_EVENT_ON_CONNECTED:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_CONNECTED");
        break;
    case HTTP_EVENT_HEADER_SENT:
        ESP_LOGD(TAG, "HTTP_EVENT_HEADER_SENT");
        break;
    case HTTP_EVENT_ON_HEADER:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key, evt->header_value);
        break;
    case HTTP_EVENT_ON_DATA:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
        break;
    case HTTP_EVENT_ON_FINISH:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_FINISH");
        break;
    case HTTP_EVENT_DISCONNECTED:
        ESP_LOGD(TAG, "HTTP_EVENT_DISCONNECTED");
        break;
    }
    return ESP_OK;
}

esp_err_t app_device_auth_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }
    
    s_initialized = true;
    ESP_LOGI(TAG, "device auth module initialized");
    return ESP_OK;
}

const char *app_device_auth_result_to_string(app_device_auth_result_t result)
{
    switch (result) {
    case APP_DEVICE_AUTH_OK:
        return "OK";
    case APP_DEVICE_AUTH_ERR_INVALID_CREDENTIALS:
        return "invalid credentials";
    case APP_DEVICE_AUTH_ERR_NETWORK:
        return "network error";
    case APP_DEVICE_AUTH_ERR_HTTP:
        return "HTTP error";
    case APP_DEVICE_AUTH_ERR_PARSE:
        return "parse error";
    case APP_DEVICE_AUTH_ERR_NO_CREDENTIALS:
        return "no credentials";
    default:
        return "unknown error";
    }
}

app_device_auth_result_t app_device_auth_ensure_valid_token(void)
{
    if (app_settings_has_valid_jwt_token()) {
        ESP_LOGI(TAG, "using existing valid JWT token");
        return APP_DEVICE_AUTH_OK;
    }
    
    ESP_LOGI(TAG, "JWT token missing or expired, need to authenticate");
    app_device_auth_response_t response = {0};
    return app_device_auth_authenticate(&response);
}

app_device_auth_result_t app_device_auth_authenticate(app_device_auth_response_t *response)
{
    const char *device_id = app_settings_get_device_id();
    const char *device_secret = app_settings_get_device_secret();
    const char *api_base_url = app_settings_get_api_base_url();
    
    if (api_base_url == NULL || api_base_url[0] == '\0') {
        api_base_url = CONFIG_SMART_PANEL_API_BASE_URL;
    }
    
    return app_device_auth_authenticate_with_credentials(
        device_id,
        device_secret,
        api_base_url,
        response
    );
}

app_device_auth_result_t app_device_auth_authenticate_with_credentials(
    const char *device_id,
    const char *device_secret,
    const char *api_base_url,
    app_device_auth_response_t *response
)
{
    if (response == NULL) {
        return APP_DEVICE_AUTH_ERR_UNKNOWN;
    }
    
    memset(response, 0, sizeof(*response));
    response->result = APP_DEVICE_AUTH_ERR_UNKNOWN;
    
    if (device_id == NULL || device_id[0] == '\0' ||
        device_secret == NULL || device_secret[0] == '\0') {
        ESP_LOGE(TAG, "device_id or device_secret is empty");
        response->result = APP_DEVICE_AUTH_ERR_NO_CREDENTIALS;
        return response->result;
    }
    
    if (api_base_url == NULL || api_base_url[0] == '\0') {
        ESP_LOGE(TAG, "api_base_url is not configured");
        response->result = APP_DEVICE_AUTH_ERR_NO_CREDENTIALS;
        return response->result;
    }
    
    if (app_wifi_connected_already() != WIFI_STATUS_CONNECTED_OK) {
        ESP_LOGE(TAG, "wifi not connected");
        response->result = APP_DEVICE_AUTH_ERR_NETWORK;
        return response->result;
    }
    
    char full_url[512];
    snprintf(full_url, sizeof(full_url), "%s/api/device/auth", api_base_url);
    
    cJSON *request_body = cJSON_CreateObject();
    if (request_body == NULL) {
        ESP_LOGE(TAG, "failed to create request JSON");
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    cJSON_AddStringToObject(request_body, "device_id", device_id);
    cJSON_AddStringToObject(request_body, "device_secret", device_secret);
    
    char *post_data = cJSON_PrintUnformatted(request_body);
    cJSON_Delete(request_body);
    
    if (post_data == NULL) {
        ESP_LOGE(TAG, "failed to serialize request JSON");
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    ESP_LOGI(TAG, "authenticating with: %s", full_url);
    ESP_LOGD(TAG, "request body: %s", post_data);
    
    esp_http_client_config_t config = {
        .url = full_url,
        .method = HTTP_METHOD_POST,
        .event_handler = http_client_event_handler,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };
    
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        free(post_data);
        ESP_LOGE(TAG, "failed to create HTTP client");
        response->result = APP_DEVICE_AUTH_ERR_NETWORK;
        return response->result;
    }
    
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, post_data, strlen(post_data));
    
    esp_err_t err = esp_http_client_perform(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
        free(post_data);
        esp_http_client_cleanup(client);
        response->result = APP_DEVICE_AUTH_ERR_NETWORK;
        return response->result;
    }
    
    int status_code = esp_http_client_get_status_code(client);
    response->http_status = status_code;
    ESP_LOGI(TAG, "HTTP response status: %d", status_code);
    
    if (status_code != 200) {
        ESP_LOGE(TAG, "authentication failed with status: %d", status_code);
        free(post_data);
        esp_http_client_cleanup(client);
        
        if (status_code == 401 || status_code == 403) {
            response->result = APP_DEVICE_AUTH_ERR_INVALID_CREDENTIALS;
        } else {
            response->result = APP_DEVICE_AUTH_ERR_HTTP;
        }
        return response->result;
    }
    
    char *response_buffer = NULL;
    int content_length = esp_http_client_get_content_length(client);
    
    if (content_length <= 0) {
        content_length = 4096;
    }
    
    response_buffer = malloc(content_length + 1);
    if (response_buffer == NULL) {
        ESP_LOGE(TAG, "failed to allocate response buffer");
        free(post_data);
        esp_http_client_cleanup(client);
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    int total_read = 0;
    int read_len = 0;
    while ((read_len = esp_http_client_read(client, response_buffer + total_read, content_length - total_read)) > 0) {
        total_read += read_len;
    }
    response_buffer[total_read] = '\0';
    
    ESP_LOGD(TAG, "response body: %s", response_buffer);
    
    cJSON *root = cJSON_Parse(response_buffer);
    free(response_buffer);
    free(post_data);
    esp_http_client_cleanup(client);
    
    if (root == NULL) {
        ESP_LOGE(TAG, "failed to parse JSON response");
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    cJSON *access_token = cJSON_GetObjectItem(root, "access_token");
    cJSON *token_type = cJSON_GetObjectItem(root, "token_type");
    cJSON *expires_in = cJSON_GetObjectItem(root, "expires_in");
    
    if (!cJSON_IsString(access_token) || access_token->valuestring == NULL) {
        ESP_LOGE(TAG, "missing or invalid access_token in response");
        cJSON_Delete(root);
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    size_t token_len = strlen(access_token->valuestring);
    if (token_len >= sizeof(response->access_token)) {
        ESP_LOGE(TAG, "access_token too long: %u", (unsigned)token_len);
        cJSON_Delete(root);
        response->result = APP_DEVICE_AUTH_ERR_PARSE;
        return response->result;
    }
    
    memcpy(response->access_token, access_token->valuestring, token_len + 1);
    response->access_token[token_len] = '\0';
    
    if (cJSON_IsNumber(expires_in)) {
        response->expires_in = (int32_t)expires_in->valuedouble;
    } else {
        response->expires_in = 86400;
    }
    
    if (cJSON_IsString(token_type)) {
        ESP_LOGD(TAG, "token_type: %s", token_type->valuestring);
    }
    
    cJSON_Delete(root);
    
    int64_t now = (int64_t)time(NULL);
    int64_t expires_at = now + response->expires_in;
    
    esp_err_t save_err = app_settings_set_jwt_token(response->access_token, expires_at);
    if (save_err != ESP_OK) {
        ESP_LOGW(TAG, "failed to save JWT token to settings: %s", esp_err_to_name(save_err));
    }
    
    response->result = APP_DEVICE_AUTH_OK;
    ESP_LOGI(TAG, "authentication successful, token expires in %d seconds", response->expires_in);
    
    return response->result;
}
