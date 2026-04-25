#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SP_WS_PROTOCOL_VERSION            "spws/1.0"

#define SP_WS_AUDIO_CODEC_OPUS            "opus"
#define SP_WS_AUDIO_CODEC_PCM             "pcm"
#define SP_WS_AUDIO_SAMPLE_RATE_HZ        16000
#define SP_WS_AUDIO_CHANNELS              1
#define SP_WS_AUDIO_FRAME_MS              60

#define SP_WS_TYPE_HELLO                  "hello"
#define SP_WS_TYPE_LISTEN                 "listen"
#define SP_WS_TYPE_STT                    "stt"
#define SP_WS_TYPE_LLM                    "llm"
#define SP_WS_TYPE_TTS                    "tts"
#define SP_WS_TYPE_TEXT                   "text"
#define SP_WS_TYPE_ABORT                  "abort"
#define SP_WS_TYPE_ERROR                  "error"
#define SP_WS_TYPE_PING                   "ping"
#define SP_WS_TYPE_PONG                   "pong"

#define SP_WS_TYPE_CHAT                   "chat"
#define SP_WS_TYPE_CHAT_CHUNK             "chat.chunk"
#define SP_WS_TYPE_CHAT_END               "chat.end"
#define SP_WS_TYPE_STT_RESULT             "stt.result"
#define SP_WS_TYPE_AUDIO                  "audio"
#define SP_WS_TYPE_AUDIO_ACK              "audio.ack"
#define SP_WS_TYPE_CONTROL                "control"
#define SP_WS_TYPE_CONTROL_ACK            "control.ack"

#define SP_WS_LISTEN_ACTION_START         "start"
#define SP_WS_LISTEN_ACTION_STOP          "stop"
#define SP_WS_LISTEN_ACTION_DETECT        "detect"

#define SP_WS_STT_STATUS_PARTIAL          "partial"
#define SP_WS_STT_STATUS_FINAL            "final"

#define SP_WS_LLM_STATUS_PARTIAL          "partial"
#define SP_WS_LLM_STATUS_FINAL            "final"

#define SP_WS_TTS_ACTION_START            "start"
#define SP_WS_TTS_ACTION_STOP             "stop"
#define SP_WS_TTS_STATE_START             "start"
#define SP_WS_TTS_STATE_STOP              "stop"
#define SP_WS_TTS_STATE_SENTENCE_START    "sentence_start"
#define SP_WS_TTS_STATE_SENTENCE_TIMING   "sentence_timing"

#define SP_ERR_UNKNOWN                    1000
#define SP_ERR_INVALID_PARAM              1001
#define SP_ERR_UNAUTHORIZED               1002
#define SP_ERR_NOT_FOUND                  1003
#define SP_ERR_TIMEOUT                    1004

#define SP_ERR_CONFIG_VERSION_CONFLICT    2001
#define SP_ERR_CONFIG_SAVE_FAILED         2002

#define SP_ERR_TRANSFER_NO_SPACE          3001
#define SP_ERR_TRANSFER_CHECKSUM_FAIL     3002
#define SP_ERR_TRANSFER_TIMEOUT           3003

#define SP_ERR_AUTH_401                   4001
#define SP_ERR_AUTH_498                   4002
#define SP_ERR_SCHEMA_400                 4100
#define SP_ERR_SESSION_409_BUSY           4209
#define SP_ERR_AUDIO_422_FORMAT           4220
#define SP_ERR_UPSTREAM_502_ASR           4502
#define SP_ERR_UPSTREAM_502_LLM           4503
#define SP_ERR_UPSTREAM_502_TTS           4504
#define SP_ERR_SERVER_500                 5000

#define SP_AUDIO_FRAME_WIRE_VERSION       1
#define SP_AUDIO_FRAME_HEADER_SIZE        20

typedef enum {
    SP_AUDIO_FRAME_KIND_INVALID = 0,
    SP_AUDIO_FRAME_KIND_MIC_UP = 1,
    SP_AUDIO_FRAME_KIND_TTS_DOWN = 2,
} sp_audio_frame_kind_t;

enum {
    SP_AUDIO_FRAME_FLAG_START = (1u << 0),
    SP_AUDIO_FRAME_FLAG_END = (1u << 1),
};

typedef struct __attribute__((packed)) {
    uint8_t ver;
    uint8_t kind;
    uint16_t flags;
    uint32_t seq;
    uint32_t stream_id;
    uint32_t pts_ms;
    uint16_t payload_len;
    uint16_t reserved;
} sp_audio_frame_hdr_t;

#define SP_WS_CLOSE_NORMAL                1000
#define SP_WS_CLOSE_GOING_AWAY            1001
#define SP_WS_CLOSE_PROTOCOL_ERROR        1002
#define SP_WS_CLOSE_UNSUPPORTED_DATA      1003
#define SP_WS_CLOSE_POLICY_VIOLATION      1008
#define SP_WS_CLOSE_MESSAGE_TOO_BIG       1009
#define SP_WS_CLOSE_INTERNAL_ERROR        1011

#define SP_WS_CLOSE_AUTH_EXPIRED          4401
#define SP_WS_CLOSE_AUTH_INVALID          4403
#define SP_WS_CLOSE_SESSION_CONFLICT      4409

static inline uint16_t sp_u16_swap(uint16_t v)
{
    return (uint16_t)((v << 8) | (v >> 8));
}

static inline uint32_t sp_u32_swap(uint32_t v)
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8) |
           ((v & 0xFF000000u) >> 24);
}

static inline void sp_audio_frame_hdr_host_to_be(sp_audio_frame_hdr_t *dst,
                                                 const sp_audio_frame_hdr_t *src)
{
    if (dst == NULL || src == NULL) {
        return;
    }

    *dst = *src;
    dst->flags = sp_u16_swap(src->flags);
    dst->seq = sp_u32_swap(src->seq);
    dst->stream_id = sp_u32_swap(src->stream_id);
    dst->pts_ms = sp_u32_swap(src->pts_ms);
    dst->payload_len = sp_u16_swap(src->payload_len);
    dst->reserved = sp_u16_swap(src->reserved);
}

static inline void sp_audio_frame_hdr_be_to_host(sp_audio_frame_hdr_t *dst,
                                                 const sp_audio_frame_hdr_t *src)
{
    sp_audio_frame_hdr_host_to_be(dst, src);
}

#ifdef __cplusplus
}
#endif
