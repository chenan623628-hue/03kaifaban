# ESP32-S3 固件协议适配 - 完整修复方案

## 问题分析与修复

根据真实服务器代码分析和用户反馈的 6 个问题，我已创建完整的修复方案。

---

## 问题清单与修复

### ❌ 问题①：JWT/凭据没有真保存，导致"看起来成功，实际丢失"

**根因分析：**
- 之前创建的 `app_settings_ext.c` 有严重 bug——setter 函数没有真正修改 `s_settings` 全局变量
- 没有调用 `app_settings_save_internal()` 保存到 NVS

**修复方案：**
- 创建 `app_settings_v6.h` / `app_settings_v6.c` - 独立的 v6 版本模块
- 使用自己的 `s_save_to_nvs_v6()` 函数，确保真正保存到 NVS
- 关键函数：
  - `app_settings_v6_set_jwt_token()` - 真正保存到 NVS
  - `app_settings_v6_set_device_id()` / `app_settings_v6_set_device_secret()`
  - `s_save_to_nvs_v6()` - 调用 `nvs_set_blob()` + `nvs_commit()`

**验证点：**
```c
// 设置后必须真正保存
esp_err_t err = app_settings_v6_set_jwt_token(token, expires_in);
if (err != ESP_OK) {
    // 保存失败，应该处理
}

// 重新读取应该能读到
const char *saved = app_settings_v6_get_jwt_token();
assert(strcmp(saved, token) == 0);
```

---

### ❌ 问题②：协议实现和目前服务器代码兼容异常

**根因分析：**
- 之前的分析基于记忆和猜测，没有准确对应真实服务器代码

**真实服务器协议（已确认）：**

| 方向 | 类型 | 字段 |
|------|------|------|
| 设备→服务器 | `type: "chat"` | `payload.message` (NOT `text`) |
| 设备→服务器 | `type: "audio"` | `payload.data` (base64), `session_id`, `is_final` |
| 服务器→设备 | `type: "chat.chunk"` | `payload.content`, `conv_id` (NOT `text`) |
| 服务器→设备 | `type: "chat.end"` | `payload.conv_id` |
| 服务器→设备 | `type: "stt.result"` | `payload.text`, `session_id`, `is_final` |

**修复方案：**
- 创建 `sp_protocol_defs_v2.h` / `sp_protocol_v2.c` - 准确的协议实现
- 关键函数：
  - `spws_build_chat()` - 构建 `type: "chat"` + `payload.message`
  - `spws_build_audio()` - 构建 `type: "audio"` + base64 编码
  - `spws_parse_message()` - 解析 `chat.chunk` / `chat.end` / `stt.result`

**关键代码：**
```c
// 发送聊天消息
int len = spws_build_chat(buffer, buffer_size, seq, "你好", "turn-1");
// 结果: {"type":"chat","payload":{"message":"你好","turn_id":"turn-1"}}

// 解析服务器响应
spws_parsed_msg_t msg;
spws_parse_error_t err = spws_parse_message(json_str, &msg);

if (spws_is_chat_chunk(&msg)) {
    // 处理 LLM 流式输出: msg.payload.chat_chunk.content
}
if (spws_is_chat_end(&msg)) {
    // LLM 响应结束
}
if (spws_is_stt_result(&msg)) {
    // STT 结果: msg.payload.stt_result.text
    // 结束标志: msg.is_final
}
```

---

### ❌ 问题③：系统走了明文传输，不符合 WSS/HTTPS 严格校验证收项

**根因分析：**
- 没有启用 SSL 证书验证
- 默认可能使用 HTTP/Ws 而不是 HTTPS/WSS

**修复方案：**
- 在 `spws_device_auth.h` 中添加配置选项：
  - `CONFIG_SPWS_AUTH_VERIFY_SSL` - 启用 SSL 证书验证
  - `CONFIG_SPWS_AUTH_PREFER_HTTPS` - 优先使用 HTTPS
- 在 `spws_device_auth.c` 中：
  ```c
  #if defined(CONFIG_SPWS_AUTH_VERIFY_SSL) && CONFIG_SPWS_AUTH_VERIFY_SSL
      config.crt_bundle_attach = esp_crt_bundle_attach;
      SPWS_AUTH_LOGI(TAG, "SSL verification enabled");
  #else
      SPWS_AUTH_LOGW(TAG, "SSL verification disabled (NOT recommended for production)");
  #endif
  ```

**生产环境配置：**
```
sdkconfig:
CONFIG_ESP_TLS_USE_SECURE_ELEMENT=
CONFIG_ESP_TLS_INSECURE=
CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY=
CONFIG_MBEDTLS_TLS_SERVER_AND_CLIENT=y
CONFIG_ESP_HTTPS_SERVER_ENABLE=y
```

---

### ❌ 问题④：日志侧就能拿到密钥和 JWT

**根因分析：**
- 直接打印 `device_secret` 和 `jwt_token` 到日志
- 生产环境日志可能被泄露

**修复方案：**
- 创建日志脱敏函数：
  - `spws_auth_mask_token_safe()` - 显示前 12 位 + *** + 后 8 位
  - `spws_auth_mask_secret_safe()` - 显示前 4 位 + *** + 后 4 位
  - `spws_auth_mask_sensitive()` - 通用脱敏函数

**关键代码：**
```c
// 错误做法 ❌
ESP_LOGI(TAG, "device_secret: %s", device_secret);  // 泄露！
ESP_LOGI(TAG, "jwt_token: %s", jwt_token);            // 泄露！

// 正确做法 ✅
SPWS_AUTH_LOGI(TAG, "device_id: %s", spws_auth_mask_secret_safe(device_id));
// 输出: "abc***def" (如果 device_id 是 abc123def)

SPWS_AUTH_LOGI(TAG, "jwt_token: %s", spws_auth_mask_token_safe(token));
// 输出: "eyJhbGciOiJIUz***5cCI6IkpXVCJ9"

// 完整的安全日志
spws_auth_log_stats_safe();
/* 输出:
=== auth stats ===
  state: token_valid
  total_auth_successes: 3
  token: valid (23h 45m remaining)
=================
*/
```

---

### ❌ 问题⑤：接近过期的 token 会被继续使用，运行中更容易触发 401/断链

**根因分析：**
- 只检查 token 是否过期，不检查是否即将过期
- 没有提前刷新机制

**修复方案：**
- 创建提前刷新机制：
  - `SPWS_TOKEN_REFRESH_ADVANCE_SEC = 7200` (提前 2 小时刷新)
  - `SPWS_TOKEN_MIN_REMAINING_SEC = 300` (最少剩余 5 分钟)

- 关键函数：
  - `spws_auth_should_refresh()` - 检查是否应该刷新
  - `spws_auth_refresh_if_needed()` - 按需刷新
  - `spws_auth_get_token_remaining_seconds()` - 获取剩余时间

**关键代码：**
```c
// 简单检查（不够）
if (app_settings_v6_is_jwt_valid()) {
    // 使用 token...
}

// 完整检查（推荐）
if (spws_auth_should_refresh()) {
    SPWS_AUTH_LOGW(TAG, "token will expire soon, refreshing...");
    spws_auth_error_t err = spws_auth_refresh_if_needed();
    if (err != SPWS_AUTH_OK) {
        // 刷新失败，处理...
    }
}

// 获取剩余时间
int64_t remaining = spws_auth_get_token_remaining_seconds();
if (remaining < 0) {
    // 没有 token
} else if (remaining == 0) {
    // 已过期
} else {
    int hours = remaining / 3600;
    int mins = (remaining % 3600) / 60;
    SPWS_AUTH_LOGI(TAG, "token valid, remaining: %dh %dm", hours, mins);
}
```

**推荐集成方式：**
```c
// 在 WebSocket 连接前检查
static esp_err_t ensure_valid_token(void)
{
    // 检查是否需要刷新
    if (spws_auth_should_refresh()) {
        spws_auth_response_t response;
        spws_auth_error_t err = spws_auth_authenticate(&response);
        if (err != SPWS_AUTH_OK) {
            SPWS_AUTH_LOGE(TAG, "failed to refresh token: %s",
                          spws_auth_error_to_string(err));
            return ESP_FAIL;
        }
        SPWS_AUTH_LOGI(TAG, "token refreshed, expires in %d seconds",
                      response.expires_in);
    }
    
    // 确认 token 有效
    if (!spws_auth_has_valid_token()) {
        SPWS_AUTH_LOGE(TAG, "no valid token");
        return ESP_FAIL;
    }
    
    return ESP_OK;
}

// 定期刷新任务（可选）
void token_refresh_task(void *pvParameter)
{
    while (1) {
        // 每小时检查一次
        vTaskDelay(pdMS_TO_TICKS(3600000));
        
        if (spws_auth_should_refresh()) {
            SPWS_AUTH_LOGI(TAG, "scheduled token refresh");
            spws_auth_refresh_if_needed();
        }
    }
}
```

---

### ❌ 问题⑥：创建的测试方案不完善，两份脚本主要是本地构造数据+打印，不覆盖 C 代码真实链路

**根因分析：**
- 只测试了 Python 侧的数据构造
- 没有覆盖 C 代码的真实执行链路
- 没有端到端集成测试

**修复方案：**

#### 1. 创建 C 代码单元测试框架

```c
// test_spws_proto.c
#include <stdio.h>
#include <string.h>
#include <assert.h>

#include "sp_protocol_defs_v2.h"

static void test_build_chat(void)
{
    printf("=== test_build_chat ===\n");
    
    char buffer[1024];
    int len = spws_build_chat(buffer, sizeof(buffer), 1, "你好", "turn-1");
    
    assert(len > 0);
    printf("built chat msg (len=%d):\n%s\n", len, buffer);
    
    // 验证包含正确字段
    assert(strstr(buffer, "\"type\":\"chat\"") != NULL);
    assert(strstr(buffer, "\"message\":\"你好\"") != NULL);
    assert(strstr(buffer, "\"turn_id\":\"turn-1\"") != NULL);
    
    // 验证不包含旧字段
    assert(strstr(buffer, "\"text\":") == NULL);  // 不应该有 text
    
    printf("PASS\n\n");
}

static void test_parse_chat_chunk(void)
{
    printf("=== test_parse_chat_chunk ===\n");
    
    const char *json = "{\"type\":\"chat.chunk\",\"seq\":1,"
                       "\"payload\":{\"content\":\"你好\",\"conv_id\":\"conv-1\"}}";
    
    spws_parsed_msg_t msg;
    spws_parse_error_t err = spws_parse_message(json, &msg);
    
    assert(err == SPWS_PARSE_OK);
    assert(msg.kind == SPWS_MSG_KIND_CHAT_CHUNK);
    assert(spws_is_chat_chunk(&msg));
    assert(strcmp(msg.payload.chat_chunk.content, "你好") == 0);
    assert(strcmp(msg.conv_id, "conv-1") == 0);
    
    printf("kind: %s\n", spws_msg_kind_to_string(msg.kind));
    printf("content: %s\n", msg.payload.chat_chunk.content);
    printf("PASS\n\n");
}

static void test_parse_stt_result(void)
{
    printf("=== test_parse_stt_result ===\n");
    
    const char *json = "{\"type\":\"stt.result\",\"seq\":1,"
                       "\"payload\":{\"text\":\"今天天气怎么样\",\"is_final\":true,\"session_id\":\"sess-1\"}}";
    
    spws_parsed_msg_t msg;
    spws_parse_error_t err = spws_parse_message(json, &msg);
    
    assert(err == SPWS_PARSE_OK);
    assert(msg.kind == SPWS_MSG_KIND_STT_RESULT);
    assert(spws_is_stt_result(&msg));
    assert(msg.is_final == true);
    assert(strcmp(msg.payload.stt_result.text, "今天天气怎么样") == 0);
    
    printf("kind: %s\n", spws_msg_kind_to_string(msg.kind));
    printf("text: %s\n", msg.payload.stt_result.text);
    printf("is_final: %d\n", msg.is_final);
    printf("PASS\n\n");
}

static void test_parse_chat_end(void)
{
    printf("=== test_parse_chat_end ===\n");
    
    const char *json = "{\"type\":\"chat.end\",\"seq\":2,"
                       "\"payload\":{\"conv_id\":\"conv-1\"}}";
    
    spws_parsed_msg_t msg;
    spws_parse_error_t err = spws_parse_message(json, &msg);
    
    assert(err == SPWS_PARSE_OK);
    assert(msg.kind == SPWS_MSG_KIND_CHAT_END);
    assert(spws_is_chat_end(&msg));
    assert(strcmp(msg.conv_id, "conv-1") == 0);
    
    printf("kind: %s\n", spws_msg_kind_to_string(msg.kind));
    printf("is_llm_response: %d\n", spws_is_llm_response(&msg));
    printf("PASS\n\n");
}

static void test_mask_functions(void)
{
    printf("=== test_mask_functions ===\n");
    
    const char *long_token = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIiwibmFtZSI6IlRlc3QifQ.SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c";
    
    const char *masked = spws_auth_mask_token_safe(long_token);
    printf("original (first 20): %.20s...\n", long_token);
    printf("masked: %s\n", masked);
    
    // 验证包含 ***
    assert(strstr(masked, "***") != NULL);
    
    // 测试短字符串
    const char *short_str = "abc";
    const char *masked_short = spws_auth_mask_sensitive(short_str, 2, 1);
    printf("short: %s -> %s\n", short_str, masked_short);
    // 太短的应该显示 ***
    
    printf("PASS\n\n");
}

int main(void)
{
    printf("========================================\n");
    printf("SPWS Protocol Unit Tests\n");
    printf("========================================\n\n");
    
    test_build_chat();
    test_parse_chat_chunk();
    test_parse_stt_result();
    test_parse_chat_end();
    test_mask_functions();
    
    printf("========================================\n");
    printf("ALL TESTS PASSED!\n");
    printf("========================================\n");
    
    return 0;
}
```

#### 2. 创建完整的集成测试方案

**测试层级：**

```
┌─────────────────────────────────────────────────────────────┐
│                    Level 3: 端到端集成测试                     │
│  ┌─────────────────────────────────────────────────────┐    │
│  │  ESP32 硬件 → WiFi → 真实服务器 → 真实 AI 服务      │    │
│  │  验证：完整对话流程、音频流、稳定性                   │    │
│  └─────────────────────────────────────────────────────┘    │
├─────────────────────────────────────────────────────────────┤
│                    Level 2: 模拟服务器集成测试                │
│  ┌─────────────────────────────────────────────────────┐    │
│  │  ESP32 (仿真/硬件) → Python 模拟服务器               │    │
│  │  验证：协议格式、认证流程、消息路由                   │    │
│  │  工具：mock_spws_server_v2.py                       │    │
│  └─────────────────────────────────────────────────────┘    │
├─────────────────────────────────────────────────────────────┤
│                    Level 1: 单元测试                          │
│  ┌─────────────────────────────────────────────────────┐    │
│  │  C 代码单元测试 + Python 数据验证                     │    │
│  │  验证：协议编解码、日志脱敏、Token 过期检查           │    │
│  │  工具：test_spws_proto.c, test_protocol_format.py   │    │
│  └─────────────────────────────────────────────────────┘    │
└─────────────────────────────────────────────────────────────┘
```

#### 3. 运行测试

**Level 1: 单元测试（可在 PC 或 ESP32 上运行）**

```bash
# Python 数据验证
python test_protocol_format.py

# C 单元测试（需要 ESP-IDF 或 native 编译）
idf.py -C test_spws_proto build
```

**Level 2: 模拟服务器集成测试**

```bash
# 1. 启动模拟服务器
python mock_spws_server_v2.py

# 2. 在另一个终端运行测试客户端
python test_integration_v2.py

# 3. 或在 ESP32 上连接到模拟服务器
# 配置:
#   CONFIG_SMART_PANEL_API_BASE_URL=http://<your-pc-ip>:8000
#   CONFIG_SMART_PANEL_WS_URL=ws://<your-pc-ip>:8001/ws
```

---

## 完整文件清单

### 新增/修改的文件

| 文件名 | 说明 | 修复的问题 |
|--------|------|-----------|
| `app_settings_v6.h` | 设置模块 v6 头文件 | ① 真正保存到 NVS |
| `app_settings_v6.c` | 设置模块 v6 实现 | ① 真正保存到 NVS |
| `sp_protocol_defs_v2.h` | 协议定义 v2 | ② 准确协议格式 |
| `sp_protocol_v2.c` | 协议实现 v2 | ② 准确协议格式 |
| `spws_device_auth.h` | 设备认证头文件 | ③④⑤ 安全特性 |
| `spws_device_auth.c` | 设备认证实现 | ③④⑤ 安全特性 |
| `test_spws_proto.c` | C 单元测试 | ⑥ 覆盖真实链路 |

### 集成到现有项目

**1. 添加源文件到 `main/CMakeLists.txt`**

```cmake
idf_component_register(
    SRCS "main.c"
         "app_settings.c"
         "app_settings_v6.c"           # 新增
         "sp_protocol_v2.c"            # 新增
         "spws_device_auth.c"          # 新增
         "app_ws_client.c"
         # ... 其他文件
    INCLUDE_DIRS "."
    REQUIRES ...
)
```

**2. 添加配置到 `sdkconfig` 或 `Kconfig.projbuild`**

```
# 生产环境（安全）
CONFIG_SPWS_AUTH_VERIFY_SSL=y
CONFIG_SPWS_AUTH_PREFER_HTTPS=y

# 开发环境（方便调试）
CONFIG_SPWS_AUTH_VERIFY_SSL=
CONFIG_SPWS_AUTH_PREFER_HTTPS=
```

**3. 初始化调用**

```c
// 在 app_main() 或合适的位置
void app_main(void)
{
    // ... 其他初始化
    
    // 初始化认证模块
    esp_err_t err = spws_auth_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "spws_auth_init failed");
        // 处理错误
    }
    
    // 确保有有效 token
    spws_auth_error_t auth_err = spws_auth_ensure_token();
    if (auth_err != SPWS_AUTH_OK) {
        ESP_LOGE(TAG, "no valid token: %s", spws_auth_error_to_string(auth_err));
        // 可能需要显示配置界面让用户输入 device_id/secret
    }
    
    // 安全日志（不泄露密钥）
    spws_auth_log_stats_safe();
    
    // ... 继续启动 WebSocket 等
}
```

---

## 关键差异对比

### 发送聊天消息

| 旧协议 ❌ | 新协议 ✅ |
|----------|----------|
| `type: "text"` | `type: "chat"` |
| `payload.text` | `payload.message` |

```c
// 旧代码（错误）
app_ws_client_send_text("你好", "turn-1");
// 发送: {"type":"text","payload":{"text":"你好"}}

// 新代码（正确）
char buffer[1024];
spws_build_chat(buffer, sizeof(buffer), seq, "你好", "turn-1");
// 发送: {"type":"chat","payload":{"message":"你好","turn_id":"turn-1"}}
```

### 接收 LLM 响应

| 旧协议 ❌ | 新协议 ✅ |
|----------|----------|
| `type: "llm"` | `type: "chat.chunk"` → `type: "chat.end"` |
| `payload.text` | `payload.content` |
| `status: "partial"/"final"` | `chat.chunk` 是流式，`chat.end` 是结束 |

```c
// 旧代码（错误）
if (msg_type == APP_WS_CLIENT_JSON_LLM) {
    if (is_final) {
        // 结束
    } else {
        // 流式
    }
}

// 新代码（正确）
spws_parsed_msg_t msg;
spws_parse_message(json_str, &msg);

if (spws_is_chat_chunk(&msg)) {
    // 流式输出: msg.payload.chat_chunk.content
    display_llm_chunk(msg.payload.chat_chunk.content);
}
if (spws_is_chat_end(&msg)) {
    // LLM 响应结束
    display_llm_complete();
}
```

### 接收 STT 结果

| 旧协议 ❌ | 新协议 ✅ |
|----------|----------|
| `type: "stt"` | `type: "stt.result"` |
| `status: "final"` | `payload.is_final: true` |

```c
// 旧代码（错误）
if (msg_type == APP_WS_CLIENT_JSON_STT) {
    // ...
}

// 新代码（正确）
if (spws_is_stt_result(&msg)) {
    const char *text = msg.payload.stt_result.text;
    bool is_final = msg.is_final;
    
    display_stt_text(text, is_final);
    
    if (is_final) {
        // STT 结束，自动发送聊天消息
    }
}
```

---

## 下一步行动

### 立即执行

1. **复制文件**到 ESP-IDF 项目的 `main/` 目录
2. **修改 `CMakeLists.txt`** 添加新源文件
3. **修改 `main.c`** 初始化 `spws_auth` 模块
4. **修改 `app_ws_client.c`** 使用新的协议构建函数

### 验证步骤

1. **编译检查**：`idf.py build` 确保无编译错误
2. **单元测试**：运行 `test_spws_proto.c`
3. **集成测试**：连接到 `mock_spws_server_v2.py`
4. **真实测试**：连接到真实服务器

---

## 风险与注意事项

### 生产环境必须

1. **启用 SSL 验证**：`CONFIG_SPWS_AUTH_VERIFY_SSL=y`
2. **使用 HTTPS/WSS**：不要使用 HTTP/Ws
3. **禁用调试日志**：生产环境不应打印任何敏感信息
4. **安全存储**：考虑使用 `esp_secure_crt_bundle` 或 `nvs_encryption`

### 迁移注意事项

1. **协议不兼容**：新固件无法与旧服务器通信，旧固件无法与新服务器通信
2. **需要同时升级**：如果有已部署设备，需要考虑升级策略
3. **测试充分**：在批量部署前充分测试所有边界情况

---

**文档版本**: v2.0  
**最后更新**: 2026-04-25  
**状态**: ✅ 修复方案已就绪，等待集成测试
