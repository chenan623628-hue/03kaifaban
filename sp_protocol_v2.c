#include "sp_protocol_defs_v2.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "spws_proto";

const char *spws_msg_kind_to_string(spws_msg_kind_t kind)
{
    switch (kind) {
    case SPWS_MSG_KIND_HELLO: return "hello";
    case SPWS_MSG_KIND_CHAT_TX: return "chat";
    case SPWS_MSG_KIND_CHAT_CHUNK: return "chat.chunk";
    case SPWS_MSG_KIND_CHAT_END: return "chat.end";
    case SPWS_MSG_KIND_STT_RESULT: return "stt.result";
    case SPWS_MSG_KIND_AUDIO_TX: return "audio";
    case SPWS_MSG_KIND_AUDIO_ACK: return "audio.ack";
    case SPWS_MSG_KIND_CONTROL: return "control";
    case SPWS_MSG_KIND_CONTROL_ACK: return "control.ack";
    case SPWS_MSG_KIND_ERROR: return "error";
    case SPWS_MSG_KIND_PING: return "ping";
    case SPWS_MSG_KIND_PONG: return "pong";
    default: return "unknown";
    }
}

const char *spws_parse_error_to_string(spws_parse_error_t err)
{
    switch (err) {
    case SPWS_PARSE_OK: return "ok";
    case SPWS_PARSE_ERR_INVALID_ARG: return "invalid_arg";
    case SPWS_PARSE_ERR_INVALID_JSON: return "invalid_json";
    case SPWS_PARSE_ERR_MISSING_FIELD: return "missing_field";
    case SPWS_PARSE_ERR_INVALID_TYPE: return "invalid_type";
    case SPWS_PARSE_ERR_PAYLOAD_NOT_OBJECT: return "payload_not_object";
    case SPWS_PARSE_ERR_TOO_LARGE: return "too_large";
    default: return "unknown_error";
    }
}

static spws_msg_kind_t spws_determine_msg_kind(const char *type)
{
    if (type == NULL || type[0] == '\0') {
        return SPWS_MSG_KIND_UNKNOWN;
    }

    if (strcmp(type, SPWS_MSG_TYPE_HELLO) == 0) return SPWS_MSG_KIND_HELLO;
    if (strcmp(type, SPWS_MSG_TYPE_CHAT) == 0) return SPWS_MSG_KIND_CHAT_TX;
    if (strcmp(type, SPWS_MSG_TYPE_CHAT_CHUNK) == 0) return SPWS_MSG_KIND_CHAT_CHUNK;
    if (strcmp(type, SPWS_MSG_TYPE_CHAT_END) == 0) return SPWS_MSG_KIND_CHAT_END;
    if (strcmp(type, SPWS_MSG_TYPE_STT_RESULT) == 0) return SPWS_MSG_KIND_STT_RESULT;
    if (strcmp(type, SPWS_MSG_TYPE_AUDIO) == 0) return SPWS_MSG_KIND_AUDIO_TX;
    if (strcmp(type, SPWS_MSG_TYPE_AUDIO_ACK) == 0) return SPWS_MSG_KIND_AUDIO_ACK;
    if (strcmp(type, SPWS_MSG_TYPE_CONTROL) == 0) return SPWS_MSG_KIND_CONTROL;
    if (strcmp(type, SPWS_MSG_TYPE_CONTROL_ACK) == 0) return SPWS_MSG_KIND_CONTROL_ACK;
    if (strcmp(type, SPWS_MSG_TYPE_ERROR) == 0) return SPWS_MSG_KIND_ERROR;
    if (strcmp(type, SPWS_MSG_TYPE_PING) == 0) return SPWS_MSG_KIND_PING;
    if (strcmp(type, SPWS_MSG_TYPE_PONG) == 0) return SPWS_MSG_KIND_PONG;

    return SPWS_MSG_KIND_UNKNOWN;
}

static void spws_init_parsed_msg(spws_parsed_msg_t *msg)
{
    if (msg == NULL) return;
    memset(msg, 0, sizeof(spws_parsed_msg_t));
    msg->kind = SPWS_MSG_KIND_UNKNOWN;
    msg->is_final = false;
    msg->seq = 0;
}

spws_parse_error_t spws_parse_message(const char *json_str, spws_parsed_msg_t *out_msg)
{
    if (json_str == NULL || out_msg == NULL) {
        return SPWS_PARSE_ERR_INVALID_ARG;
    }

    spws_init_parsed_msg(out_msg);

    size_t json_len = strlen(json_str);
    if (json_len > SPWS_MAX_MESSAGE_SIZE) {
        ESP_LOGW(TAG, "JSON too large: %zu bytes", json_len);
        return SPWS_PARSE_ERR_TOO_LARGE;
    }

    cJSON *root = cJSON_Parse(json_str);
    if (root == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            ESP_LOGW(TAG, "JSON parse error near: %.50s", error_ptr);
        }
        return SPWS_PARSE_ERR_INVALID_JSON;
    }

    spws_parse_error_t result = SPWS_PARSE_OK;

    cJSON *type_field = cJSON_GetObjectItem(root, "type");
    if (type_field == NULL || !cJSON_IsString(type_field) || type_field->valuestring == NULL) {
        ESP_LOGW(TAG, "missing or invalid 'type' field");
        result = SPWS_PARSE_ERR_MISSING_FIELD;
        goto cleanup;
    }

    strncpy(out_msg->type, type_field->valuestring, sizeof(out_msg->type) - 1);
    out_msg->kind = spws_determine_msg_kind(type_field->valuestring);

    if (out_msg->kind == SPWS_MSG_KIND_UNKNOWN) {
        ESP_LOGW(TAG, "unknown message type: %s", type_field->valuestring);
    }

    cJSON *seq_field = cJSON_GetObjectItem(root, "seq");
    if (seq_field != NULL && cJSON_IsNumber(seq_field)) {
        out_msg->seq = (uint32_t)seq_field->valuedouble;
    }

    cJSON *status_field = cJSON_GetObjectItem(root, "status");
    if (status_field != NULL && cJSON_IsString(status_field) && status_field->valuestring != NULL) {
        strncpy(out_msg->status, status_field->valuestring, sizeof(out_msg->status) - 1);
    }

    cJSON *payload_field = cJSON_GetObjectItem(root, "payload");
    if (payload_field != NULL) {
        if (!cJSON_IsObject(payload_field)) {
            ESP_LOGW(TAG, "'payload' is not an object");
            result = SPWS_PARSE_ERR_PAYLOAD_NOT_OBJECT;
            goto cleanup;
        }

        cJSON *turn_id_field = cJSON_GetObjectItem(payload_field, "turn_id");
        if (turn_id_field != NULL && cJSON_IsString(turn_id_field) && turn_id_field->valuestring != NULL) {
            strncpy(out_msg->turn_id, turn_id_field->valuestring, sizeof(out_msg->turn_id) - 1);
        }

        cJSON *session_id_field = cJSON_GetObjectItem(payload_field, "session_id");
        if (session_id_field != NULL && cJSON_IsString(session_id_field) && session_id_field->valuestring != NULL) {
            strncpy(out_msg->session_id, session_id_field->valuestring, sizeof(out_msg->session_id) - 1);
        }

        cJSON *conv_id_field = cJSON_GetObjectItem(payload_field, "conv_id");
        if (conv_id_field != NULL && cJSON_IsString(conv_id_field) && conv_id_field->valuestring != NULL) {
            strncpy(out_msg->conv_id, conv_id_field->valuestring, sizeof(out_msg->conv_id) - 1);
        }

        cJSON *is_final_field = cJSON_GetObjectItem(payload_field, "is_final");
        if (is_final_field != NULL && cJSON_IsBool(is_final_field)) {
            out_msg->is_final = cJSON_IsTrue(is_final_field);
        }

        switch (out_msg->kind) {
        case SPWS_MSG_KIND_CHAT_CHUNK: {
            cJSON *content_field = cJSON_GetObjectItem(payload_field, "content");
            cJSON *text_field = cJSON_GetObjectItem(payload_field, "text");
            
            const char *content_str = NULL;
            if (content_field != NULL && cJSON_IsString(content_field) && content_field->valuestring != NULL) {
                content_str = content_field->valuestring;
            } else if (text_field != NULL && cJSON_IsString(text_field) && text_field->valuestring != NULL) {
                content_str = text_field->valuestring;
            }
            
            if (content_str != NULL) {
                strncpy(out_msg->payload.chat_chunk.content, content_str, 
                        sizeof(out_msg->payload.chat_chunk.content) - 1);
            }
            break;
        }

        case SPWS_MSG_KIND_STT_RESULT: {
            cJSON *text_field = cJSON_GetObjectItem(payload_field, "text");
            if (text_field != NULL && cJSON_IsString(text_field) && text_field->valuestring != NULL) {
                strncpy(out_msg->payload.stt_result.text, text_field->valuestring,
                        sizeof(out_msg->payload.stt_result.text) - 1);
            }
            break;
        }

        case SPWS_MSG_KIND_ERROR: {
            cJSON *code_field = cJSON_GetObjectItem(payload_field, "code");
            if (code_field != NULL && cJSON_IsString(code_field) && code_field->valuestring != NULL) {
                strncpy(out_msg->payload.error.code, code_field->valuestring,
                        sizeof(out_msg->payload.error.code) - 1);
            }

            cJSON *detail_field = cJSON_GetObjectItem(payload_field, "detail");
            if (detail_field != NULL && cJSON_IsString(detail_field) && detail_field->valuestring != NULL) {
                strncpy(out_msg->payload.error.detail, detail_field->valuestring,
                        sizeof(out_msg->payload.error.detail) - 1);
            }
            break;
        }

        case SPWS_MSG_KIND_PING:
        case SPWS_MSG_KIND_PONG: {
            cJSON *nonce_field = cJSON_GetObjectItem(payload_field, "nonce");
            if (nonce_field != NULL && cJSON_IsString(nonce_field) && nonce_field->valuestring != NULL) {
                strncpy(out_msg->payload.ping_pong.nonce, nonce_field->valuestring,
                        sizeof(out_msg->payload.ping_pong.nonce) - 1);
            }
            break;
        }

        default:
            break;
        }
    }

cleanup:
    cJSON_Delete(root);
    return result;
}

static uint64_t s_timestamp_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static char s_seq_buffer[32];
static uint32_t s_next_seq = 1;

static const char *s_generate_msg_id(const char *prefix, uint32_t seq)
{
    snprintf(s_seq_buffer, sizeof(s_seq_buffer), "%s-%u", prefix, seq);
    return s_seq_buffer;
}

int spws_build_hello(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *device_id,
    const char *client_id,
    const char *protocol_version,
    const char *token
)
{
    if (buffer == NULL || buffer_size == 0) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddStringToObject(root, "type", SPWS_MSG_TYPE_HELLO);
    cJSON_AddStringToObject(root, "id", s_generate_msg_id("c", seq));
    cJSON_AddNumberToObject(root, "ts", s_timestamp_ms());
    cJSON_AddNumberToObject(root, "seq", seq);

    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    if (device_id != NULL && device_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "device_id", device_id);
    }
    if (client_id != NULL && client_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "client_id", client_id);
    }
    if (protocol_version != NULL && protocol_version[0] != '\0') {
        cJSON_AddStringToObject(payload, "protocol_version", protocol_version);
    }

    if (token != NULL && token[0] != '\0') {
        cJSON_AddStringToObject(payload, "token", token);
    }

    cJSON_AddItemToObject(root, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        return -1;
    }

    size_t json_len = strlen(json_str);
    if (json_len >= buffer_size) {
        free(json_str);
        return -1;
    }

    memcpy(buffer, json_str, json_len + 1);
    free(json_str);

    return (int)json_len;
}

int spws_build_chat(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *message,
    const char *turn_id
)
{
    if (buffer == NULL || buffer_size == 0 || message == NULL) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddStringToObject(root, "type", SPWS_MSG_TYPE_CHAT);
    cJSON_AddStringToObject(root, "id", s_generate_msg_id("c", seq));
    cJSON_AddNumberToObject(root, "ts", s_timestamp_ms());
    cJSON_AddNumberToObject(root, "seq", seq);

    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    cJSON_AddStringToObject(payload, "message", message);

    if (turn_id != NULL && turn_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "turn_id", turn_id);
    }

    cJSON_AddItemToObject(root, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        return -1;
    }

    size_t json_len = strlen(json_str);
    if (json_len >= buffer_size) {
        free(json_str);
        return -1;
    }

    memcpy(buffer, json_str, json_len + 1);
    free(json_str);

    ESP_LOGD(TAG, "built chat msg (len=%zu)", json_len);
    return (int)json_len;
}

int spws_build_audio(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const uint8_t *audio_data, size_t audio_len,
    const char *session_id,
    bool is_final
)
{
    if (buffer == NULL || buffer_size == 0 || audio_data == NULL || audio_len == 0) {
        return -1;
    }

    size_t encoded_size = ((audio_len + 2) / 3) * 4 + 1;
    char *base64_data = (char *)malloc(encoded_size);
    if (base64_data == NULL) {
        ESP_LOGE(TAG, "malloc failed for base64");
        return -1;
    }

    int ret = 0;
    cJSON *root = NULL;

    const char *base64_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t output_idx = 0;
    size_t i = 0;

    while (i < audio_len) {
        size_t start_i = i;

        uint32_t octet_a = (i < audio_len) ? audio_data[i++] : 0;
        uint32_t octet_b = (i < audio_len) ? audio_data[i++] : 0;
        uint32_t octet_c = (i < audio_len) ? audio_data[i++] : 0;

        uint32_t triple = (octet_a << 16) | (octet_b << 8) | octet_c;
        size_t bytes_in_group = audio_len - start_i;

        base64_data[output_idx++] = base64_chars[(triple >> 18) & 0x3F];
        base64_data[output_idx++] = base64_chars[(triple >> 12) & 0x3F];

        if (bytes_in_group >= 2) {
            base64_data[output_idx++] = base64_chars[(triple >> 6) & 0x3F];
        } else {
            base64_data[output_idx++] = '=';
        }

        if (bytes_in_group >= 3) {
            base64_data[output_idx++] = base64_chars[triple & 0x3F];
        } else {
            base64_data[output_idx++] = '=';
        }
    }
    base64_data[output_idx] = '\0';

    root = cJSON_CreateObject();
    if (root == NULL) {
        ESP_LOGE(TAG, "cJSON create failed");
        ret = -1;
        goto cleanup;
    }

    cJSON_AddStringToObject(root, "type", SPWS_MSG_TYPE_AUDIO);
    cJSON_AddStringToObject(root, "id", s_generate_msg_id("c", seq));
    cJSON_AddNumberToObject(root, "ts", s_timestamp_ms());
    cJSON_AddNumberToObject(root, "seq", seq);

    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        ret = -1;
        goto cleanup;
    }

    cJSON_AddStringToObject(payload, "data", base64_data);
    
    if (session_id != NULL && session_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "session_id", session_id);
    }

    if (is_final) {
        cJSON_AddBoolToObject(payload, "is_final", true);
    }

    cJSON_AddItemToObject(root, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str == NULL) {
        ret = -1;
        goto cleanup;
    }

    size_t json_len = strlen(json_str);
    if (json_len >= buffer_size) {
        ESP_LOGE(TAG, "audio msg too large: %zu >= %zu", json_len, buffer_size);
        free(json_str);
        ret = -1;
        goto cleanup;
    }

    memcpy(buffer, json_str, json_len + 1);
    free(json_str);

    ESP_LOGD(TAG, "built audio msg (len=%zu, base64=%zu)", json_len, output_idx);
    ret = (int)json_len;

cleanup:
    if (root != NULL) {
        cJSON_Delete(root);
    }
    free(base64_data);
    return ret;
}

int spws_build_ping(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *nonce
)
{
    if (buffer == NULL || buffer_size == 0) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddStringToObject(root, "type", SPWS_MSG_TYPE_PING);
    cJSON_AddStringToObject(root, "id", s_generate_msg_id("c", seq));
    cJSON_AddNumberToObject(root, "ts", s_timestamp_ms());
    cJSON_AddNumberToObject(root, "seq", seq);

    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    if (nonce != NULL && nonce[0] != '\0') {
        cJSON_AddStringToObject(payload, "nonce", nonce);
    }

    cJSON_AddItemToObject(root, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        return -1;
    }

    size_t json_len = strlen(json_str);
    if (json_len >= buffer_size) {
        free(json_str);
        return -1;
    }

    memcpy(buffer, json_str, json_len + 1);
    free(json_str);

    return (int)json_len;
}

int spws_build_pong(
    char *buffer, size_t buffer_size,
    uint32_t seq,
    const char *nonce
)
{
    if (buffer == NULL || buffer_size == 0) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddStringToObject(root, "type", SPWS_MSG_TYPE_PONG);
    cJSON_AddStringToObject(root, "id", s_generate_msg_id("c", seq));
    cJSON_AddNumberToObject(root, "ts", s_timestamp_ms());
    cJSON_AddNumberToObject(root, "seq", seq);

    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    if (nonce != NULL && nonce[0] != '\0') {
        cJSON_AddStringToObject(payload, "nonce", nonce);
    }

    cJSON_AddItemToObject(root, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (json_str == NULL) {
        return -1;
    }

    size_t json_len = strlen(json_str);
    if (json_len >= buffer_size) {
        free(json_str);
        return -1;
    }

    memcpy(buffer, json_str, json_len + 1);
    free(json_str);

    return (int)json_len;
}

int spws_build_tx_message(
    char *buffer, size_t buffer_size,
    const spws_tx_msg_t *msg
)
{
    if (buffer == NULL || buffer_size == 0 || msg == NULL) {
        return -1;
    }

    switch (msg->kind) {
    case SPWS_TX_MSG_KIND_CHAT:
        return spws_build_chat(
            buffer, buffer_size,
            msg->seq,
            msg->payload.chat.message,
            msg->turn_id[0] != '\0' ? msg->turn_id : NULL
        );

    case SPWS_TX_MSG_KIND_AUDIO:
        return spws_build_audio(
            buffer, buffer_size,
            msg->seq,
            msg->payload.audio.data,
            msg->payload.audio.data_len,
            msg->session_id[0] != '\0' ? msg->session_id : NULL,
            msg->payload.audio.is_final
        );

    case SPWS_TX_MSG_KIND_PING:
        return spws_build_ping(
            buffer, buffer_size,
            msg->seq,
            msg->payload.ping.nonce != NULL ? msg->payload.ping.nonce : NULL
        );

    default:
        ESP_LOGW(TAG, "unknown tx msg kind: %d", (int)msg->kind);
        return -1;
    }
}
