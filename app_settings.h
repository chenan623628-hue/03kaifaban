#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define APP_SETTINGS_WALLPAPER_ID_MAX 32
#define APP_SETTINGS_WIFI_SSID_MAX 32
#define APP_SETTINGS_WIFI_PASSWORD_MAX 64
#define APP_SETTINGS_PHONE_MEDIA_HOST_MAX 64
#define APP_SETTINGS_IMAGE_PATH_MAX 96
#define APP_SETTINGS_LLM_BASE_URL_MAX 192
#define APP_SETTINGS_LLM_API_KEY_MAX 128
#define APP_SETTINGS_WS_URL_MAX 192

#define APP_SETTINGS_DEVICE_ID_MAX 64
#define APP_SETTINGS_DEVICE_SECRET_MAX 128
#define APP_SETTINGS_JWT_TOKEN_MAX 512
#define APP_SETTINGS_API_BASE_URL_MAX 192

typedef enum {
    APP_SETTINGS_SLEEP_MODE_SCREEN_OFF = 0,
    APP_SETTINGS_SLEEP_MODE_STATIC_IMAGE,
    APP_SETTINGS_SLEEP_MODE_LIGHT_SLEEP,
    APP_SETTINGS_SLEEP_MODE_NO_SLEEP,
    APP_SETTINGS_SLEEP_MODE_MAX,
} app_settings_sleep_mode_t;

typedef enum {
    APP_SETTINGS_UI_THEME_LIGHT = 0,
    APP_SETTINGS_UI_THEME_DARK,
    APP_SETTINGS_UI_THEME_MAX,
} app_settings_ui_theme_t;

typedef struct {
    uint8_t volume;
    uint8_t standby_time;
    uint8_t sleep_mode;
    uint8_t brightness;
    int16_t time_zone_offset_min;
    bool haptic_enabled;
    bool sfx_enabled;
    uint8_t ui_theme;
    char wallpaper_id[APP_SETTINGS_WALLPAPER_ID_MAX];
    bool wifi_enabled;
    bool bt_enabled;
    bool device_paired;
    char wifi_ssid[APP_SETTINGS_WIFI_SSID_MAX];
    char wifi_password[APP_SETTINGS_WIFI_PASSWORD_MAX];
    char phone_media_host[APP_SETTINGS_PHONE_MEDIA_HOST_MAX];
    uint16_t phone_media_port;
    char sleep_static_img[APP_SETTINGS_IMAGE_PATH_MAX];
    char wallpaper_img[APP_SETTINGS_IMAGE_PATH_MAX];
    uint8_t wallpaper_sort_desc;
    char llm_base_url[APP_SETTINGS_LLM_BASE_URL_MAX];
    char llm_api_key[APP_SETTINGS_LLM_API_KEY_MAX];
    char ws_url[APP_SETTINGS_WS_URL_MAX];

    char device_id[APP_SETTINGS_DEVICE_ID_MAX];
    char device_secret[APP_SETTINGS_DEVICE_SECRET_MAX];
    char jwt_token[APP_SETTINGS_JWT_TOKEN_MAX];
    int64_t jwt_expires_at;
    char api_base_url[APP_SETTINGS_API_BASE_URL_MAX];
} app_settings_data_t;

esp_err_t app_settings_init(void);
const app_settings_data_t *app_settings_get(void);
uint8_t app_settings_get_volume(void);
esp_err_t app_settings_set_volume(uint8_t volume);
uint8_t app_settings_get_standby_time(void);
esp_err_t app_settings_set_standby_time(uint8_t standby_time);
uint8_t app_settings_get_sleep_mode(void);
esp_err_t app_settings_set_sleep_mode(uint8_t sleep_mode);
uint8_t app_settings_get_brightness(void);
esp_err_t app_settings_set_brightness(uint8_t brightness);
int16_t app_settings_get_timezone_offset_min(void);
esp_err_t app_settings_set_timezone_offset_min(int16_t offset_min);
bool app_settings_is_haptic_enabled(void);
esp_err_t app_settings_set_haptic_enabled(bool enabled);
bool app_settings_is_sfx_enabled(void);
esp_err_t app_settings_set_sfx_enabled(bool enabled);
uint8_t app_settings_get_ui_theme(void);
esp_err_t app_settings_set_ui_theme(uint8_t theme);
const char *app_settings_get_wallpaper_id(void);
esp_err_t app_settings_set_wallpaper_id(const char *wallpaper_id);
bool app_settings_is_wifi_enabled(void);
esp_err_t app_settings_set_wifi_enabled(bool enabled);
bool app_settings_is_bt_enabled(void);
esp_err_t app_settings_set_bt_enabled(bool enabled);
bool app_settings_is_device_paired(void);
esp_err_t app_settings_set_device_paired(bool paired);
esp_err_t app_settings_reset_pairing_state(void);
esp_err_t app_settings_restore_defaults(void);
esp_err_t app_settings_inject_corrupt_blob_for_test(void);
bool app_settings_has_wifi_credentials(void);
const char *app_settings_get_wifi_ssid(void);
const char *app_settings_get_wifi_password(void);
esp_err_t app_settings_set_wifi_credentials(const char *ssid, const char *password);
const char *app_settings_get_phone_media_host(void);
uint16_t app_settings_get_phone_media_port(void);
esp_err_t app_settings_set_phone_media_endpoint(const char *host, uint16_t port);
bool app_settings_has_llm_config(void);
const char *app_settings_get_llm_base_url(void);
const char *app_settings_get_llm_api_key(void);
esp_err_t app_settings_set_llm_config(const char *base_url, const char *api_key);
bool app_settings_has_ws_url(void);
const char *app_settings_get_ws_url(void);
esp_err_t app_settings_set_ws_url(const char *ws_url);

const char *app_settings_get_device_id(void);
const char *app_settings_get_device_secret(void);
const char *app_settings_get_jwt_token(void);
int64_t app_settings_get_jwt_expires_at(void);
const char *app_settings_get_api_base_url(void);

esp_err_t app_settings_set_device_id(const char *device_id);
esp_err_t app_settings_set_device_secret(const char *device_secret);
esp_err_t app_settings_set_jwt_token(const char *jwt_token, int64_t expires_at);
esp_err_t app_settings_set_api_base_url(const char *api_base_url);
esp_err_t app_settings_clear_jwt_token(void);

bool app_settings_has_device_credentials(void);
bool app_settings_has_valid_jwt_token(void);
