# ESP32-S3 固件协议适配指南

## 一、协议差异总结

### 1.1 发送消息格式差异

| 功能 | 现有固件 (旧协议) | 服务器期望 (SPWS/1.0) |
|------|------------------|---------------------|
| 聊天消息 | `type: "text"`, `payload.text` | `type: "chat"`, `payload.message` |
| 音频发送 | 二进制帧格式 | `type: "audio"`, JSON base64 |
| 认证方式 | `auth.token` (固定 token) | JWT token (从 API 获取) |

### 1.2 接收消息格式差异

| 功能 | 现有固件 (旧协议) | 服务器期望 (SPWS/1.0) |
|------|------------------|---------------------|
| LLM 流式输出 | `type: "llm"`, `status: partial/final` | `type: "chat.chunk"` / `type: "chat.end"` |
| STT 结果 | `type: "stt"`, `status: partial/final` | `type: "stt.result"` |

### 1.3 认证流程差异

**旧流程：**
```
WebSocket 连接 -> 发送 hello 消息 (带固定 token) -> 开始通信
```

**新流程 (SPWS/1.0)：**
```
1. HTTP POST /api/device/auth (device_id + device_secret)
   -> 返回 JWT token (expires_in: 86400秒)
2. WebSocket 连接 (URL 带 ?token=JWT 或 hello 消息带 token)
   -> 开始通信
```

---

## 二、新文件清单

以下文件需要添加到项目的 `main/` 目录：

### 2.1 app_settings.h (替换或扩展)
- 添加新字段：`device_id`, `device_secret`, `jwt_token`, `jwt_expires_at`, `api_base_url`
- 添加新的 getter/setter 函数声明

### 2.2 app_settings_ext.c (新增)
- 新字段的验证函数
- 新的 getter/setter 实现
- `has_device_credentials()`, `has_valid_jwt_token()` 辅助函数

### 2.3 app_device_auth.h (新增)
- 设备认证模块头文件
- 定义认证结果枚举
- 声明认证 API 函数

### 2.4 app_device_auth.c (新增)
- HTTP POST /api/device/auth 调用实现
- JSON 请求/响应解析
- JWT token 保存到设置

### 2.5 sp_protocol_defs.h (替换或扩展)
- 添加新消息类型定义：
  - `SP_WS_TYPE_CHAT` = "chat"
  - `SP_WS_TYPE_CHAT_CHUNK` = "chat.chunk"
  - `SP_WS_TYPE_CHAT_END` = "chat.end"
  - `SP_WS_TYPE_STT_RESULT` = "stt.result"
  - `SP_WS_TYPE_AUDIO` = "audio"
  - `SP_WS_TYPE_AUDIO_ACK` = "audio.ack"
  - `SP_WS_TYPE_CONTROL` = "control"
  - `SP_WS_TYPE_CONTROL_ACK` = "control.ack"

### 2.6 app_ws_client.h (替换或扩展)
- 添加新的事件类型
- 添加 `app_ws_client_send_chat()` 函数
- 添加 `app_ws_client_send_audio_json()` 函数
- 添加 JWT 认证相关函数

### 2.7 Kconfig.projbuild (替换或扩展)
- 添加新配置项：
  - `CONFIG_SMART_PANEL_API_BASE_URL`
  - `CONFIG_SMART_PANEL_DEVICE_ID`
  - `CONFIG_SMART_PANEL_DEVICE_SECRET`
  - `CONFIG_SMART_PANEL_WS_AUTH_MODE`
  - `CONFIG_SMART_PANEL_WS_USE_CHAT_TYPE`
  - `CONFIG_SMART_PANEL_WS_USE_STT_RESULT_TYPE`
  - `CONFIG_SMART_PANEL_WS_USE_CHAT_CHUNK_TYPE`
  - `CONFIG_SMART_PANEL_WS_AUDIO_USE_JSON`
  - `CONFIG_SMART_PANEL_TTS_ENABLED`

---

## 三、需要修改的现有文件

### 3.1 app_settings.c (现有文件)

**修改点：**

1. **在 `app_settings_data_t` 结构体中添加新字段**：
```c
typedef struct {
    // ... 现有字段 ...
    
    // 新增字段
    char device_id[APP_SETTINGS_DEVICE_ID_MAX];
    char device_secret[APP_SETTINGS_DEVICE_SECRET_MAX];
    char jwt_token[APP_SETTINGS_JWT_TOKEN_MAX];
    int64_t jwt_expires_at;
    char api_base_url[APP_SETTINGS_API_BASE_URL_MAX];
} app_settings_data_t;
```

2. **添加新的验证函数**（在文件开头的静态函数区域）：
```c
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
```

3. **在 `app_settings_sanitize()` 函数中添加新字段清理**：
```c
static void app_settings_sanitize(void)
{
    // ... 现有代码 ...
    
    s_settings.device_id[sizeof(s_settings.device_id) - 1U] = '\0';
    s_settings.device_secret[sizeof(s_settings.device_secret) - 1U] = '\0';
    s_settings.jwt_token[sizeof(s_settings.jwt_token) - 1U] = '\0';
    s_settings.api_base_url[sizeof(s_settings.api_base_url) - 1U] = '\0';
    
    // ... 现有代码 ...
}
```

4. **在 `app_settings_load_defaults()` 函数中添加默认值**：
```c
static void app_settings_load_defaults(void)
{
    memset(&s_settings, 0, sizeof(s_settings));
    
    // ... 现有默认值 ...
    
    // 新增：从 Kconfig 加载默认值
#ifdef CONFIG_SMART_PANEL_API_BASE_URL
    if (CONFIG_SMART_PANEL_API_BASE_URL[0] != '\0') {
        memcpy(s_settings.api_base_url, CONFIG_SMART_PANEL_API_BASE_URL,
               strlen(CONFIG_SMART_PANEL_API_BASE_URL) + 1U);
    }
#endif
#ifdef CONFIG_SMART_PANEL_DEVICE_ID
    if (CONFIG_SMART_PANEL_DEVICE_ID[0] != '\0') {
        memcpy(s_settings.device_id, CONFIG_SMART_PANEL_DEVICE_ID,
               strlen(CONFIG_SMART_PANEL_DEVICE_ID) + 1U);
    }
#endif
#ifdef CONFIG_SMART_PANEL_DEVICE_SECRET
    if (CONFIG_SMART_PANEL_DEVICE_SECRET[0] != '\0') {
        memcpy(s_settings.device_secret, CONFIG_SMART_PANEL_DEVICE_SECRET,
               strlen(CONFIG_SMART_PANEL_DEVICE_SECRET) + 1U);
    }
#endif
}
```

5. **在文件末尾添加新的 getter/setter 函数**：
```c
const char *app_settings_get_device_id(void)
{
    return s_settings.device_id;
}

const char *app_settings_get_device_secret(void)
{
    return s_settings.device_secret;
}

const char *app_settings_get_jwt_token(void)
{
    return s_settings.jwt_token;
}

int64_t app_settings_get_jwt_expires_at(void)
{
    return s_settings.jwt_expires_at;
}

const char *app_settings_get_api_base_url(void)
{
    return s_settings.api_base_url;
}

esp_err_t app_settings_set_device_id(const char *device_id)
{
    if (!app_device_id_is_valid(device_id)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(s_settings.device_id, 0, sizeof(s_settings.device_id));
    memcpy(s_settings.device_id, device_id, strlen(device_id) + 1U);
    return app_settings_save_internal();
}

esp_err_t app_settings_set_device_secret(const char *device_secret)
{
    if (!app_device_secret_is_valid(device_secret)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(s_settings.device_secret, 0, sizeof(s_settings.device_secret));
    memcpy(s_settings.device_secret, device_secret, strlen(device_secret) + 1U);
    return app_settings_save_internal();
}

esp_err_t app_settings_set_jwt_token(const char *jwt_token, int64_t expires_at)
{
    if (jwt_token != NULL && !app_jwt_token_is_valid(jwt_token)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (jwt_token != NULL) {
        memset(s_settings.jwt_token, 0, sizeof(s_settings.jwt_token));
        memcpy(s_settings.jwt_token, jwt_token, strlen(jwt_token) + 1U);
    } else {
        memset(s_settings.jwt_token, 0, sizeof(s_settings.jwt_token));
    }
    s_settings.jwt_expires_at = expires_at;
    return app_settings_save_internal();
}

esp_err_t app_settings_set_api_base_url(const char *api_base_url)
{
    if (!app_api_base_url_is_valid(api_base_url)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(s_settings.api_base_url, 0, sizeof(s_settings.api_base_url));
    memcpy(s_settings.api_base_url, api_base_url, strlen(api_base_url) + 1U);
    return app_settings_save_internal();
}

esp_err_t app_settings_clear_jwt_token(void)
{
    return app_settings_set_jwt_token(NULL, 0);
}

bool app_settings_has_device_credentials(void)
{
    return s_settings.device_id[0] != '\0' && s_settings.device_secret[0] != '\0';
}

bool app_settings_has_valid_jwt_token(void)
{
    if (s_settings.jwt_token[0] == '\0') {
        return false;
    }
    time_t now = time(NULL);
    if (s_settings.jwt_expires_at > 0 && (int64_t)now >= s_settings.jwt_expires_at) {
        return false;
    }
    return true;
}
```

### 3.2 app_ws_client.c (现有文件)

**修改点：**

#### 3.2.1 添加新的静态变量（在文件开头的静态变量区域）

```c
static app_ws_client_auth_mode_t s_auth_mode = APP_WS_CLIENT_AUTH_MODE_JWT_URL;
static char s_jwt_token[512] = {0};
```

#### 3.2.2 修改变量初始化（在 `app_ws_client_start()` 开头）

```c
// 从设置加载 JWT token
const char *settings_token = app_settings_get_jwt_token();
if (settings_token != NULL && settings_token[0] != '\0') {
    strncpy(s_jwt_token, settings_token, sizeof(s_jwt_token) - 1);
}
```

#### 3.2.3 修改 `app_ws_client_send_text()` 函数

**原有实现：**
```c
esp_err_t app_ws_client_send_text(const char *text, const char *turn_id)
{
    cJSON *payload = NULL;
    
    payload = cJSON_CreateObject();
    // ...
    cJSON_AddStringToObject(payload, "text", text);
    if (turn_id != NULL && turn_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "turn_id", turn_id);
    }
    return ws_send_envelope(SP_WS_TYPE_TEXT, payload, true);
}
```

**修改为：**
```c
esp_err_t app_ws_client_send_text(const char *text, const char *turn_id)
{
#ifdef CONFIG_SMART_PANEL_WS_USE_CHAT_TYPE
    return app_ws_client_send_chat(text, turn_id);
#else
    cJSON *payload = NULL;
    
    payload = cJSON_CreateObject();
    ESP_RETURN_ON_FALSE(payload != NULL, ESP_ERR_NO_MEM, TAG, "payload alloc failed");
    cJSON_AddStringToObject(payload, "text", text);
    if (turn_id != NULL && turn_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "turn_id", turn_id);
    }
    return ws_send_envelope(SP_WS_TYPE_TEXT, payload, true);
#endif
}

esp_err_t app_ws_client_send_chat(const char *message, const char *turn_id)
{
    cJSON *payload = NULL;
    
    payload = cJSON_CreateObject();
    ESP_RETURN_ON_FALSE(payload != NULL, ESP_ERR_NO_MEM, TAG, "payload alloc failed");
    
    cJSON_AddStringToObject(payload, "message", message);
    if (turn_id != NULL && turn_id[0] != '\0') {
        cJSON_AddStringToObject(payload, "turn_id", turn_id);
    }
    
    return ws_send_envelope(SP_WS_TYPE_CHAT, payload, true);
}
```

#### 3.2.4 修改 `ws_parse_json()` 函数

**找到 `else if (strcmp(type, SP_WS_TYPE_STT) == 0 || strcmp(type, SP_WS_TYPE_LLM) == 0)` 这段代码，在其之前添加：**

```c
#ifdef CONFIG_SMART_PANEL_WS_USE_STT_RESULT_TYPE
    else if (strcmp(type, SP_WS_TYPE_STT_RESULT) == 0)
    {
        // 映射 stt.result -> APP_WS_CLIENT_JSON_STT
        const cJSON *text = cJSON_GetObjectItem(body, "text");
        const cJSON *stream_id = cJSON_GetObjectItem(body, "stream_id");
        const cJSON *is_final = cJSON_GetObjectItem(body, "is_final");
        const cJSON *turn_id = cJSON_GetObjectItem(body, "turn_id");
        const cJSON *status = cJSON_GetObjectItem(body, "status");
        
        const char *turn_id_str = cJSON_IsString(turn_id) ? turn_id->valuestring : "";
        const char *text_str = cJSON_IsString(text) ? text->valuestring : "";
        bool final_flag = false;
        
        if (cJSON_IsBool(is_final) && cJSON_IsTrue(is_final)) {
            final_flag = true;
        }
        if (cJSON_IsString(status) && strcmp(status->valuestring, "final") == 0) {
            final_flag = true;
        }
        
        if (text_str[0] != '\0' || final_flag) {
            ws_log_json_event(SP_WS_TYPE_STT,
                              cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                              turn_id_str,
                              final_flag,
                              text_str[0] != '\0' ? text_str : (final_flag ? "<final>" : ""));
            ws_push_event(APP_WS_CLIENT_EVT_JSON,
                          APP_WS_CLIENT_JSON_STT,
                          text_str,
                          final_flag,
                          cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                          0,
                          NULL,
                          false,
                          NULL,
                          0,
                          turn_id_str);
        }
    }
#endif

#ifdef CONFIG_SMART_PANEL_WS_USE_CHAT_CHUNK_TYPE
    else if (strcmp(type, SP_WS_TYPE_CHAT_CHUNK) == 0)
    {
        // 映射 chat.chunk -> APP_WS_CLIENT_JSON_LLM (partial)
        const cJSON *content = cJSON_GetObjectItem(body, "content");
        const cJSON *text = cJSON_GetObjectItem(body, "text");
        const cJSON *stream_id = cJSON_GetObjectItem(body, "stream_id");
        const cJSON *turn_id = cJSON_GetObjectItem(body, "turn_id");
        
        const char *turn_id_str = cJSON_IsString(turn_id) ? turn_id->valuestring : "";
        const char *text_str = "";
        
        if (cJSON_IsString(content)) {
            text_str = content->valuestring;
        } else if (cJSON_IsString(text)) {
            text_str = text->valuestring;
        }
        
        if (text_str[0] != '\0') {
            ws_log_json_event(SP_WS_TYPE_LLM,
                              cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                              turn_id_str,
                              false,
                              text_str);
            ws_push_event(APP_WS_CLIENT_EVT_JSON,
                          APP_WS_CLIENT_JSON_LLM,
                          text_str,
                          false,
                          cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                          0,
                          NULL,
                          false,
                          NULL,
                          0,
                          turn_id_str);
        }
    }
    else if (strcmp(type, SP_WS_TYPE_CHAT_END) == 0)
    {
        // 映射 chat.end -> APP_WS_CLIENT_JSON_LLM (final)
        const cJSON *content = cJSON_GetObjectItem(body, "content");
        const cJSON *text = cJSON_GetObjectItem(body, "text");
        const cJSON *stream_id = cJSON_GetObjectItem(body, "stream_id");
        const cJSON *turn_id = cJSON_GetObjectItem(body, "turn_id");
        
        const char *turn_id_str = cJSON_IsString(turn_id) ? turn_id->valuestring : "";
        const char *text_str = "";
        
        if (cJSON_IsString(content)) {
            text_str = content->valuestring;
        } else if (cJSON_IsString(text)) {
            text_str = text->valuestring;
        }
        
        ws_log_json_event(SP_WS_TYPE_LLM,
                          cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                          turn_id_str,
                          true,
                          text_str[0] != '\0' ? text_str : "<final>");
        ws_push_event(APP_WS_CLIENT_EVT_JSON,
                      APP_WS_CLIENT_JSON_LLM,
                      text_str,
                      true,
                      cJSON_IsNumber(stream_id) ? (uint32_t)stream_id->valuedouble : 0,
                      0,
                      NULL,
                      false,
                      NULL,
                      0,
                      turn_id_str);
    }
#endif
```

#### 3.2.5 修改 `ws_send_hello()` 函数添加 JWT 认证

**找到 `ws_send_hello()` 函数，在返回之前添加：**

```c
static esp_err_t ws_send_hello(void)
{
    cJSON *payload = NULL;
    cJSON *audio = NULL;
    cJSON *caps = NULL;
    cJSON *auth = NULL;
    const char *audio_codec = WS_AUDIO_USE_OPUS ? SP_WS_AUDIO_CODEC_OPUS : SP_WS_AUDIO_CODEC_PCM;

    payload = cJSON_CreateObject();
    ESP_RETURN_ON_FALSE(payload != NULL, ESP_ERR_NO_MEM, TAG, "payload alloc failed");

    cJSON_AddStringToObject(payload, "device_id", s_device_id);
    cJSON_AddStringToObject(payload, "client_id", s_client_id);
    cJSON_AddStringToObject(payload, "fw_version", "SoulPop");
    cJSON_AddStringToObject(payload, "protocol_version", ws_protocol_version());

    // ... 现有代码 ...

    // 修改：添加 JWT token 支持
    if (s_jwt_token[0] != '\0') {
        auth = cJSON_CreateObject();
        if (auth != NULL) {
            cJSON_AddStringToObject(auth, "token", s_jwt_token);
            cJSON_AddItemToObject(payload, "auth", auth);
        }
    } else if (WS_ACCESS_TOKEN[0] != '\0') {
        auth = cJSON_CreateObject();
        if (auth != NULL) {
            cJSON_AddStringToObject(auth, "token", WS_ACCESS_TOKEN);
            cJSON_AddItemToObject(payload, "auth", auth);
        }
    }

    return ws_send_envelope(SP_WS_TYPE_HELLO, payload, true);
}
```

#### 3.2.6 添加新的公共函数

**在文件末尾添加：**

```c
void app_ws_client_set_auth_mode(app_ws_client_auth_mode_t mode)
{
    s_auth_mode = mode;
}

void app_ws_client_set_jwt_token(const char *token)
{
    if (token != NULL) {
        strncpy(s_jwt_token, token, sizeof(s_jwt_token) - 1);
        s_jwt_token[sizeof(s_jwt_token) - 1] = '\0';
    } else {
        s_jwt_token[0] = '\0';
    }
}

const char *app_ws_client_get_jwt_token(void)
{
    return s_jwt_token;
}
```

### 3.3 main/CMakeLists.txt (现有文件)

**修改点：添加新的源文件到编译列表**

找到类似这样的代码：
```cmake
idf_component_register(
    SRCS "main.c"
         "app_settings.c"
         "app_ws_client.c"
         # ... 其他文件
    INCLUDE_DIRS "."
    # ...
)
```

**修改为：**
```cmake
idf_component_register(
    SRCS "main.c"
         "app_settings.c"
         "app_settings_ext.c"
         "app_device_auth.c"
         "app_ws_client.c"
         # ... 其他文件
    INCLUDE_DIRS "."
    # ...
)
```

---

## 四、集成步骤

### 4.1 第一步：添加新文件

将以下文件复制到 `main/` 目录：
1. `app_device_auth.h`
2. `app_device_auth.c`
3. `app_settings_ext.c`（可选，或直接修改 `app_settings.c`）

### 4.2 第二步：修改现有文件

按照第三节的说明修改以下文件：
1. `app_settings.h` - 添加新字段和函数声明
2. `app_settings.c` - 添加新字段的实现
3. `sp_protocol_defs.h` - 添加新消息类型
4. `app_ws_client.h` - 添加新函数声明
5. `app_ws_client.c` - 实现协议适配
6. `Kconfig.projbuild` - 添加新配置项
7. `main/CMakeLists.txt` - 添加新源文件

### 4.3 第三步：配置项目

运行 `idf.py menuconfig` 并配置以下选项：

```
AI Talk Configuration  --->
    [*] Use 'chat' message type instead of 'text'
    [*] Recognize 'stt.result' message type
    [*] Recognize 'chat.chunk' and 'chat.end' message types
    [*] Send audio as JSON base64 instead of binary
    [ ] Enable TTS playback (禁用，当前服务器无 TTS)
    SoulPop API Base URL: http://your-server-ip:8000
    SoulPop Device ID: your-device-id
    SoulPop Device Secret: your-device-secret
    WS Authentication Mode (1)
    SoulPop WS URL: ws://your-server-ip:8000/ws
```

### 4.4 第四步：添加认证调用

在 `main.c` 或 `ai_talk_service.c` 中，在启动 WebSocket 之前添加认证调用：

```c
#include "app_device_auth.h"

// 在连接 WebSocket 之前调用
static void ensure_authenticated(void)
{
    app_device_auth_result_t result = app_device_auth_ensure_valid_token();
    if (result != APP_DEVICE_AUTH_OK) {
        ESP_LOGE(TAG, "authentication failed: %s", 
                 app_device_auth_result_to_string(result));
        return;
    }
    
    // 将 JWT token 传递给 WebSocket 客户端
    const char *token = app_settings_get_jwt_token();
    app_ws_client_set_jwt_token(token);
    
    ESP_LOGI(TAG, "authenticated successfully");
}
```

---

## 五、测试验证

### 5.1 认证测试

1. 配置正确的 `device_id` 和 `device_secret`
2. 配置正确的 `api_base_url`
3. 运行设备，观察日志：
   ```
   I (xxx) app_device_auth: authenticating with: http://server:8000/api/device/auth
   I (xxx) app_device_auth: authentication successful, token expires in 86400 seconds
   ```

### 5.2 协议测试

1. 按下录音按钮
2. 观察发送的消息格式：
   - 应该是 `type: "chat"` 而不是 `type: "text"`
   - 应该是 `payload.message` 而不是 `payload.text`

3. 观察接收的消息格式：
   - 服务器发送 `type: "chat.chunk"` -> 应该触发 `APP_WS_CLIENT_JSON_LLM`
   - 服务器发送 `type: "chat.end"` -> 应该触发 `APP_WS_CLIENT_JSON_LLM` (final)
   - 服务器发送 `type: "stt.result"` -> 应该触发 `APP_WS_CLIENT_JSON_STT`

---

## 六、文件位置参考

工作目录中已创建的文件：
- `D:\kaifaban\0.xiangmu\03kaifaban\app_settings.h`
- `D:\kaifaban\0.xiangmu\03kaifaban\app_settings_ext.c`
- `D:\kaifaban\0.xiangmu\03kaifaban\app_device_auth.h`
- `D:\kaifaban\0.xiangmu\03kaifaban\app_device_auth.c`
- `D:\kaifaban\0.xiangmu\03kaifaban\sp_protocol_defs.h`
- `D:\kaifaban\0.xiangmu\03kaifaban\app_ws_client.h`
- `D:\kaifaban\0.xiangmu\03kaifaban\Kconfig.projbuild`

示例代码位置：
- `D:\kaifaban\示例代码\02banzi\main\`

---

## 七、注意事项

1. **TTS 功能**：当前服务器实现没有 TTS，所以 `CONFIG_SMART_PANEL_TTS_ENABLED` 应该设置为 `n`
2. **音频格式**：服务器期望 JSON base64 格式的音频，需要修改 `app_ws_client_send_audio_frame` 或使用新的 `app_ws_client_send_audio_json` 函数
3. **JWT 过期**：JWT token 有效期为 86400 秒（24小时），需要在过期前重新认证
4. **安全**：`device_secret` 是敏感信息，不要硬编码在代码中，建议通过配置或安全存储方式管理
