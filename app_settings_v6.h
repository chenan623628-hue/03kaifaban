#pragma once

#include "app_settings.h"
#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CONFIG_SMART_PANEL_API_BASE_URL
#define CONFIG_SMART_PANEL_API_BASE_URL ""
#endif

#ifndef CONFIG_SMART_PANEL_DEVICE_ID
#define CONFIG_SMART_PANEL_DEVICE_ID ""
#endif

#ifndef CONFIG_SMART_PANEL_DEVICE_SECRET
#define CONFIG_SMART_PANEL_DEVICE_SECRET ""
#endif

#define APP_SETTINGS_V6_DEVICE_ID_MAX      64
#define APP_SETTINGS_V6_DEVICE_SECRET_MAX  128
#define APP_SETTINGS_V6_JWT_TOKEN_MAX      768
#define APP_SETTINGS_V6_API_BASE_URL_MAX   256
#define APP_SETTINGS_V6_WS_URL_MAX          256

#define SETTINGS_KEY_V6                     "settings_v6"
#define SETTINGS_VERSION_V6                 6U

#ifdef CONFIG_SPWS_JWT_REFRESH_THRESHOLD_SEC
#define APP_SETTINGS_JWT_REFRESH_THRESHOLD_SEC  CONFIG_SPWS_JWT_REFRESH_THRESHOLD_SEC
#else
#define APP_SETTINGS_JWT_REFRESH_THRESHOLD_SEC  1800
#endif

typedef enum {
    APP_SETTINGS_V6_OK = 0,
    APP_SETTINGS_V6_ERR_NOT_INITIALIZED,
    APP_SETTINGS_V6_ERR_NVS_ERROR,
    APP_SETTINGS_V6_ERR_INVALID_ARG,
    APP_SETTINGS_V6_ERR_NO_CREDENTIALS,
    APP_SETTINGS_V6_ERR_TOKEN_EXPIRED,
} app_settings_v6_error_t;

typedef enum {
    APP_WS_AUTH_MODE_QUERY_PARAM = 0,
    APP_WS_AUTH_MODE_HELLO_PAYLOAD = 1,
    APP_WS_AUTH_MODE_BOTH = 2,
} app_ws_auth_mode_t;

const char *app_settings_v6_get_device_id(void);
const char *app_settings_v6_get_device_secret(void);
const char *app_settings_v6_get_jwt_token(void);
int64_t app_settings_v6_get_jwt_expires_at(void);
const char *app_settings_v6_get_api_base_url(void);
const char *app_settings_v6_get_ws_url_with_auth(void);
app_ws_auth_mode_t app_settings_v6_get_auth_mode(void);

bool app_settings_v6_has_device_credentials(void);
bool app_settings_v6_has_jwt_token(void);
bool app_settings_v6_is_jwt_valid(void);
bool app_settings_v6_has_valid_jwt_token(void);
bool app_settings_v6_should_refresh_jwt(void);
int64_t app_settings_v6_get_jwt_remaining_seconds(void);
int64_t app_settings_v6_get_token_remaining_seconds(void);

esp_err_t app_settings_v6_set_device_id(const char *device_id);
esp_err_t app_settings_v6_set_device_secret(const char *device_secret);
esp_err_t app_settings_v6_set_jwt_token(const char *jwt_token, int64_t expires_in_sec);
esp_err_t app_settings_v6_set_api_base_url(const char *api_base_url);
esp_err_t app_settings_v6_set_auth_mode(app_ws_auth_mode_t mode);

esp_err_t app_settings_v6_clear_jwt_token(void);
esp_err_t app_settings_v6_clear_all_credentials(void);

app_settings_v6_error_t app_settings_v6_init(void);
bool app_settings_v6_is_initialized(void);
void app_settings_v6_log_credentials_safe(void);

typedef struct {
    char device_id[APP_SETTINGS_V6_DEVICE_ID_MAX];
    char device_secret[APP_SETTINGS_V6_DEVICE_SECRET_MAX];
    char jwt_token[APP_SETTINGS_V6_JWT_TOKEN_MAX];
    int64_t jwt_expires_at;
    int64_t jwt_issued_at;
    char api_base_url[APP_SETTINGS_V6_API_BASE_URL_MAX];
    char ws_url[APP_SETTINGS_V6_WS_URL_MAX];
    uint8_t auth_mode;
    uint8_t _reserved[3];
    uint32_t _pad1;
    uint64_t _pad2;
    uint64_t _pad3;
    uint64_t _pad4;
} app_settings_v6_data_t;

typedef struct {
    uint32_t version;
    app_settings_v6_data_t data;
} app_settings_blob_v6_t;

#ifdef __cplusplus
}
#endif
