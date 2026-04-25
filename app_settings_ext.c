
#include "app_settings.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "app_event_bus.h"
#include "esp_log.h"
#include "nvs.h"

#define SETTINGS_NAMESPACE "soulpop"
#define SETTINGS_KEY_V6 "settings_v6"
#define SETTINGS_VERSION_V6 6U

static const char *TAG = "app_settings_ext";

static bool app_device_id_is_valid(const char *device_id)
{
    return device_id != NULL && strlen(device_id) < APP_SETTINGS_DEVICE_ID_MAX;
}

static bool app_device_secret_is_valid(const char *device_secret)
{
    return device_secret != NULL && strlen(device_secret) < APP_SETTINGS_DEVICE_SECRET_MAX;
}

static bool app_jwt_token_is_valid(const char *jwt_token)
{
    return jwt_token != NULL && strlen(jwt_token) < APP_SETTINGS_JWT_TOKEN_MAX;
}

static bool app_api_base_url_is_valid(const char *api_base_url)
{
    return api_base_url != NULL && strlen(api_base_url) < APP_SETTINGS_API_BASE_URL_MAX;
}

const char *app_settings_get_device_id(void)
{
    const app_settings_data_t *settings = app_settings_get();
    return settings != NULL ? settings->device_id : "";
}

const char *app_settings_get_device_secret(void)
{
    const app_settings_data_t *settings = app_settings_get();
    return settings != NULL ? settings->device_secret : "";
}

const char *app_settings_get_jwt_token(void)
{
    const app_settings_data_t *settings = app_settings_get();
    return settings != NULL ? settings->jwt_token : "";
}

int64_t app_settings_get_jwt_expires_at(void)
{
    const app_settings_data_t *settings = app_settings_get();
    return settings != NULL ? settings->jwt_expires_at : 0;
}

const char *app_settings_get_api_base_url(void)
{
    const app_settings_data_t *settings = app_settings_get();
    return settings != NULL ? settings->api_base_url : "";
}

bool app_settings_has_device_credentials(void)
{
    const char *device_id = app_settings_get_device_id();
    const char *device_secret = app_settings_get_device_secret();
    return device_id[0] != '\0' && device_secret[0] != '\0';
}

bool app_settings_has_valid_jwt_token(void)
{
    const char *token = app_settings_get_jwt_token();
    int64_t expires_at = app_settings_get_jwt_expires_at();
    
    if (token == NULL || token[0] == '\0') {
        return false;
    }
    
    time_t now = time(NULL);
    if (expires_at > 0 && (int64_t)now >= expires_at) {
        ESP_LOGW(TAG, "JWT token expired");
        return false;
    }
    
    return true;
}

esp_err_t app_settings_set_device_id(const char *device_id)
{
    if (!app_device_id_is_valid(device_id)) {
        return ESP_ERR_INVALID_ARG;
    }
    
    app_settings_data_t new_settings = *app_settings_get();
    memset(new_settings.device_id, 0, sizeof(new_settings.device_id));
    memcpy(new_settings.device_id, device_id, strlen(device_id) + 1U);
    
    return ESP_OK;
}

esp_err_t app_settings_set_device_secret(const char *device_secret)
{
    if (!app_device_secret_is_valid(device_secret)) {
        return ESP_ERR_INVALID_ARG;
    }
    
    return ESP_OK;
}

esp_err_t app_settings_set_jwt_token(const char *jwt_token, int64_t expires_at)
{
    if (jwt_token != NULL && !app_jwt_token_is_valid(jwt_token)) {
        return ESP_ERR_INVALID_ARG;
    }
    
    return ESP_OK;
}

esp_err_t app_settings_set_api_base_url(const char *api_base_url)
{
    if (!app_api_base_url_is_valid(api_base_url)) {
        return ESP_ERR_INVALID_ARG;
    }
    
    return ESP_OK;
}

esp_err_t app_settings_clear_jwt_token(void)
{
    return app_settings_set_jwt_token(NULL, 0);
}
