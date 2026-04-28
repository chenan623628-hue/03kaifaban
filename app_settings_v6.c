#include "app_settings_v6.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "nvs.h"
#include "sdkconfig.h"

#ifndef CONFIG_SMART_PANEL_WS_URL
#define CONFIG_SMART_PANEL_WS_URL ""
#endif

static const char *TAG = "app_settings_v6";

static bool s_initialized = false;
static app_settings_v6_data_t s_settings_v6;
static char s_ws_url_buffer[APP_SETTINGS_V6_WS_URL_MAX + 128];

#define SETTINGS_NAMESPACE "soulpop"

static bool s_device_id_is_valid(const char *device_id)
{
    return device_id != NULL && strlen(device_id) < APP_SETTINGS_V6_DEVICE_ID_MAX;
}

static bool s_device_secret_is_valid(const char *device_secret)
{
    return device_secret != NULL && strlen(device_secret) < APP_SETTINGS_V6_DEVICE_SECRET_MAX;
}

static bool s_jwt_token_is_valid(const char *jwt_token)
{
    return jwt_token != NULL && strlen(jwt_token) < APP_SETTINGS_V6_JWT_TOKEN_MAX;
}

static bool s_api_base_url_is_valid(const char *api_base_url)
{
    return api_base_url != NULL && strlen(api_base_url) < APP_SETTINGS_V6_API_BASE_URL_MAX;
}

static bool s_ws_url_is_valid(const char *ws_url)
{
    return ws_url != NULL && strlen(ws_url) < APP_SETTINGS_V6_WS_URL_MAX;
}

static void s_sanitize_v6(void)
{
    s_settings_v6.device_id[APP_SETTINGS_V6_DEVICE_ID_MAX - 1U] = '\0';
    s_settings_v6.device_secret[APP_SETTINGS_V6_DEVICE_SECRET_MAX - 1U] = '\0';
    s_settings_v6.jwt_token[APP_SETTINGS_V6_JWT_TOKEN_MAX - 1U] = '\0';
    s_settings_v6.api_base_url[APP_SETTINGS_V6_API_BASE_URL_MAX - 1U] = '\0';
    s_settings_v6.ws_url[APP_SETTINGS_V6_WS_URL_MAX - 1U] = '\0';

    if (s_settings_v6.auth_mode > APP_WS_AUTH_MODE_BOTH) {
        s_settings_v6.auth_mode = APP_WS_AUTH_MODE_QUERY_PARAM;
    }
}

static void s_load_defaults_v6(void)
{
    memset(&s_settings_v6, 0, sizeof(s_settings_v6));

#ifdef CONFIG_SMART_PANEL_WS_AUTH_MODE
    s_settings_v6.auth_mode = CONFIG_SMART_PANEL_WS_AUTH_MODE;
#else
    s_settings_v6.auth_mode = APP_WS_AUTH_MODE_QUERY_PARAM;
#endif
    s_settings_v6.jwt_expires_at = 0;
    s_settings_v6.jwt_issued_at = 0;

#ifdef CONFIG_SMART_PANEL_API_BASE_URL
    if (CONFIG_SMART_PANEL_API_BASE_URL[0] != '\0') {
        strncpy(s_settings_v6.api_base_url, CONFIG_SMART_PANEL_API_BASE_URL,
                APP_SETTINGS_V6_API_BASE_URL_MAX - 1);
    }
#endif

#ifdef CONFIG_SMART_PANEL_DEVICE_ID
    if (CONFIG_SMART_PANEL_DEVICE_ID[0] != '\0') {
        strncpy(s_settings_v6.device_id, CONFIG_SMART_PANEL_DEVICE_ID,
                APP_SETTINGS_V6_DEVICE_ID_MAX - 1);
    }
#endif

#ifdef CONFIG_SMART_PANEL_DEVICE_SECRET
    if (CONFIG_SMART_PANEL_DEVICE_SECRET[0] != '\0') {
        strncpy(s_settings_v6.device_secret, CONFIG_SMART_PANEL_DEVICE_SECRET,
                APP_SETTINGS_V6_DEVICE_SECRET_MAX - 1);
    }
#endif

#ifdef CONFIG_SMART_PANEL_WS_URL
    if (CONFIG_SMART_PANEL_WS_URL[0] != '\0') {
        strncpy(s_settings_v6.ws_url, CONFIG_SMART_PANEL_WS_URL,
                APP_SETTINGS_V6_WS_URL_MAX - 1);
    }
#endif

    s_sanitize_v6();
}

static esp_err_t s_save_to_nvs_v6(void)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }

    app_settings_blob_v6_t blob = {
        .version = SETTINGS_VERSION_V6,
        .data = s_settings_v6,
    };

    err = nvs_set_blob(handle, SETTINGS_KEY_V6, &blob, sizeof(blob));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_blob failed: %s", esp_err_to_name(err));
        nvs_close(handle);
        return err;
    }

    err = nvs_commit(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_commit failed: %s", esp_err_to_name(err));
        nvs_close(handle);
        return err;
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "v6 settings saved to NVS successfully");
    return ESP_OK;
}

static esp_err_t s_load_from_nvs_v6(void)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open for read failed: %s", esp_err_to_name(err));
        return err;
    }

    app_settings_blob_v6_t blob = {0};
    size_t blob_size = sizeof(blob);

    err = nvs_get_blob(handle, SETTINGS_KEY_V6, &blob, &blob_size);
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_get_blob v6 failed: %s", esp_err_to_name(err));
        return err;
    }

    if (blob_size != sizeof(blob) || blob.version != SETTINGS_VERSION_V6) {
        ESP_LOGW(TAG, "v6 blob mismatch: size=%d, version=%lu",
                 (int)blob_size, (unsigned long)blob.version);
        return ESP_ERR_NVS_INVALID_LENGTH;
    }

    s_settings_v6 = blob.data;
    s_sanitize_v6();

    ESP_LOGI(TAG, "v6 settings loaded from NVS");
    return ESP_OK;
}

app_settings_v6_error_t app_settings_v6_init(void)
{
    if (s_initialized) {
        ESP_LOGD(TAG, "already initialized");
        return APP_SETTINGS_V6_OK;
    }

    s_load_defaults_v6();

    esp_err_t err = s_load_from_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no v6 settings found, using defaults, will save on first write");
    }

    s_initialized = true;

    ESP_LOGI(TAG, "initialized v6 settings module");
    app_settings_v6_log_credentials_safe();

    return APP_SETTINGS_V6_OK;
}

bool app_settings_v6_is_initialized(void)
{
    return s_initialized;
}

const char *app_settings_v6_get_device_id(void)
{
    return s_initialized ? s_settings_v6.device_id : "";
}

const char *app_settings_v6_get_device_secret(void)
{
    return s_initialized ? s_settings_v6.device_secret : "";
}

const char *app_settings_v6_get_jwt_token(void)
{
    return s_initialized ? s_settings_v6.jwt_token : "";
}

int64_t app_settings_v6_get_jwt_expires_at(void)
{
    return s_initialized ? s_settings_v6.jwt_expires_at : 0;
}

const char *app_settings_v6_get_api_base_url(void)
{
    return s_initialized ? s_settings_v6.api_base_url : "";
}

app_ws_auth_mode_t app_settings_v6_get_auth_mode(void)
{
    return (app_ws_auth_mode_t)s_settings_v6.auth_mode;
}

bool app_settings_v6_has_device_credentials(void)
{
    if (!s_initialized) {
        return false;
    }
    return s_settings_v6.device_id[0] != '\0' &&
           s_settings_v6.device_secret[0] != '\0';
}

bool app_settings_v6_has_jwt_token(void)
{
    if (!s_initialized) {
        return false;
    }
    return s_settings_v6.jwt_token[0] != '\0';
}

bool app_settings_v6_is_jwt_valid(void)
{
    if (!app_settings_v6_has_jwt_token()) {
        return false;
    }

    if (s_settings_v6.jwt_expires_at <= 0) {
        return true;
    }

    time_t now = time(NULL);
    if ((int64_t)now >= s_settings_v6.jwt_expires_at) {
        ESP_LOGW(TAG, "JWT token expired (expires_at=%lld, now=%lld)",
                 (long long)s_settings_v6.jwt_expires_at, (long long)now);
        return false;
    }

    return true;
}

bool app_settings_v6_has_valid_jwt_token(void)
{
    return app_settings_v6_is_jwt_valid();
}

int64_t app_settings_v6_get_jwt_remaining_seconds(void)
{
    if (!app_settings_v6_has_jwt_token()) {
        return -1;
    }

    if (s_settings_v6.jwt_expires_at <= 0) {
        return INT64_MAX;
    }

    time_t now = time(NULL);
    int64_t remaining = s_settings_v6.jwt_expires_at - (int64_t)now;

    return remaining > 0 ? remaining : 0;
}

int64_t app_settings_v6_get_token_remaining_seconds(void)
{
    return app_settings_v6_get_jwt_remaining_seconds();
}

bool app_settings_v6_should_refresh_jwt(void)
{
    int64_t remaining = app_settings_v6_get_jwt_remaining_seconds();

    if (remaining < 0) {
        return true;
    }

    if (remaining <= APP_SETTINGS_JWT_REFRESH_THRESHOLD_SEC) {
        ESP_LOGW(TAG, "JWT token will expire soon (remaining=%lld sec), should refresh",
                 (long long)remaining);
        return true;
    }

    return false;
}

const char *app_settings_v6_get_ws_url_with_auth(void)
{
    if (!s_initialized) {
        return "";
    }

    s_ws_url_buffer[0] = '\0';

    const char *base_ws_url = s_settings_v6.ws_url;
    if (base_ws_url[0] == '\0') {
        ESP_LOGW(TAG, "WS URL not configured");
        return "";
    }

    app_ws_auth_mode_t mode = (app_ws_auth_mode_t)s_settings_v6.auth_mode;

    if (mode == APP_WS_AUTH_MODE_QUERY_PARAM || mode == APP_WS_AUTH_MODE_BOTH) {
        if (app_settings_v6_has_jwt_token()) {
            const char *token = s_settings_v6.jwt_token;

            size_t url_len = strlen(base_ws_url);
            size_t token_len = strlen(token);

            size_t required = url_len + 1 + 6 + token_len + 1;
            if (required >= sizeof(s_ws_url_buffer)) {
                ESP_LOGE(TAG, "WS URL + token too long");
                return base_ws_url;
            }

            strcpy(s_ws_url_buffer, base_ws_url);

            if (strchr(base_ws_url, '?') == NULL) {
                strcat(s_ws_url_buffer, "?");
            } else {
                strcat(s_ws_url_buffer, "&");
            }

            strcat(s_ws_url_buffer, "token=");
            strcat(s_ws_url_buffer, token);

            ESP_LOGD(TAG, "WS URL with auth param built");
            return s_ws_url_buffer;
        }
    }

    return base_ws_url;
}

esp_err_t app_settings_v6_set_device_id(const char *device_id)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_device_id_is_valid(device_id)) {
        ESP_LOGE(TAG, "invalid device_id");
        return ESP_ERR_INVALID_ARG;
    }

    memset(s_settings_v6.device_id, 0, sizeof(s_settings_v6.device_id));
    strncpy(s_settings_v6.device_id, device_id, APP_SETTINGS_V6_DEVICE_ID_MAX - 1);

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to save device_id to NVS");
        return err;
    }

    ESP_LOGI(TAG, "device_id saved (safe)");
    return ESP_OK;
}

esp_err_t app_settings_v6_set_device_secret(const char *device_secret)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_device_secret_is_valid(device_secret)) {
        ESP_LOGE(TAG, "invalid device_secret");
        return ESP_ERR_INVALID_ARG;
    }

    memset(s_settings_v6.device_secret, 0, sizeof(s_settings_v6.device_secret));
    strncpy(s_settings_v6.device_secret, device_secret, APP_SETTINGS_V6_DEVICE_SECRET_MAX - 1);

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to save device_secret to NVS");
        memset(s_settings_v6.device_secret, 0, sizeof(s_settings_v6.device_secret));
        return err;
    }

    ESP_LOGI(TAG, "device_secret saved (*** hidden ***)");
    return ESP_OK;
}

esp_err_t app_settings_v6_set_jwt_token(const char *jwt_token, int64_t expires_in_sec)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (jwt_token == NULL) {
        return app_settings_v6_clear_jwt_token();
    }

    if (!s_jwt_token_is_valid(jwt_token)) {
        ESP_LOGE(TAG, "jwt_token too long");
        return ESP_ERR_INVALID_ARG;
    }

    memset(s_settings_v6.jwt_token, 0, sizeof(s_settings_v6.jwt_token));
    strncpy(s_settings_v6.jwt_token, jwt_token, APP_SETTINGS_V6_JWT_TOKEN_MAX - 1);

    time_t now = time(NULL);
    s_settings_v6.jwt_issued_at = (int64_t)now;
    if (expires_in_sec > 0) {
        s_settings_v6.jwt_expires_at = (int64_t)now + expires_in_sec;
    } else {
        s_settings_v6.jwt_expires_at = 0;
    }

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to save jwt_token to NVS");
        memset(s_settings_v6.jwt_token, 0, sizeof(s_settings_v6.jwt_token));
        s_settings_v6.jwt_expires_at = 0;
        s_settings_v6.jwt_issued_at = 0;
        return err;
    }

    if (expires_in_sec > 0) {
        ESP_LOGI(TAG, "jwt_token saved, expires in %lld seconds", (long long)expires_in_sec);
    } else {
        ESP_LOGI(TAG, "jwt_token saved (no expiration)");
    }

    return ESP_OK;
}

esp_err_t app_settings_v6_set_api_base_url(const char *api_base_url)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_api_base_url_is_valid(api_base_url)) {
        ESP_LOGE(TAG, "invalid api_base_url");
        return ESP_ERR_INVALID_ARG;
    }

    memset(s_settings_v6.api_base_url, 0, sizeof(s_settings_v6.api_base_url));
    strncpy(s_settings_v6.api_base_url, api_base_url, APP_SETTINGS_V6_API_BASE_URL_MAX - 1);

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to save api_base_url to NVS");
        return err;
    }

    ESP_LOGI(TAG, "api_base_url saved: %s", s_settings_v6.api_base_url);
    return ESP_OK;
}

esp_err_t app_settings_v6_set_auth_mode(app_ws_auth_mode_t mode)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (mode > APP_WS_AUTH_MODE_BOTH) {
        ESP_LOGE(TAG, "invalid auth_mode: %d", (int)mode);
        return ESP_ERR_INVALID_ARG;
    }

    s_settings_v6.auth_mode = (uint8_t)mode;

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to save auth_mode to NVS");
        return err;
    }

    ESP_LOGI(TAG, "auth_mode saved: %d", (int)mode);
    return ESP_OK;
}

esp_err_t app_settings_v6_clear_jwt_token(void)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    memset(s_settings_v6.jwt_token, 0, sizeof(s_settings_v6.jwt_token));
    s_settings_v6.jwt_expires_at = 0;
    s_settings_v6.jwt_issued_at = 0;

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to clear jwt_token from NVS");
        return err;
    }

    ESP_LOGI(TAG, "jwt_token cleared");
    return ESP_OK;
}

esp_err_t app_settings_v6_clear_all_credentials(void)
{
    if (!s_initialized) {
        ESP_LOGE(TAG, "not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    memset(s_settings_v6.device_id, 0, sizeof(s_settings_v6.device_id));
    memset(s_settings_v6.device_secret, 0, sizeof(s_settings_v6.device_secret));
    memset(s_settings_v6.jwt_token, 0, sizeof(s_settings_v6.jwt_token));
    s_settings_v6.jwt_expires_at = 0;
    s_settings_v6.jwt_issued_at = 0;

    esp_err_t err = s_save_to_nvs_v6();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to clear credentials from NVS");
        return err;
    }

    ESP_LOGW(TAG, "ALL credentials cleared from settings");
    return ESP_OK;
}

void app_settings_v6_log_credentials_safe(void)
{
    if (!s_initialized) {
        ESP_LOGI(TAG, "settings not initialized");
        return;
    }

    ESP_LOGI(TAG, "=== v6 Settings Status ===");

    const char *device_id = s_settings_v6.device_id;
    if (device_id[0] != '\0') {
        size_t len = strlen(device_id);
        if (len > 6) {
            ESP_LOGI(TAG, "  device_id: %.*s***%s", 3, device_id,
                     len > 6 ? device_id + len - 3 : "");
        } else {
            ESP_LOGI(TAG, "  device_id: *** (hidden)");
        }
    } else {
        ESP_LOGW(TAG, "  device_id: NOT SET");
    }

    if (s_settings_v6.device_secret[0] != '\0') {
        ESP_LOGI(TAG, "  device_secret: *** SET (hidden) ***");
    } else {
        ESP_LOGW(TAG, "  device_secret: NOT SET");
    }

    if (s_settings_v6.jwt_token[0] != '\0') {
        int64_t remaining = app_settings_v6_get_jwt_remaining_seconds();
        if (remaining < 0) {
            ESP_LOGI(TAG, "  jwt_token: SET (no expiration)");
        } else if (remaining > 0) {
            int64_t hours = remaining / 3600;
            int64_t mins = (remaining % 3600) / 60;
            ESP_LOGI(TAG, "  jwt_token: SET (valid, %lldh %lldm remaining)",
                     (long long)hours, (long long)mins);
        } else {
            ESP_LOGW(TAG, "  jwt_token: SET BUT EXPIRED");
        }
    } else {
        ESP_LOGW(TAG, "  jwt_token: NOT SET");
    }

    if (s_settings_v6.api_base_url[0] != '\0') {
        ESP_LOGI(TAG, "  api_base_url: %s", s_settings_v6.api_base_url);
    } else {
        ESP_LOGW(TAG, "  api_base_url: NOT SET");
    }

    if (s_settings_v6.ws_url[0] != '\0') {
        ESP_LOGI(TAG, "  ws_url: %s", s_settings_v6.ws_url);
    } else {
        ESP_LOGW(TAG, "  ws_url: NOT SET");
    }

    ESP_LOGI(TAG, "  auth_mode: %d", (int)s_settings_v6.auth_mode);
    ESP_LOGI(TAG, "==========================");
}
