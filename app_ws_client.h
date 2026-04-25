#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "sp_protocol_defs.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_WS_CLIENT_EVENT_TEXT_MAX 256
#define APP_WS_CLIENT_BINARY_PAYLOAD_MAX 1024
#define APP_WS_CLIENT_TURN_ID_MAX 128

#define APP_WS_CLIENT_JSON_UNKNOWN        0
#define APP_WS_CLIENT_JSON_HELLO          1
#define APP_WS_CLIENT_JSON_STT            2
#define APP_WS_CLIENT_JSON_LLM            3
#define APP_WS_CLIENT_JSON_TTS            4
#define APP_WS_CLIENT_JSON_TTS_TIMING     5

#define APP_WS_CLIENT_STATUS_UNKNOWN      0
#define APP_WS_CLIENT_STATUS_CONNECTED    1
#define APP_WS_CLIENT_STATUS_DISCONNECTED 2
#define APP_WS_CLIENT_STATUS_HELLO_ACK    3
#define APP_WS_CLIENT_STATUS_TTS_START    4
#define APP_WS_CLIENT_STATUS_TTS_STOP     5

#define APP_WS_CLIENT_TTS_ALIGN_SOURCE_UNKNOWN   0
#define APP_WS_CLIENT_TTS_ALIGN_SOURCE_ESTIMATE  1
#define APP_WS_CLIENT_TTS_ALIGN_SOURCE_VENDOR    2

typedef enum {
    APP_WS_CLIENT_EVT_STATUS = 0,
    APP_WS_CLIENT_EVT_ERROR,
    APP_WS_CLIENT_EVT_JSON,
    APP_WS_CLIENT_EVT_BINARY,
} app_ws_client_event_type_t;

typedef struct {
    app_ws_client_event_type_t type;
    int code;
    bool is_final;
    bool frame_hdr_valid;
    bool tts_alignment_valid;
    uint8_t tts_align_source;
    uint16_t tts_sentence_index;
    uint16_t tts_align_char_count;
    uint32_t tts_align_duration_ms;
    uint32_t tts_align_offset_ms;
    uint32_t stream_id;
    size_t binary_len;
    size_t binary_payload_len;
    sp_audio_frame_hdr_t frame_hdr;
    uint8_t binary_payload[APP_WS_CLIENT_BINARY_PAYLOAD_MAX];
    char text[APP_WS_CLIENT_EVENT_TEXT_MAX + 1];
    char turn_id[APP_WS_CLIENT_TURN_ID_MAX + 1];
} app_ws_client_event_t;

typedef void (*app_ws_client_binary_handler_t)(const app_ws_client_event_t *event, void *user_ctx);

typedef struct {
    uint32_t audio_tx_frames;
    uint32_t audio_tx_failures;
    uint32_t audio_rx_frames;
    uint64_t audio_tx_bytes;
    uint64_t audio_rx_bytes;
    bool audio_is_pcm;
} app_ws_client_audio_stats_t;

typedef enum {
    APP_WS_CLIENT_AUTH_MODE_NONE = 0,
    APP_WS_CLIENT_AUTH_MODE_JWT_URL,
    APP_WS_CLIENT_AUTH_MODE_JWT_HELLO,
    APP_WS_CLIENT_AUTH_MODE_ACCESS_TOKEN,
} app_ws_client_auth_mode_t;

esp_err_t app_ws_client_start(void);
esp_err_t app_ws_client_stop(void);
esp_err_t app_ws_client_deinit(void);
bool app_ws_client_is_running(void);
bool app_ws_client_is_connected(void);

esp_err_t app_ws_client_read_event(app_ws_client_event_t *event, TickType_t ticks_to_wait);
void app_ws_client_clear_events(void);
void app_ws_client_set_binary_handler(app_ws_client_binary_handler_t handler, void *user_ctx);

esp_err_t app_ws_client_send_listen(const char *action, uint32_t stream_id, const char *reason);
esp_err_t app_ws_client_send_text(const char *text, const char *turn_id);
esp_err_t app_ws_client_send_chat(const char *message, const char *turn_id);
esp_err_t app_ws_client_send_abort(const char *turn_id, const char *reason);
esp_err_t app_ws_client_send_audio_frame(const sp_audio_frame_hdr_t *hdr_host,
                                         const uint8_t *payload, size_t payload_len);
esp_err_t app_ws_client_send_audio_json(const uint8_t *payload, size_t payload_len,
                                         uint32_t seq, uint32_t stream_id, bool is_start, bool is_end);
esp_err_t app_ws_client_send_ping(void);
bool app_ws_client_audio_is_pcm(void);
void app_ws_client_get_audio_stats(app_ws_client_audio_stats_t *out);

void app_ws_client_set_auth_mode(app_ws_client_auth_mode_t mode);
void app_ws_client_set_jwt_token(const char *token);
const char *app_ws_client_get_jwt_token(void);

#ifdef __cplusplus
}
#endif
