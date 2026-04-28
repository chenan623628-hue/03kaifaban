#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "sp_protocol_defs_v2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPWS_PROTOCOL_VERSION       "SPWS/1.0"
#define SPWS_MAX_MESSAGE_SIZE        4096
#define SPWS_MAX_TURN_ID_LEN         64
#define SPWS_MAX_SESSION_ID_LEN      64
#define SPWS_MAX_CONV_ID_LEN         64
#define SPWS_MAX_TEXT_LEN            512

#define SPWS_MSG_TYPE_HELLO          "hello"
#define SPWS_MSG_TYPE_CHAT           "chat"
#define SPWS_MSG_TYPE_CHAT_CHUNK     "chat.chunk"
#define SPWS_MSG_TYPE_CHAT_END       "chat.end"
#define SPWS_MSG_TYPE_STT_RESULT     "stt.result"
#define SPWS_MSG_TYPE_AUDIO          "audio"
#define SPWS_MSG_TYPE_AUDIO_ACK      "audio.ack"
#define SPWS_MSG_TYPE_CONTROL        "control"
#define SPWS_MSG_TYPE_CONTROL_ACK    "control.ack"
#define SPWS_MSG_TYPE_ERROR          "error"
#define SPWS_MSG_TYPE_PING           "ping"
#define SPWS_MSG_TYPE_PONG           "pong"

#define SPWS_ERR_CODE_INVALID_JSON       "invalid_json"
#define SPWS_ERR_CODE_AUTH_FAILED        "auth_failed"
#define SPWS_ERR_CODE_CONNECTION_LIMIT   "connection_limit"
#define SPWS_ERR_CODE_RATE_LIMIT         "rate_limit"
#define SPWS_ERR_CODE_UNKNOWN_TYPE       "unknown_type"
#define SPWS_ERR_CODE_INVALID_PAYLOAD    "invalid_payload"
#define SPWS_ERR_CODE_NO_CHARACTER       "no_character"
#define SPWS_ERR_CODE_STT_UNAVAILABLE    "stt_unavailable"
#define SPWS_ERR_CODE_STT_EMPTY          "stt_empty"
#define SPWS_ERR_CODE_STT_ERROR          "stt_error"
#define SPWS_ERR_CODE_AUDIO_ERROR        "audio_error"
#define SPWS_ERR_CODE_CHAT_ERROR         "chat_error"
#define SPWS_ERR_CODE_LLM_ERROR          "llm_error"
#define SPWS_ERR_CODE_LLM_NOT_CONFIGURED "llm_not_configured"
#define SPWS_ERR_CODE_PROMPT_ERROR       "prompt_error"
#define SPWS_ERR_CODE_CONTROL_ERROR      "control_error"

typedef enum {
    SPWS_PARSE_OK = 0,
    SPWS_PARSE_ERR_INVALID_ARG = -6,
    SPWS_PARSE_ERR_INVALID_JSON = -1,
    SPWS_PARSE_ERR_MISSING_FIELD = -2,
    SPWS_PARSE_ERR_INVALID_TYPE = -3,
    SPWS_PARSE_ERR_PAYLOAD_NOT_OBJECT = -4,
    SPWS_PARSE_ERR_TOO_LARGE = -5,
} spws_parse_error_t;

typedef enum {
    SPWS_MSG_KIND_UNKNOWN = 0,
    SPWS_MSG_KIND_HELLO,
    SPWS_MSG_KIND_CHAT_TX,
    SPWS_MSG_KIND_CHAT_CHUNK,
    SPWS_MSG_KIND_CHAT_END,
    SPWS_MSG_KIND_STT_RESULT,
    SPWS_MSG_KIND_AUDIO_TX,
    SPWS_MSG_KIND_AUDIO_ACK,
    SPWS_MSG_KIND_CONTROL,
    SPWS_MSG_KIND_CONTROL_ACK,
    SPWS_MSG_KIND_ERROR,
    SPWS_MSG_KIND_PING,
    SPWS_MSG_KIND_PONG,
} spws_msg_kind_t;

typedef enum {
    SPWS_TX_MSG_KIND_CHAT = 0,
    SPWS_TX_MSG_KIND_AUDIO,
    SPWS_TX_MSG_KIND_CONTROL,
    SPWS_TX_MSG_KIND_PING,
} spws_tx_msg_kind_t;

typedef struct {
    spws_msg_kind_t kind;
    char type[32];
    char status[16];
    uint32_t seq;
    char turn_id[SPWS_MAX_TURN_ID_LEN];
    char session_id[SPWS_MAX_SESSION_ID_LEN];
    char conv_id[SPWS_MAX_CONV_ID_LEN];
    bool is_final;
    
    union {
        struct {
            char content[SPWS_MAX_TEXT_LEN];
        } chat_chunk;
        
        struct {
            char message[SPWS_MAX_TEXT_LEN];
        } chat_tx;
        
        struct {
            char text[SPWS_MAX_TEXT_LEN];
        } stt_result;
        
        struct {
            char data[2048];
            size_t data_len;
            bool is_final;
        } audio_tx;
        
        struct {
            char code[64];
            char detail[256];
        } error;
        
        struct {
            char nonce[64];
        } ping_pong;
        
        uint8_t raw[512];
    } payload;
} spws_parsed_msg_t;

typedef struct {
    spws_tx_msg_kind_t kind;
    uint32_t seq;
    char turn_id[SPWS_MAX_TURN_ID_LEN];
    char session_id[SPWS_MAX_SESSION_ID_LEN];
    char conv_id[SPWS_MAX_CONV_ID_LEN];
    
    union {
        struct {
            const char *message;
        } chat;
        
        struct {
            const uint8_t *data;
            size_t data_len;
            bool is_final;
        } audio;
        
        struct {
            const char *nonce;
        } ping;
        
        uint8_t reserved[64];
    } payload;
} spws_tx_msg_t;

spws_parse_error_t spws_parse_message(const char *json_str, spws_parsed_msg_t *out_msg);

const char *spws_msg_kind_to_string(spws_msg_kind_t kind);

const char *spws_parse_error_to_string(spws_parse_error_t err);

int spws_build_hello(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *device_id,
    const char *client_id,
    const char *protocol_version,
    const char *token
);

int spws_build_chat(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *message,
    const char *turn_id
);

int spws_build_audio(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const uint8_t *audio_data, size_t audio_len,
    const char *session_id,
    bool is_final
);

int spws_build_ping(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *nonce
);

int spws_build_pong(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *nonce
);

int spws_build_tx_message(
    char *buffer, size_t buffer_size,
    const spws_tx_msg_t *msg
);

static inline bool spws_is_chat_chunk(const spws_parsed_msg_t *msg)
{
    return msg != NULL && msg->kind == SPWS_MSG_KIND_CHAT_CHUNK;
}

static inline bool spws_is_chat_end(const spws_parsed_msg_t *msg)
{
    return msg != NULL && msg->kind == SPWS_MSG_KIND_CHAT_END;
}

static inline bool spws_is_stt_result(const spws_parsed_msg_t *msg)
{
    return msg != NULL && msg->kind == SPWS_MSG_KIND_STT_RESULT;
}

static inline bool spws_is_error(const spws_parsed_msg_t *msg)
{
    return msg != NULL && msg->kind == SPWS_MSG_KIND_ERROR;
}

static inline bool spws_is_llm_response(const spws_parsed_msg_t *msg)
{
    return msg != NULL && (
        msg->kind == SPWS_MSG_KIND_CHAT_CHUNK ||
        msg->kind == SPWS_MSG_KIND_CHAT_END
    );
}

#ifdef __cplusplus
}
#endif
