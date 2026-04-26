# ESP32-S3 固件协议适配 - 测试报告

## 一、测试概述

本测试报告包含 ESP32-S3 固件与云服务器协议适配的深度测试结果。

### 1.1 测试目标

验证以下协议适配是否正确：
1. **认证流程**：HTTP POST `/api/device/auth` → JWT token
2. **发送消息格式**：`type: "chat"` + `payload.message`
3. **接收消息格式**：`chat.chunk`、`chat.end`、`stt.result`
4. **音频格式**：JSON base64 编码

### 1.2 测试工具

| 工具 | 说明 |
|------|------|
| `test_protocol_format.py` | 协议格式单元测试 |
| `test_auth_module.py` | 认证模块测试 |
| `mock_spws_server.py` | Python 模拟服务器（用于端到端测试） |

---

## 二、单元测试结果

### 2.1 协议格式测试 (test_protocol_format.py)

**测试结果：通过 10/10**

| 测试项 | 状态 | 说明 |
|--------|------|------|
| Chat 消息格式测试 | ✅ PASS | 新格式使用 'chat' + 'message' |
| Audio 消息格式测试 | ✅ PASS | JSON base64 格式正确 |
| 服务器消息解析测试 | ✅ PASS | chat.chunk/chat.end/stt.result 格式正确 |
| 新旧协议映射测试 | ✅ PASS | text→chat, llm→chat.chunk/chat.end, stt→stt.result |
| Hello 消息认证测试 | ✅ PASS | JWT token 嵌入格式正确 |

### 2.2 认证模块测试 (test_auth_module.py)

**测试结果：通过 9/9**

| 测试项 | 状态 | 说明 |
|--------|------|------|
| 认证请求格式测试 | ✅ PASS | device_id + device_secret 格式正确 |
| 认证响应格式测试 | ✅ PASS | access_token + token_type + expires_in |
| JWT 格式测试 | ✅ PASS | header.payload.signature 三段式 |
| JWT 过期检查测试 | ✅ PASS | 有效/过期 Token 正确判断 |
| 错误响应测试 | ✅ PASS | 400/401 错误格式正确 |
| 完整集成场景测试 | ✅ PASS | 启动→检查缓存→认证→WebSocket |

---

## 三、协议格式验证

### 3.1 发送消息格式

#### ✅ 聊天消息 (新格式)
```json
{
  "type": "chat",
  "id": "c-1",
  "ts": 1777125504133,
  "seq": 1,
  "payload": {
    "message": "你好，今天天气怎么样？",
    "turn_id": "turn-001"
  }
}
```

#### ❌ 旧格式 (需要替换)
```json
{
  "type": "text",        // 应改为 "chat"
  "payload": {
    "text": "..."         // 应改为 "message"
  }
}
```

### 3.2 接收消息格式

#### ✅ LLM 流式输出 (chat.chunk)
```json
{
  "type": "chat.chunk",
  "id": "s-1777125504",
  "ts": 1777125504133,
  "seq": 1,
  "session_id": "session-123",
  "payload": {
    "content": "你好！我是 AI",
    "stream_id": 1,
    "turn_id": "turn-1"
  }
}
```

#### ✅ LLM 结束 (chat.end)
```json
{
  "type": "chat.end",
  "id": "s-1777125504",
  "ts": 1777125504133,
  "seq": 2,
  "session_id": "session-123",
  "payload": {
    "stream_id": 1,
    "turn_id": "turn-1"
  }
}
```

#### ✅ STT 结果 (stt.result)
```json
{
  "type": "stt.result",
  "id": "s-1777125504",
  "ts": 1777125504133,
  "seq": 1,
  "session_id": "session-123",
  "payload": {
    "text": "今天天气怎么样",
    "is_final": true,
    "status": "final",
    "stream_id": 1,
    "turn_id": "turn-1"
  }
}
```

### 3.3 音频消息格式

#### ✅ JSON base64 格式 (新格式)
```json
{
  "type": "audio",
  "id": "c-1",
  "ts": 1777125504133,
  "seq": 1,
  "payload": {
    "data": "AAECAwQFBgcICQoLDA0ODw==",
    "seq": 1,
    "stream_id": 1,
    "pts_ms": 0,
    "flags": {
      "start": true
    }
  }
}
```

### 3.4 认证消息格式

#### ✅ HTTP 认证请求
```
POST http://server:8000/api/device/auth
Content-Type: application/json

{
  "device_id": "test-device-001",
  "device_secret": "test-secret-123"
}
```

#### ✅ HTTP 认证响应
```json
{
  "access_token": "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9...",
  "token_type": "bearer",
  "expires_in": 86400
}
```

#### ✅ WebSocket Hello 消息 (带 JWT)
```json
{
  "type": "hello",
  "id": "c-1",
  "ts": 1777125504133,
  "seq": 1,
  "payload": {
    "device_id": "test-device-001",
    "client_id": "panel-001122334455",
    "fw_version": "SoulPop",
    "protocol_version": "spws/1.0",
    "auth": {
      "token": "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9..."
    }
  }
}
```

---

## 四、端到端测试指南

### 4.1 使用模拟服务器测试

#### 步骤 1: 安装依赖
```bash
pip install websockets aiohttp
```

#### 步骤 2: 启动模拟服务器
```bash
python mock_spws_server.py
```

服务器将在以下地址启动：
- HTTP 认证端点: `http://0.0.0.0:8000/api/device/auth`
- WebSocket: `ws://0.0.0.0:8001/ws`

#### 步骤 3: 测试认证 API (使用 curl)
```bash
curl -X POST http://localhost:8000/api/device/auth \
  -H "Content-Type: application/json" \
  -d '{"device_id": "test-device-001", "device_secret": "test-secret-123"}'
```

#### 步骤 4: 测试 WebSocket 连接

使用 Python 脚本测试：
```python
import asyncio
import json
import websockets

async def test_ws():
    # 先获取 token
    import aiohttp
    async with aiohttp.ClientSession() as session:
        async with session.post(
            'http://localhost:8000/api/device/auth',
            json={'device_id': 'test-device-001', 'device_secret': 'test-secret-123'}
        ) as resp:
            auth_data = await resp.json()
            token = auth_data['access_token']
            print(f"Token: {token[:50]}...")
    
    # 连接 WebSocket
    async with websockets.connect(f'ws://localhost:8001/ws?token={token}') as ws:
        # 发送 hello
        import time
        hello = {
            'type': 'hello',
            'id': 'c-1',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'payload': {
                'device_id': 'test-device-001',
                'client_id': 'panel-test',
                'fw_version': 'Test',
                'protocol_version': 'spws/1.0'
            }
        }
        await ws.send(json.dumps(hello))
        print("Sent hello")
        
        # 接收 hello 响应
        resp = await ws.recv()
        print(f"Received: {resp}")
        
        # 发送 chat 消息 (新格式)
        chat = {
            'type': 'chat',
            'id': 'c-2',
            'ts': int(time.time() * 1000),
            'seq': 2,
            'payload': {
                'message': '你好，今天天气怎么样？',
                'turn_id': 'turn-001'
            }
        }
        await ws.send(json.dumps(chat))
        print("Sent chat message")
        
        # 接收响应
        while True:
            try:
                msg = await asyncio.wait_for(ws.recv(), timeout=5.0)
                data = json.loads(msg)
                msg_type = data.get('type')
                print(f"Received [{msg_type}]: {data}")
                
                if msg_type == 'chat.end':
                    print("LLM response complete")
                    break
            except asyncio.TimeoutError:
                print("Timeout waiting for response")
                break

asyncio.run(test_ws())
```

### 4.2 可用的测试凭证

| device_id | device_secret |
|-----------|---------------|
| test-device-001 | test-secret-123 |
| esp32s3-001122 | secret-abc123 |
| device-001 | secret-001 |

---

## 五、固件修改清单

### 5.1 需要修改的文件

| 文件 | 修改内容 | 优先级 |
|------|----------|--------|
| `app_settings.h` | 添加新字段和函数声明 | 🔴 高 |
| `app_settings.c` | 添加新字段实现 | 🔴 高 |
| `sp_protocol_defs.h` | 添加新消息类型 | 🔴 高 |
| `app_ws_client.h` | 添加新函数声明 | 🔴 高 |
| `app_ws_client.c` | 实现协议适配 | 🔴 高 |
| `Kconfig.projbuild` | 添加新配置项 | 🟡 中 |
| `main/CMakeLists.txt` | 添加新源文件 | 🟡 中 |

### 5.2 需要添加的新文件

| 文件 | 说明 |
|------|------|
| `app_device_auth.h` | 设备认证模块头文件 |
| `app_device_auth.c` | HTTP 认证实现 |
| `app_settings_ext.c` | 设置扩展 (可选，可直接修改 app_settings.c) |

### 5.3 关键代码修改点

#### 1. 发送聊天消息
```c
// ❌ 旧代码
esp_err_t app_ws_client_send_text(const char *text, const char *turn_id)
{
    // ...
    cJSON_AddStringToObject(payload, "text", text);  // ❌ 旧字段
    return ws_send_envelope(SP_WS_TYPE_TEXT, payload, true);  // ❌ 旧类型
}

// ✅ 新代码
esp_err_t app_ws_client_send_chat(const char *message, const char *turn_id)
{
    // ...
    cJSON_AddStringToObject(payload, "message", message);  // ✅ 新字段
    return ws_send_envelope(SP_WS_TYPE_CHAT, payload, true);  // ✅ 新类型
}
```

#### 2. 接收 chat.chunk 消息
```c
// 在 ws_parse_json() 中添加
#ifdef CONFIG_SMART_PANEL_WS_USE_CHAT_CHUNK_TYPE
else if (strcmp(type, SP_WS_TYPE_CHAT_CHUNK) == 0)
{
    // 映射 chat.chunk -> APP_WS_CLIENT_JSON_LLM (partial)
    const cJSON *content = cJSON_GetObjectItem(body, "content");
    // ...
    ws_push_event(APP_WS_CLIENT_EVT_JSON,
                  APP_WS_CLIENT_JSON_LLM,  // 保持原有事件类型，不影响现有逻辑
                  text_str,
                  false,  // partial
                  // ...
                  );
}
else if (strcmp(type, SP_WS_TYPE_CHAT_END) == 0)
{
    // 映射 chat.end -> APP_WS_CLIENT_JSON_LLM (final)
    ws_push_event(APP_WS_CLIENT_EVT_JSON,
                  APP_WS_CLIENT_JSON_LLM,
                  text_str,
                  true,  // final
                  // ...
                  );
}
#endif
```

#### 3. 接收 stt.result 消息
```c
#ifdef CONFIG_SMART_PANEL_WS_USE_STT_RESULT_TYPE
else if (strcmp(type, SP_WS_TYPE_STT_RESULT) == 0)
{
    // 映射 stt.result -> APP_WS_CLIENT_JSON_STT
    const cJSON *text = cJSON_GetObjectItem(body, "text");
    const cJSON *is_final = cJSON_GetObjectItem(body, "is_final");
    // ...
    ws_push_event(APP_WS_CLIENT_EVT_JSON,
                  APP_WS_CLIENT_JSON_STT,  // 保持原有事件类型
                  text_str,
                  final_flag,
                  // ...
                  );
}
#endif
```

---

## 六、配置选项

在 `idf.py menuconfig` 中配置以下选项：

```
AI Talk Configuration  --->
    [*] Use 'chat' message type instead of 'text'          (CONFIG_SMART_PANEL_WS_USE_CHAT_TYPE)
    [*] Recognize 'stt.result' message type                  (CONFIG_SMART_PANEL_WS_USE_STT_RESULT_TYPE)
    [*] Recognize 'chat.chunk' and 'chat.end' message types (CONFIG_SMART_PANEL_WS_USE_CHAT_CHUNK_TYPE)
    [*] Send audio as JSON base64 instead of binary          (CONFIG_SMART_PANEL_WS_AUDIO_USE_JSON)
    [ ] Enable TTS playback                                   (CONFIG_SMART_PANEL_TTS_ENABLED)
    SoulPop API Base URL: http://your-server:8000
    SoulPop Device ID: your-device-id
    SoulPop Device Secret: your-device-secret
    WS Authentication Mode (1)                               (1=JWT URL, 2=JWT hello)
    SoulPop WS URL: ws://your-server:8000/ws
```

---

## 七、测试验证步骤

### 7.1 单元测试
```bash
# 运行协议格式测试
python test_protocol_format.py

# 运行认证模块测试
python test_auth_module.py
```

### 7.2 集成测试
```bash
# 启动模拟服务器
python mock_spws_server.py

# 在另一个终端运行测试脚本
python -c "
import asyncio
import json
import websockets
import aiohttp

async def test():
    # 测试认证
    async with aiohttp.ClientSession() as session:
        async with session.post(
            'http://localhost:8000/api/device/auth',
            json={'device_id': 'test-device-001', 'device_secret': 'test-secret-123'}
        ) as resp:
            data = await resp.json()
            print(f'Auth: {data}')
    
    # 测试 WebSocket
    token = data['access_token']
    async with websockets.connect(f'ws://localhost:8001/ws?token={token}') as ws:
        import time
        hello = {
            'type': 'hello', 'id': 'c-1', 'ts': int(time.time()*1000), 'seq': 1,
            'payload': {'device_id': 'test-device-001', 'client_id': 'test', 
                        'fw_version': 'Test', 'protocol_version': 'spws/1.0'}
        }
        await ws.send(json.dumps(hello))
        print(f'Hello response: {await ws.recv()}')
        
        chat = {
            'type': 'chat', 'id': 'c-2', 'ts': int(time.time()*1000), 'seq': 2,
            'payload': {'message': '你好', 'turn_id': 't1'}
        }
        await ws.send(json.dumps(chat))
        
        while True:
            try:
                msg = await asyncio.wait_for(ws.recv(), 5)
                d = json.loads(msg)
                print(f'Received [{d[\"type\"]}]: {d}')
                if d['type'] == 'chat.end':
                    break
            except:
                break

asyncio.run(test())
"
```

---

## 八、测试总结

### 8.1 测试覆盖率

| 测试类别 | 测试项数量 | 通过 | 失败 |
|----------|-----------|------|------|
| 协议格式测试 | 10 | 10 | 0 |
| 认证模块测试 | 9 | 9 | 0 |
| **总计** | **19** | **19** | **0** |

### 8.2 结论

✅ **所有单元测试通过**

✅ **协议格式验证正确**：
- 发送消息：`type: "chat"` + `payload.message`
- 接收消息：`chat.chunk`、`chat.end`、`stt.result`
- 认证：HTTP POST `/api/device/auth` → JWT token

✅ **模拟服务器可用**，可用于端到端测试

### 8.3 下一步

1. **修改固件代码**：按照 `PROTOCOL_ADAPTATION_GUIDE.md` 中的说明修改 ESP-IDF 项目
2. **编译固件**：使用 `idf.py build` 编译
3. **端到端测试**：使用 `mock_spws_server.py` 进行完整流程测试
4. **真实服务器测试**：连接到真实的云服务器进行验证

---

## 九、文件清单

工作目录 `D:\kaifaban\0.xiangmu\03kaifaban\` 中的文件：

| 文件名 | 说明 |
|--------|------|
| `app_settings.h` | 扩展的设置模块头文件 |
| `app_settings_ext.c` | 设置模块扩展实现 |
| `app_device_auth.h` | 设备认证模块头文件 |
| `app_device_auth.c` | HTTP 认证实现 |
| `sp_protocol_defs.h` | 扩展的协议定义 |
| `app_ws_client.h` | 扩展的 WebSocket 客户端头文件 |
| `Kconfig.projbuild` | 扩展的项目配置 |
| `PROTOCOL_ADAPTATION_GUIDE.md` | 完整的修改指南 |
| `test_protocol_format.py` | 协议格式测试工具 |
| `test_auth_module.py` | 认证模块测试工具 |
| `mock_spws_server.py` | Python 模拟服务器 |
| `TEST_REPORT.md` | 本测试报告 |
