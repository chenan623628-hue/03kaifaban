#include "spws_device_auth.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

#include "app_settings_v6.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "sdkconfig.h"

#ifndef CONFIG_SMART_PANEL_API_BASE_URL
#define CONFIG_SMART_PANEL_API_BASE_URL ""
#endif

static const char *TAG = "spws_auth";

static bool s_initialized = false;
static spws_auth_state_t s_state = SPWS_AUTH_STATE_UNINITIALIZED;
static spws_auth_stats_t s_stats = {0};
static char s_ws_url_buffer[1024] = {0};
static char s_mask_buffer[256] = {0};

static int64_t s_timestamp_sec(void)
{
    return (int64_t)time(NULL);
}

const char *spws_auth_mask_sensitive(const char *str, int show_prefix, int show_suffix)
{
    if (str == NULL || str[0] == '\0') {
        return "(empty)";
    }

    size_t len = strlen(str);
    if (len <= (size_t)(show_prefix + show_suffix)) {
        return "***";
    }

    memset(s_mask_buffer, 0, sizeof(s_mask_buffer));

    int written = 0;
    for (int i = 0; i < show_prefix && i < (int)len; i++) {
        if (written < (int)sizeof(s_mask_buffer) - 1) {
            s_mask_buffer[written++] = str[i];
        }
    }

    const char *ellipsis = "***";
    int ellipsis_len = strlen(ellipsis);
    for (int i = 0; i < ellipsis_len && written < (int)sizeof(s_mask_buffer) - 1; i++) {
        s_mask_buffer[written++] = ellipsis[i];
    }

    int start = (int)len - show_suffix;
    if (start < show_prefix) {
        start = show_prefix;
    }
    for (int i = start; i < (int)len && written < (int)sizeof(s_mask_buffer) - 1; i++) {
        s_mask_buffer[written++] = str[i];
    }

    s_mask_buffer[written] = '\0';
    return s_mask_buffer;
}

const char *spws_auth_mask_token_safe(const char *token)
{
    return spws_auth_mask_sensitive(token, 12, 8);
}

const char *spws_auth_mask_secret_safe(const char *secret)
{
    return spws_auth_mask_sensitive(secret, 4, 4);
}

const char *spws_auth_error_to_string(spws_auth_error_t err)
{
    switch (err) {
    case SPWS_AUTH_OK: return "ok";
    case SPWS_AUTH_ERR_NOT_INITIALIZED: return "not_initialized";
    case SPWS_AUTH_ERR_NO_CREDENTIALS: return "no_credentials";
    case SPWS_AUTH_ERR_NETWORK: return "network_error";
    case SPWS_AUTH_ERR_HTTP: return "http_error";
    case SPWS_AUTH_ERR_INVALID_RESPONSE: return "invalid_response";
    case SPWS_AUTH_ERR_INVALID_CREDENTIALS: return "invalid_credentials";
    case SPWS_AUTH_ERR_RATE_LIMIT: return "rate_limit";
    case SPWS_AUTH_ERR_TIMEOUT: return "timeout";
    case SPWS_AUTH_ERR_NVS: return "nvs_error";
    case SPWS_AUTH_ERR_TOKEN_EXPIRED: return "token_expired";
    case SPWS_AUTH_ERR_SSL: return "ssl_error";
    default: return "unknown";
    }
}

const char *spws_auth_state_to_string(spws_auth_state_t state)
{
    switch (state) {
    case SPWS_AUTH_STATE_UNINITIALIZED: return "uninitialized";
    case SPWS_AUTH_STATE_NO_CREDENTIALS: return "no_credentials";
    case SPWS_AUTH_STATE_HAS_CREDENTIALS: return "has_credentials";
    case SPWS_AUTH_STATE_TOKEN_VALID: return "token_valid";
    case SPWS_AUTH_STATE_TOKEN_EXPIRED: return "token_expired";
    case SPWS_AUTH_STATE_REFRESHING: return "refreshing";
    case SPWS_AUTH_STATE_ERROR: return "error";
    default: return "unknown";
    }
}

spws_auth_state_t spws_auth_get_state(void)
{
    return s_state;
}

void spws_auth_get_stats(spws_auth_stats_t *out_stats)
{
    if (out_stats == NULL) {
        return;
    }
    *out_stats = s_stats;
    out_stats->state = s_state;
}

bool spws_auth_is_initialized(void)
{
    return s_initialized;
}

esp_err_t spws_auth_init(void)
{
    if (s_initialized) {
        SPWS_AUTH_LOGI(TAG, "already initialized");
        return ESP_OK;
    }

    memset(&s_stats, 0, sizeof(s_stats));
    s_state = SPWS_AUTH_STATE_UNINITIALIZED;

    app_settings_v6_error_t err = app_settings_v6_init();
    if (err != APP_SETTINGS_V6_OK) {
        SPWS_AUTH_LOGE(TAG, "app_settings_v6_init failed: %d", (int)err);
        s_state = SPWS_AUTH_STATE_ERROR;
        return ESP_FAIL;
    }

    s_initialized = true;

    if (app_settings_v6_has_device_credentials()) {
        s_state = SPWS_AUTH_STATE_HAS_CREDENTIALS;
        SPWS_AUTH_LOGI(TAG, "has device credentials");
    } else {
        s_state = SPWS_AUTH_STATE_NO_CREDENTIALS;
        SPWS_AUTH_LOGW(TAG, "no device credentials configured");
    }

    if (app_settings_v6_has_jwt_token()) {
        if (app_settings_v6_is_jwt_valid()) {
            s_state = SPWS_AUTH_STATE_TOKEN_VALID;
            int64_t remaining = app_settings_v6_get_token_remaining_seconds();
            SPWS_AUTH_LOGI(TAG, "has valid token, remaining: %lld sec", (long long)remaining);
        } else {
            s_state = SPWS_AUTH_STATE_TOKEN_EXPIRED;
            SPWS_AUTH_LOGW(TAG, "has token but expired");
        }
    }

    s_stats.token_issued_at = 0;
    s_stats.token_expires_at = 0;
    s_stats.token_refreshed_at = 0;

    SPWS_AUTH_LOGI(TAG, "initialized, state: %s", spws_auth_state_to_string(s_state));
    spws_auth_log_stats_safe();

    return ESP_OK;
}

void spws_auth_deinit(void)
{
    if (!s_initialized) {
        return;
    }

    SPWS_AUTH_LOGI(TAG, "deinitialized");
    s_initialized = false;
    s_state = SPWS_AUTH_STATE_UNINITIALIZED;
}

static esp_err_t s_http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
    case HTTP_EVENT_ERROR:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_ERROR");
        break;
    case HTTP_EVENT_ON_CONNECTED:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_ON_CONNECTED");
        break;
    case HTTP_EVENT_HEADER_SENT:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_HEADER_SENT");
        break;
    case HTTP_EVENT_ON_HEADER:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_ON_HEADER, key=%s", evt->header_key);
        break;
    case HTTP_EVENT_ON_DATA:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", (int)evt->data_len);
        break;
    case HTTP_EVENT_ON_FINISH:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_ON_FINISH");
        break;
    case HTTP_EVENT_DISCONNECTED:
        SPWS_AUTH_LOGD(TAG, "HTTP_EVENT_DISCONNECTED");
        break;
    }
    return ESP_OK;
}

spws_auth_error_t spws_auth_authenticate_with_credentials(
    const char *device_id,
    const char *device_secret,
    const char *api_base_url,
    spws_auth_response_t *out_response
)
{
    if (out_response == NULL) {
        return SPWS_AUTH_ERR_INVALID_ARG;
    }

    memset(out_response, 0, sizeof(spws_auth_response_t));
    out_response->error_code = SPWS_AUTH_ERR_NETWORK;

    if (device_id == NULL || device_id[0] == '\0' ||
        device_secret == NULL || device_secret[0] == '\0') {
        SPWS_AUTH_LOGW(TAG, "missing credentials");
        out_response->error_code = SPWS_AUTH_ERR_NO_CREDENTIALS;
        return SPWS_AUTH_ERR_NO_CREDENTIALS;
    }

    if (api_base_url == NULL || api_base_url[0] == '\0') {
        SPWS_AUTH_LOGW(TAG, "missing api_base_url");
        out_response->error_code = SPWS_AUTH_ERR_NO_CREDENTIALS;
        return SPWS_AUTH_ERR_NO_CREDENTIALS;
    }

    char full_url[512];
    int url_len = snprintf(full_url, sizeof(full_url), "%s%s", api_base_url, SPWS_AUTH_API_PATH);
    if (url_len < 0 || (size_t)url_len >= sizeof(full_url)) {
        SPWS_AUTH_LOGE(TAG, "url too long");
        out_response->error_code = SPWS_AUTH_ERR_INVALID_ARG;
        return SPWS_AUTH_ERR_INVALID_ARG;
    }

    SPWS_AUTH_LOGI(TAG, "authenticating to: %s", full_url);
    SPWS_AUTH_LOGI(TAG, "device_id: %s", spws_auth_mask_secret_safe(device_id));
    SPWS_AUTH_LOGI(TAG, "device_secret: %s", spws_auth_mask_secret_safe(device_secret));

    cJSON *request_body = cJSON_CreateObject();
    if (request_body == NULL) {
        SPWS_AUTH_LOGE(TAG, "cJSON create failed");
        out_response->error_code = SPWS_AUTH_ERR_INVALID_RESPONSE;
        return SPWS_AUTH_ERR_INVALID_RESPONSE;
    }

    cJSON_AddStringToObject(request_body, "device_id", device_id);
    cJSON_AddStringToObject(request_body, "device_secret", device_secret);

    char *post_data = cJSON_PrintUnformatted(request_body);
    cJSON_Delete(request_body);

    if (post_data == NULL) {
        SPWS_AUTH_LOGE(TAG, "cJSON print failed");
        out_response->error_code = SPWS_AUTH_ERR_INVALID_RESPONSE;
        return SPWS_AUTH_ERR_INVALID_RESPONSE;
    }

    SPWS_AUTH_LOGD(TAG, "request body (masked): device_id=%s, device_secret=***",
                   spws_auth_mask_secret_safe(device_id));

    esp_http_client_config_t config = {
        .url = full_url,
        .method = HTTP_METHOD_POST,
        .event_handler = s_http_event_handler,
        .timeout_ms = SPWS_AUTH_TIMEOUT_MS,
    };

#if defined(CONFIG_SPWS_AUTH_VERIFY_SSL) && CONFIG_SPWS_AUTH_VERIFY_SSL
    config.crt_bundle_attach = esp_crt_bundle_attach;
    SPWS_AUTH_LOGI(TAG, "SSL verification enabled");
#else
    SPWS_AUTH_LOGW(TAG, "SSL verification disabled (not recommended for production)");
#endif

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        free(post_data);
        SPWS_AUTH_LOGE(TAG, "http client init failed");
        out_response->error_code = SPWS_AUTH_ERR_NETWORK;
        return SPWS_AUTH_ERR_NETWORK;
    }

    esp_err_t err = esp_http_client_set_header(client, "Content-Type", "application/json");
    if (err != ESP_OK) {
        SPWS_AUTH_LOGW(TAG, "set header failed: %s", esp_err_to_name(err));
    }

    err = esp_http_client_set_post_field(client, post_data, strlen(post_data));
    if (err != ESP_OK) {
        SPWS_AUTH_LOGE(TAG, "set post field failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        free(post_data);
        out_response->error_code = SPWS_AUTH_ERR_NETWORK;
        return SPWS_AUTH_ERR_NETWORK;
    }

    s_stats.last_auth_attempt_ts = s_timestamp_sec();

    err = esp_http_client_perform(client);
    if (err != ESP_OK) {
        SPWS_AUTH_LOGE(TAG, "http request failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        free(post_data);
        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        out_response->error_code = SPWS_AUTH_ERR_NETWORK;
        return SPWS_AUTH_ERR_NETWORK;
    }

    int status_code = esp_http_client_get_status_code(client);
    out_response->http_status = status_code;
    SPWS_AUTH_LOGI(TAG, "http status: %d", status_code);

    int content_length = esp_http_client_get_content_length(client);
    int buffer_size = (content_length > 0 && content_length < 4096) ? content_length + 1 : 4096;

    char *response_buffer = (char *)malloc(buffer_size);
    if (response_buffer == NULL) {
        SPWS_AUTH_LOGE(TAG, "malloc failed for response buffer");
        esp_http_client_cleanup(client);
        free(post_data);
        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        out_response->error_code = SPWS_AUTH_ERR_NETWORK;
        return SPWS_AUTH_ERR_NETWORK;
    }

    int total_read = 0;
    int read_len = 0;
    while (total_read < buffer_size - 1 &&
           (read_len = esp_http_client_read(client, response_buffer + total_read, 
                                            buffer_size - 1 - total_read)) > 0) {
        total_read += read_len;
    }
    response_buffer[total_read] = '\0';

    SPWS_AUTH_LOGD(TAG, "response length: %d", total_read);

    esp_http_client_cleanup(client);
    free(post_data);

    if (status_code != 200) {
        SPWS_AUTH_LOGW(TAG, "auth failed with status %d", status_code);
        SPWS_AUTH_LOGD(TAG, "response: [masked - may contain sensitive data, length=%d]", total_read);

        if (status_code == 401 || status_code == 403) {
            out_response->error_code = SPWS_AUTH_ERR_INVALID_CREDENTIALS;
            snprintf(out_response->error_message, sizeof(out_response->error_message),
                     "invalid credentials (status %d)", status_code);
        } else if (status_code == 429) {
            out_response->error_code = SPWS_AUTH_ERR_RATE_LIMIT;
            snprintf(out_response->error_message, sizeof(out_response->error_message),
                     "rate limited");
        } else {
            out_response->error_code = SPWS_AUTH_ERR_HTTP;
            snprintf(out_response->error_message, sizeof(out_response->error_message),
                     "http error %d", status_code);
        }

        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        free(response_buffer);
        return out_response->error_code;
    }

    cJSON *root = cJSON_Parse(response_buffer);
    free(response_buffer);

    if (root == NULL) {
        SPWS_AUTH_LOGE(TAG, "json parse failed");
        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        out_response->error_code = SPWS_AUTH_ERR_INVALID_RESPONSE;
        return SPWS_AUTH_ERR_INVALID_RESPONSE;
    }

    cJSON *access_token = cJSON_GetObjectItem(root, "access_token");
    cJSON *token_type = cJSON_GetObjectItem(root, "token_type");
    cJSON *expires_in = cJSON_GetObjectItem(root, "expires_in");

    if (!cJSON_IsString(access_token) || access_token->valuestring == NULL) {
        SPWS_AUTH_LOGE(TAG, "missing or invalid access_token");
        cJSON_Delete(root);
        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        out_response->error_code = SPWS_AUTH_ERR_INVALID_RESPONSE;
        return SPWS_AUTH_ERR_INVALID_RESPONSE;
    }

    size_t token_len = strlen(access_token->valuestring);
    if (token_len >= sizeof(out_response->access_token)) {
        SPWS_AUTH_LOGE(TAG, "access_token too long: %zu", token_len);
        cJSON_Delete(root);
        s_stats.consecutive_failures++;
        s_stats.total_auth_failures++;
        out_response->error_code = SPWS_AUTH_ERR_INVALID_RESPONSE;
        return SPWS_AUTH_ERR_INVALID_RESPONSE;
    }

    strncpy(out_response->access_token, access_token->valuestring, 
            sizeof(out_response->access_token) - 1);

    if (cJSON_IsString(token_type) && token_type->valuestring != NULL) {
        strncpy(out_response->token_type, token_type->valuestring,
                sizeof(out_response->token_type) - 1);
    } else {
        strncpy(out_response->token_type, "bearer", sizeof(out_response->token_type) - 1);
    }

    if (cJSON_IsNumber(expires_in)) {
        out_response->expires_in = (int32_t)expires_in->valuedouble;
    } else {
        out_response->expires_in = 86400;
    }

    cJSON_Delete(root);

    SPWS_AUTH_LOGI(TAG, "auth successful");
    SPWS_AUTH_LOGI(TAG, "token_type: %s", out_response->token_type);
    SPWS_AUTH_LOGI(TAG, "expires_in: %d", (int)out_response->expires_in);
    SPWS_AUTH_LOGI(TAG, "access_token (masked): %s", 
                   spws_auth_mask_token_safe(out_response->access_token));

    s_stats.consecutive_failures = 0;
    s_stats.total_auth_successes++;
    s_stats.token_issued_at = s_timestamp_sec();
    s_stats.token_expires_at = s_stats.token_issued_at + out_response->expires_in;

    out_response->error_code = SPWS_AUTH_OK;
    return SPWS_AUTH_OK;
}

spws_auth_error_t spws_auth_authenticate(spws_auth_response_t *out_response)
{
    if (!s_initialized) {
        SPWS_AUTH_LOGE(TAG, "not initialized");
        if (out_response != NULL) {
            out_response->error_code = SPWS_AUTH_ERR_NOT_INITIALIZED;
        }
        return SPWS_AUTH_ERR_NOT_INITIALIZED;
    }

    if (out_response == NULL) {
        return SPWS_AUTH_ERR_INVALID_ARG;
    }

    if (!app_settings_v6_has_device_credentials()) {
        SPWS_AUTH_LOGW(TAG, "no device credentials");
        out_response->error_code = SPWS_AUTH_ERR_NO_CREDENTIALS;
        s_state = SPWS_AUTH_STATE_NO_CREDENTIALS;
        return SPWS_AUTH_ERR_NO_CREDENTIALS;
    }

    const char *device_id = app_settings_v6_get_device_id();
    const char *device_secret = app_settings_v6_get_device_secret();
    const char *api_base_url = app_settings_v6_get_api_base_url();

    if (api_base_url == NULL || api_base_url[0] == '\0') {
#ifdef CONFIG_SMART_PANEL_API_BASE_URL
        api_base_url = CONFIG_SMART_PANEL_API_BASE_URL;
#else
        SPWS_AUTH_LOGW(TAG, "no api_base_url configured");
        out_response->error_code = SPWS_AUTH_ERR_NO_CREDENTIALS;
        return SPWS_AUTH_ERR_NO_CREDENTIALS;
#endif
    }

    s_state = SPWS_AUTH_STATE_REFRESHING;

    spws_auth_error_t result = spws_auth_authenticate_with_credentials(
        device_id, device_secret, api_base_url, out_response
    );

    if (result == SPWS_AUTH_OK) {
        esp_err_t save_err = app_settings_v6_set_jwt_token(
            out_response->access_token,
            (int64_t)out_response->expires_in
        );

        if (save_err != ESP_OK) {
            SPWS_AUTH_LOGW(TAG, "failed to save token to NVS: %s", esp_err_to_name(save_err));
        }

        s_state = SPWS_AUTH_STATE_TOKEN_VALID;
        s_stats.token_refreshed_at = s_timestamp_sec();
        s_stats.token_expires_at = s_stats.token_issued_at + out_response->expires_in;
    } else {
        if (result == SPWS_AUTH_ERR_INVALID_CREDENTIALS) {
            s_state = SPWS_AUTH_STATE_ERROR;
        } else {
            s_state = SPWS_AUTH_STATE_HAS_CREDENTIALS;
        }
    }

    return result;
}

spws_auth_error_t spws_auth_ensure_token(void)
{
    if (!s_initialized) {
        return SPWS_AUTH_ERR_NOT_INITIALIZED;
    }

    if (app_settings_v6_has_valid_jwt_token()) {
        SPWS_AUTH_LOGI(TAG, "using existing valid token");
        s_state = SPWS_AUTH_STATE_TOKEN_VALID;
        return SPWS_AUTH_OK;
    }

    SPWS_AUTH_LOGI(TAG, "no valid token, need to authenticate");

    spws_auth_response_t response = {0};
    return spws_auth_authenticate(&response);
}

bool spws_auth_has_valid_token(void)
{
    if (!s_initialized) {
        return false;
    }
    return app_settings_v6_has_valid_jwt_token();
}

int64_t spws_auth_get_token_remaining_seconds(void)
{
    if (!s_initialized) {
        return -1;
    }
    return app_settings_v6_get_jwt_remaining_seconds();
}

bool spws_auth_should_refresh(void)
{
    if (!s_initialized) {
        return false;
    }

    int64_t remaining = spws_auth_get_token_remaining_seconds();

    if (remaining < 0) {
        return true;
    }

    if (remaining <= SPWS_TOKEN_REFRESH_ADVANCE_SEC) {
        SPWS_AUTH_LOGW(TAG, "token will expire soon (%lld sec remaining), should refresh",
                       (long long)remaining);
        return true;
    }

    return false;
}

spws_auth_error_t spws_auth_refresh_if_needed(void)
{
    if (!spws_auth_should_refresh()) {
        return SPWS_AUTH_OK;
    }

    SPWS_AUTH_LOGI(TAG, "refreshing token");

    spws_auth_response_t response = {0};
    spws_auth_error_t result = spws_auth_authenticate(&response);

    if (result == SPWS_AUTH_OK) {
        SPWS_AUTH_LOGI(TAG, "token refreshed successfully");
    } else {
        SPWS_AUTH_LOGW(TAG, "token refresh failed: %s", spws_auth_error_to_string(result));
    }

    return result;
}

const char *spws_auth_get_token(void)
{
    if (!s_initialized) {
        return "";
    }
    return app_settings_v6_get_jwt_token();
}

const char *spws_auth_get_ws_url_with_auth(void)
{
    if (!s_initialized) {
        return "";
    }

    s_ws_url_buffer[0] = '\0';

    const char *base_url = app_settings_v6_get_ws_url_with_auth();
    if (base_url == NULL || base_url[0] == '\0') {
        SPWS_AUTH_LOGW(TAG, "no ws url configured");
        return "";
    }

    size_t url_len = strlen(base_url);
    if (url_len >= sizeof(s_ws_url_buffer)) {
        SPWS_AUTH_LOGE(TAG, "ws url too long");
        return base_url;
    }

    strncpy(s_ws_url_buffer, base_url, sizeof(s_ws_url_buffer) - 1);

    SPWS_AUTH_LOGD(TAG, "ws url with auth (masked token if any)");
    return s_ws_url_buffer;
}

void spws_auth_log_stats_safe(void)
{
    if (!s_initialized) {
        SPWS_AUTH_LOGI(TAG, "not initialized");
        return;
    }

    SPWS_AUTH_LOGI(TAG, "=== auth stats ===");
    SPWS_AUTH_LOGI(TAG, "  state: %s", spws_auth_state_to_string(s_state));
    SPWS_AUTH_LOGI(TAG, "  total_auth_successes: %d", (int)s_stats.total_auth_successes);
    SPWS_AUTH_LOGI(TAG, "  total_auth_failures: %d", (int)s_stats.total_auth_failures);
    SPWS_AUTH_LOGI(TAG, "  consecutive_failures: %d", (int)s_stats.consecutive_failures);

    int64_t remaining = spws_auth_get_token_remaining_seconds();
    if (remaining < 0) {
        SPWS_AUTH_LOGI(TAG, "  token: none");
    } else if (remaining == 0) {
        SPWS_AUTH_LOGW(TAG, "  token: EXPIRED");
    } else {
        int64_t hours = remaining / 3600;
        int64_t mins = (remaining % 3600) / 60;
        SPWS_AUTH_LOGI(TAG, "  token: valid (%lldh %lldm remaining)", (long long)hours, (long long)mins);
    }

    SPWS_AUTH_LOGI(TAG, "=================");
}
