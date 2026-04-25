#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_DEVICE_AUTH_OK = 0,
    APP_DEVICE_AUTH_ERR_INVALID_CREDENTIALS,
    APP_DEVICE_AUTH_ERR_NETWORK,
    APP_DEVICE_AUTH_ERR_HTTP,
    APP_DEVICE_AUTH_ERR_PARSE,
    APP_DEVICE_AUTH_ERR_NO_CREDENTIALS,
    APP_DEVICE_AUTH_ERR_UNKNOWN,
} app_device_auth_result_t;

typedef struct {
    app_device_auth_result_t result;
    char access_token[512];
    int32_t expires_in;
    int http_status;
} app_device_auth_response_t;

esp_err_t app_device_auth_init(void);

app_device_auth_result_t app_device_auth_authenticate(app_device_auth_response_t *response);

app_device_auth_result_t app_device_auth_authenticate_with_credentials(
    const char *device_id,
    const char *device_secret,
    const char *api_base_url,
    app_device_auth_response_t *response
);

app_device_auth_result_t app_device_auth_ensure_valid_token(void);

const char *app_device_auth_result_to_string(app_device_auth_result_t result);

#ifdef __cplusplus
}
#endif
