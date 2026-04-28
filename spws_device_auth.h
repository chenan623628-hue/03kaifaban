#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_settings_v6.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPWS_AUTH_API_PATH           "/api/devices/auth"
#define SPWS_AUTH_TIMEOUT_MS         15000
#define SPWS_AUTH_RETRY_COUNT        3
#define SPWS_AUTH_RETRY_DELAY_MS     1000

#ifdef CONFIG_SPWS_JWT_REFRESH_THRESHOLD_SEC
#define SPWS_TOKEN_REFRESH_ADVANCE_SEC  CONFIG_SPWS_JWT_REFRESH_THRESHOLD_SEC
#else
#define SPWS_TOKEN_REFRESH_ADVANCE_SEC  1800
#endif

#ifdef CONFIG_SPWS_TOKEN_MIN_REMAINING_SEC
#define SPWS_TOKEN_MIN_REMAINING_SEC  CONFIG_SPWS_TOKEN_MIN_REMAINING_SEC
#else
#define SPWS_TOKEN_MIN_REMAINING_SEC    300
#endif

typedef enum {
    SPWS_AUTH_OK = 0,
    SPWS_AUTH_ERR_NOT_INITIALIZED = -1,
    SPWS_AUTH_ERR_NO_CREDENTIALS = -2,
    SPWS_AUTH_ERR_NETWORK = -3,
    SPWS_AUTH_ERR_HTTP = -4,
    SPWS_AUTH_ERR_INVALID_RESPONSE = -5,
    SPWS_AUTH_ERR_INVALID_CREDENTIALS = -6,
    SPWS_AUTH_ERR_RATE_LIMIT = -7,
    SPWS_AUTH_ERR_TIMEOUT = -8,
    SPWS_AUTH_ERR_NVS = -9,
    SPWS_AUTH_ERR_TOKEN_EXPIRED = -10,
    SPWS_AUTH_ERR_SSL = -11,
} spws_auth_error_t;

typedef enum {
    SPWS_AUTH_STATE_UNINITIALIZED = 0,
    SPWS_AUTH_STATE_NO_CREDENTIALS,
    SPWS_AUTH_STATE_HAS_CREDENTIALS,
    SPWS_AUTH_STATE_TOKEN_VALID,
    SPWS_AUTH_STATE_TOKEN_EXPIRED,
    SPWS_AUTH_STATE_REFRESHING,
    SPWS_AUTH_STATE_ERROR,
} spws_auth_state_t;

typedef struct {
    char access_token[768];
    int32_t expires_in;
    char token_type[32];
    int http_status;
    spws_auth_error_t error_code;
    char error_message[128];
} spws_auth_response_t;

typedef struct {
    spws_auth_state_t state;
    int64_t last_auth_attempt_ts;
    int32_t consecutive_failures;
    int32_t total_auth_successes;
    int32_t total_auth_failures;
    int64_t token_issued_at;
    int64_t token_expires_at;
    int64_t token_refreshed_at;
} spws_auth_stats_t;

esp_err_t spws_auth_init(void);

void spws_auth_deinit(void);

bool spws_auth_is_initialized(void);

spws_auth_state_t spws_auth_get_state(void);

void spws_auth_get_stats(spws_auth_stats_t *out_stats);

spws_auth_error_t spws_auth_authenticate(spws_auth_response_t *out_response);

spws_auth_error_t spws_auth_authenticate_with_credentials(
    const char *device_id,
    const char *device_secret,
    const char *api_base_url,
    spws_auth_response_t *out_response
);

spws_auth_error_t spws_auth_ensure_token(void);

spws_auth_error_t spws_auth_refresh_if_needed(void);

bool spws_auth_has_valid_token(void);

int64_t spws_auth_get_token_remaining_seconds(void);

bool spws_auth_should_refresh(void);

const char *spws_auth_get_token(void);

const char *spws_auth_get_ws_url_with_auth(void);

void spws_auth_log_stats_safe(void);

const char *spws_auth_error_to_string(spws_auth_error_t err);

const char *spws_auth_state_to_string(spws_auth_state_t state);

void spws_auth_sensitive_log(const char *tag, const char *fmt, ...);

#define SPWS_AUTH_LOGI(tag, fmt, ...) \
    ESP_LOGI(tag, fmt, ##__VA_ARGS__)

#define SPWS_AUTH_LOGW(tag, fmt, ...) \
    ESP_LOGW(tag, fmt, ##__VA_ARGS__)

#define SPWS_AUTH_LOGE(tag, fmt, ...) \
    ESP_LOGE(tag, fmt, ##__VA_ARGS__)

#define SPWS_AUTH_LOGD(tag, fmt, ...) \
    ESP_LOGD(tag, fmt, ##__VA_ARGS__)

#define SPWS_AUTH_MASK_TOKEN(token) \
    spws_auth_mask_token_safe(token)

#define SPWS_AUTH_MASK_SECRET(secret) \
    spws_auth_mask_secret_safe(secret)

const char *spws_auth_mask_token_safe(const char *token);
const char *spws_auth_mask_secret_safe(const char *secret);
const char *spws_auth_mask_sensitive(const char *str, int show_prefix, int show_suffix);

#ifdef CONFIG_SPWS_AUTH_VERIFY_SSL
#define SPWS_AUTH_SSL_VERIFY true
#else
#define SPWS_AUTH_SSL_VERIFY false
#endif

#ifdef CONFIG_SPWS_AUTH_PREFER_HTTPS
#define SPWS_AUTH_PREFER_HTTPS true
#else
#define SPWS_AUTH_PREFER_HTTPS false
#endif

#ifdef __cplusplus
}
#endif
