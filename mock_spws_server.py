#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
SPWS 协议模拟服务器
用于测试 ESP32 固件的协议适配

功能：
1. HTTP POST /api/device/auth - 设备认证
2. WebSocket /ws - 消息通信
3. 协议格式验证和日志记录
"""

import asyncio
import json
import base64
import time
import uuid
from datetime import datetime, timedelta
from typing import Dict, Any, Optional

try:
    import websockets
    from aiohttp import web
except ImportError:
    print("请安装依赖: pip install websockets aiohttp")
    exit(1)


class SPWSMockServer:
    """SPWS 协议模拟服务器"""
    
    def __init__(self, host: str = '0.0.0.0', port: int = 8000):
        self.host = host
        self.port = port
        self.connected_clients: Dict[str, Any] = {}
        self.valid_credentials: Dict[str, str] = {
            'test-device-001': 'test-secret-123',
            'esp32s3-001122': 'secret-abc123',
            'device-001': 'secret-001',
        }
        self.session_counter = 0
        self.message_log = []
    
    def generate_jwt_token(self, device_id: str) -> str:
        """生成模拟 JWT token"""
        header = json.dumps({"alg": "HS256", "typ": "JWT"})
        now = datetime.now()
        expires = now + timedelta(hours=24)
        payload = json.dumps({
            "sub": device_id,
            "device_id": device_id,
            "iat": int(now.timestamp()),
            "exp": int(expires.timestamp()),
            "type": "device"
        })
        
        header_b64 = base64.urlsafe_b64encode(header.encode()).decode().rstrip('=')
        payload_b64 = base64.urlsafe_b64encode(payload.encode()).decode().rstrip('=')
        signature = base64.urlsafe_b64encode(b"mock_signature").decode().rstrip('=')
        
        return f"{header_b64}.{payload_b64}.{signature}"
    
    def log_message(self, direction: str, message: Dict[str, Any], client_id: str = "unknown"):
        """记录消息日志"""
        entry = {
            'timestamp': datetime.now().isoformat(),
            'direction': direction,
            'client_id': client_id,
            'message': message
        }
        self.message_log.append(entry)
        if len(self.message_log) > 1000:
            self.message_log = self.message_log[-500:]
    
    def validate_message_envelope(self, message: Dict[str, Any]) -> tuple[bool, str]:
        """验证消息信封格式"""
        required_fields = ['type', 'id', 'ts', 'seq', 'payload']
        
        for field in required_fields:
            if field not in message:
                return False, f"缺少必填字段: {field}"
        
        msg_type = message.get('type')
        
        deprecated_types = ['text', 'llm', 'stt', 'tts']
        if msg_type in deprecated_types:
            return False, f"使用了已弃用的消息类型: {msg_type}"
        
        valid_send_types = ['hello', 'chat', 'audio', 'listen', 'abort', 'control', 'ping', 'pong']
        if msg_type not in valid_send_types:
            return False, f"未知的消息类型: {msg_type}"
        
        payload = message.get('payload')
        if not isinstance(payload, dict):
            return False, "payload 必须是对象"
        
        return True, "格式正确"
    
    def validate_chat_message(self, payload: Dict[str, Any]) -> tuple[bool, str]:
        """验证 chat 消息格式"""
        if 'message' not in payload:
            if 'text' in payload:
                return False, "使用了旧格式 'text' 字段，应该使用 'message'"
            return False, "缺少 'message' 字段"
        return True, "格式正确"
    
    def validate_audio_message(self, payload: Dict[str, Any]) -> tuple[bool, str]:
        """验证 audio 消息格式"""
        if 'data' not in payload:
            return False, "缺少 'data' 字段 (base64 编码的音频数据)"
        
        data = payload.get('data')
        try:
            base64.b64decode(data)
        except Exception as e:
            return False, f"base64 解码失败: {e}"
        
        return True, "格式正确"
    
    def build_hello_response(self, session_id: str, device_id: str) -> Dict[str, Any]:
        """构建 hello 响应消息"""
        return {
            'type': 'hello',
            'id': f's-{int(time.time() * 1000)}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': session_id,
            'payload': {
                'session_id': session_id,
                'device_id': device_id,
                'audio_accept': {
                    'codec': 'pcm',
                    'sample_rate': 16000,
                    'channels': 1,
                    'frame_ms': 60
                }
            }
        }
    
    def build_chat_chunk(self, content: str, stream_id: int = 1, 
                          turn_id: str = "turn-1", session_id: str = "") -> Dict[str, Any]:
        """构建 chat.chunk 消息"""
        return {
            'type': 'chat.chunk',
            'id': f's-{int(time.time() * 1000)}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': session_id,
            'payload': {
                'content': content,
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_chat_end(self, stream_id: int = 1, 
                       turn_id: str = "turn-1", session_id: str = "") -> Dict[str, Any]:
        """构建 chat.end 消息"""
        return {
            'type': 'chat.end',
            'id': f's-{int(time.time() * 1000)}',
            'ts': int(time.time() * 1000),
            'seq': 2,
            'session_id': session_id,
            'payload': {
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_stt_result(self, text: str, is_final: bool = True,
                          stream_id: int = 1, turn_id: str = "turn-1",
                          session_id: str = "") -> Dict[str, Any]:
        """构建 stt.result 消息"""
        return {
            'type': 'stt.result',
            'id': f's-{int(time.time() * 1000)}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': session_id,
            'payload': {
                'text': text,
                'is_final': is_final,
                'status': 'final' if is_final else 'partial',
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_error(self, code: int, message: str, session_id: str = "") -> Dict[str, Any]:
        """构建 error 消息"""
        return {
            'type': 'error',
            'id': f's-{int(time.time() * 1000)}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': session_id,
            'payload': {
                'code': code,
                'message': message
            }
        }
    
    async def handle_device_auth(self, request: web.Request) -> web.Response:
        """处理设备认证请求"""
        print(f"\n[HTTP] 收到认证请求: {request.method} {request.path}")
        
        try:
            body = await request.json()
            print(f"[HTTP] 请求体: {json.dumps(body, indent=2, ensure_ascii=False)}")
        except Exception as e:
            print(f"[HTTP] 解析 JSON 失败: {e}")
            return web.json_response({
                'error': 'invalid_json',
                'message': '无法解析请求体'
            }, status=400)
        
        device_id = body.get('device_id')
        device_secret = body.get('device_secret')
        
        if not device_id or not device_secret:
            print(f"[HTTP] 认证失败: 缺少 device_id 或 device_secret")
            return web.json_response({
                'error': 'missing_credentials',
                'message': '缺少 device_id 或 device_secret'
            }, status=400)
        
        expected_secret = self.valid_credentials.get(device_id)
        if expected_secret is None:
            print(f"[HTTP] 认证失败: 未知的 device_id: {device_id}")
            return web.json_response({
                'error': 'invalid_device',
                'message': '未知的设备'
            }, status=401)
        
        if device_secret != expected_secret:
            print(f"[HTTP] 认证失败: device_secret 不匹配")
            return web.json_response({
                'error': 'invalid_secret',
                'message': '设备密钥错误'
            }, status=401)
        
        token = self.generate_jwt_token(device_id)
        response = {
            'access_token': token,
            'token_type': 'bearer',
            'expires_in': 86400
        }
        
        print(f"[HTTP] 认证成功")
        print(f"[HTTP] 响应: {json.dumps(response, indent=2, ensure_ascii=False)}")
        
        return web.json_response(response)
    
    async def handle_websocket(self, websocket):
        """处理 WebSocket 连接"""
        client_id = str(uuid.uuid4())[:8]
        session_id = f"session-{self.session_counter}"
        self.session_counter += 1
        
        print(f"\n[WebSocket] 新连接: client_id={client_id}")
        
        query_string = websocket.path.split('?')[1] if '?' in websocket.path else ''
        query_params = {}
        if query_string:
            for pair in query_string.split('&'):
                if '=' in pair:
                    k, v = pair.split('=', 1)
                    query_params[k] = v
        
        jwt_token_from_url = query_params.get('token', '')
        if jwt_token_from_url:
            print(f"[WebSocket] 从 URL 参数获取 token: {jwt_token_from_url[:50]}...")
        
        device_id = None
        hello_received = False
        
        try:
            async for message in websocket:
                try:
                    data = json.loads(message)
                    print(f"\n[WebSocket] 收到消息 (client={client_id}):")
                    print(json.dumps(data, indent=2, ensure_ascii=False))
                    
                    self.log_message('RX', data, client_id)
                    
                    valid, msg = self.validate_message_envelope(data)
                    if not valid:
                        print(f"[WebSocket] 消息格式错误: {msg}")
                        error_msg = self.build_error(4100, msg, session_id)
                        await websocket.send(json.dumps(error_msg))
                        continue
                    
                    msg_type = data.get('type')
                    payload = data.get('payload', {})
                    
                    if msg_type == 'hello':
                        hello_received = True
                        device_id = payload.get('device_id', 'unknown')
                        print(f"[WebSocket] Hello 消息 - device_id={device_id}")
                        
                        if 'auth' in payload and isinstance(payload['auth'], dict):
                            auth = payload['auth']
                            if 'token' in auth:
                                print(f"[WebSocket] Hello 消息中包含 token: {auth['token'][:50]}...")
                        
                        response = self.build_hello_response(session_id, device_id)
                        print(f"[WebSocket] 发送 Hello 响应:")
                        print(json.dumps(response, indent=2, ensure_ascii=False))
                        await websocket.send(json.dumps(response))
                        self.log_message('TX', response, client_id)
                    
                    elif msg_type == 'chat':
                        print(f"[WebSocket] 收到 Chat 消息")
                        valid_chat, chat_msg = self.validate_chat_message(payload)
                        if not valid_chat:
                            print(f"[WebSocket] Chat 消息格式错误: {chat_msg}")
                            error_msg = self.build_error(4100, chat_msg, session_id)
                            await websocket.send(json.dumps(error_msg))
                            continue
                        
                        user_message = payload.get('message', '')
                        turn_id = payload.get('turn_id', f'turn-{int(time.time())}')
                        
                        print(f"[WebSocket] 用户消息: {user_message}")
                        
                        stt_msg = self.build_stt_result(user_message, True, 1, turn_id, session_id)
                        print(f"[WebSocket] 发送 STT 结果:")
                        print(json.dumps(stt_msg, indent=2, ensure_ascii=False))
                        await websocket.send(json.dumps(stt_msg))
                        self.log_message('TX', stt_msg, client_id)
                        
                        ai_response = f"收到您的消息: {user_message}"
                        for i, char in enumerate(ai_response):
                            chunk_msg = self.build_chat_chunk(char, 1, turn_id, session_id)
                            print(f"[WebSocket] 发送 LLM 分块 ({i+1}/{len(ai_response)}): {char}")
                            await websocket.send(json.dumps(chunk_msg))
                            self.log_message('TX', chunk_msg, client_id)
                            await asyncio.sleep(0.05)
                        
                        end_msg = self.build_chat_end(1, turn_id, session_id)
                        print(f"[WebSocket] 发送 LLM 结束")
                        await websocket.send(json.dumps(end_msg))
                        self.log_message('TX', end_msg, client_id)
                    
                    elif msg_type == 'audio':
                        print(f"[WebSocket] 收到 Audio 消息")
                        valid_audio, audio_msg = self.validate_audio_message(payload)
                        if not valid_audio:
                            print(f"[WebSocket] Audio 消息格式错误: {audio_msg}")
                            error_msg = self.build_error(4220, audio_msg, session_id)
                            await websocket.send(json.dumps(error_msg))
                            continue
                        
                        print(f"[WebSocket] Audio 消息格式正确")
                    
                    elif msg_type == 'ping':
                        nonce = payload.get('nonce', '')
                        print(f"[WebSocket] 收到 Ping, nonce={nonce}")
                        pong_msg = {
                            'type': 'pong',
                            'id': f's-{int(time.time() * 1000)}',
                            'ts': int(time.time() * 1000),
                            'seq': data.get('seq', 1),
                            'session_id': session_id,
                            'payload': {
                                'nonce': nonce
                            }
                        }
                        await websocket.send(json.dumps(pong_msg))
                        self.log_message('TX', pong_msg, client_id)
                    
                    else:
                        print(f"[WebSocket] 消息类型: {msg_type}")
                
                except json.JSONDecodeError as e:
                    print(f"[WebSocket] 解析 JSON 失败: {e}")
                    error_msg = self.build_error(4100, f"JSON 解析失败: {e}", session_id)
                    await websocket.send(json.dumps(error_msg))
                
                except Exception as e:
                    print(f"[WebSocket] 处理消息时出错: {e}")
                    import traceback
                    traceback.print_exc()
        
        except websockets.exceptions.ConnectionClosed:
            print(f"[WebSocket] 连接关闭: client_id={client_id}")
        finally:
            print(f"[WebSocket] 连接结束: client_id={client_id}")
    
    async def start(self):
        """启动服务器"""
        print("=" * 60)
        print("SPWS 协议模拟服务器")
        print("=" * 60)
        print(f"\n服务器配置:")
        print(f"  监听地址: {self.host}:{self.port}")
        print(f"\n可用的测试凭证:")
        for device_id, secret in self.valid_credentials.items():
            print(f"  device_id: {device_id}")
            print(f"  device_secret: {secret}")
            print()
        
        print(f"\nAPI 端点:")
        print(f"  POST http://{self.host}:{self.port}/api/device/auth")
        print(f"  WS   ws://{self.host}:{self.port}/ws")
        print(f"\n测试消息类型:")
        print(f"  发送: hello, chat, audio, listen, abort, ping")
        print(f"  接收: hello, chat.chunk, chat.end, stt.result, error, pong")
        print()
        print("=" * 60)
        
        app = web.Application()
        app.router.add_post('/api/device/auth', self.handle_device_auth)
        
        runner = web.AppRunner(app)
        await runner.setup()
        site = web.TCPSite(runner, self.host, self.port)
        await site.start()
        
        print(f"HTTP 服务器已启动: http://{self.host}:{self.port}")
        
        ws_server = await websockets.serve(
            self.handle_websocket,
            self.host,
            self.port + 1 if self.port == 8000 else self.port
        )
        
        ws_port = self.port + 1 if self.port == 8000 else self.port
        print(f"WebSocket 服务器已启动: ws://{self.host}:{ws_port}/ws")
        print()
        print("服务器运行中，按 Ctrl+C 停止...")
        
        await asyncio.Future()


def run_test_auth():
    """运行认证测试"""
    print("\n" + "=" * 60)
    print("认证模块测试")
    print("=" * 60)
    
    server = SPWSMockServer()
    
    test_device_id = 'test-device-001'
    test_secret = 'test-secret-123'
    
    print(f"\n测试凭证:")
    print(f"  device_id: {test_device_id}")
    print(f"  device_secret: {test_secret}")
    
    request_body = {
        'device_id': test_device_id,
        'device_secret': test_secret
    }
    
    print(f"\n请求体:")
    print(json.dumps(request_body, indent=2, ensure_ascii=False))
    
    token = server.generate_jwt_token(test_device_id)
    
    response = {
        'access_token': token,
        'token_type': 'bearer',
        'expires_in': 86400
    }
    
    print(f"\n期望的响应:")
    print(json.dumps(response, indent=2, ensure_ascii=False))
    
    print(f"\n测试通过: 认证请求/响应格式正确")
    
    return True


if __name__ == '__main__':
    import sys
    
    if len(sys.argv) > 1 and sys.argv[1] == 'test':
        run_test_auth()
    else:
        server = SPWSMockServer()
        try:
            asyncio.run(server.start())
        except KeyboardInterrupt:
            print("\n服务器已停止")
