#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
SPWS v2 协议模拟服务器 - 匹配真实服务器代码

基于 01yun 真实服务器代码实现：
- app/spws/protocol.py
- app/spws/ws_handler.py

支持的消息格式（与真实服务器一致）：

设备 → 服务器：
- type: "chat" + payload.message  (NOT "text")
- type: "audio" + payload.data (base64) + session_id + is_final
- type: "control"
- type: "ping"
- type: "hello" + auth.token

服务器 → 设备：
- type: "chat.chunk" + payload.content + conv_id  (NOT "text")
- type: "chat.end" + payload.conv_id
- type: "stt.result" + payload.text + session_id + is_final
- type: "audio.ack"
- type: "control.ack"
- type: "error" + payload.code + payload.detail
"""

import asyncio
import json
import base64
import time
import uuid
import logging
from datetime import datetime, timedelta
from typing import Dict, Any, Optional, List

try:
    import websockets
    from aiohttp import web
except ImportError:
    print("请安装依赖: pip install websockets aiohttp")
    exit(1)

logging.basicConfig(
    level=logging.INFO,
    format='[%(asctime)s] %(levelname)s [%(name)s] %(message)s'
)
logger = logging.getLogger("spws-server-v2")


class SPWSv2MockServer:
    """SPWS v2 协议模拟服务器 - 匹配真实服务器"""
    
    # 协议版本
    PROTOCOL_VERSION = "SPWS/1.0"
    
    # 消息类型（设备→服务器）
    MSG_HELLO = "hello"
    MSG_CHAT = "chat"
    MSG_AUDIO = "audio"
    MSG_CONTROL = "control"
    MSG_PING = "ping"
    MSG_PONG = "pong"
    
    # 消息类型（服务器→设备）
    MSG_CHAT_CHUNK = "chat.chunk"
    MSG_CHAT_END = "chat.end"
    MSG_STT_RESULT = "stt.result"
    MSG_AUDIO_ACK = "audio.ack"
    MSG_CONTROL_ACK = "control.ack"
    MSG_ERROR = "error"
    
    # 错误码（与真实服务器一致）
    ERR_INVALID_JSON = "invalid_json"
    ERR_AUTH_FAILED = "auth_failed"
    ERR_CONNECTION_LIMIT = "connection_limit"
    ERR_RATE_LIMIT = "rate_limit"
    ERR_UNKNOWN_TYPE = "unknown_type"
    ERR_INVALID_PAYLOAD = "invalid_payload"
    ERR_NO_CHARACTER = "no_character"
    ERR_STT_UNAVAILABLE = "stt_unavailable"
    ERR_STT_EMPTY = "stt_empty"
    ERR_STT_ERROR = "stt_error"
    ERR_AUDIO_ERROR = "audio_error"
    ERR_CHAT_ERROR = "chat_error"
    ERR_LLM_ERROR = "llm_error"
    ERR_LLM_NOT_CONFIGURED = "llm_not_configured"
    ERR_PROMPT_ERROR = "prompt_error"
    ERR_CONTROL_ERROR = "control_error"
    
    def __init__(self, host: str = '0.0.0.0', http_port: int = 8000, ws_port: int = 8001):
        self.host = host
        self.http_port = http_port
        self.ws_port = ws_port
        
        # 测试凭证
        self.valid_credentials: Dict[str, str] = {
            'test-device-001': 'test-secret-123',
            'esp32s3-001': 'secret-esp32',
            'device-001': 'secret-001',
        }
        
        # 连接状态
        self.connections: Dict[str, Dict[str, Any]] = {}
        self.next_conn_id = 1
        
        # 消息日志
        self.message_log: List[Dict] = []
        
        # 模拟延迟
        self.llm_chunk_delay = 0.05  # 每个字的延迟（秒）
        self.stt_delay = 0.5         # STT 延迟
        
        logger.info("SPWS v2 Mock Server initialized")
        logger.info(f"  Protocol: {self.PROTOCOL_VERSION}")
        logger.info(f"  HTTP Port: {http_port}")
        logger.info(f"  WS Port: {ws_port}")
    
    def mask_sensitive(self, value: str, prefix: int = 8, suffix: int = 4) -> str:
        """脱敏处理"""
        if not value or len(value) <= prefix + suffix:
            return "***"
        return value[:prefix] + "***" + value[-suffix:]
    
    def mask_token(self, token: str) -> str:
        """脱敏 JWT token"""
        return self.mask_sensitive(token, 16, 8)
    
    def mask_secret(self, secret: str) -> str:
        """脱敏密钥"""
        return self.mask_sensitive(secret, 4, 4)
    
    def generate_jwt(self, device_id: str, expires_in_sec: int = 86400) -> str:
        """生成模拟 JWT token"""
        header = json.dumps({"alg": "HS256", "typ": "JWT"})
        now = datetime.now()
        payload = json.dumps({
            "sub": device_id,
            "device_id": device_id,
            "iat": int(now.timestamp()),
            "exp": int((now + timedelta(seconds=expires_in_sec)).timestamp()),
            "type": "device"
        })
        
        h_b64 = base64.urlsafe_b64encode(header.encode()).decode().rstrip('=')
        p_b64 = base64.urlsafe_b64encode(payload.encode()).decode().rstrip('=')
        s_b64 = base64.urlsafe_b64encode(b"mock_signature_v2").decode().rstrip('=')
        
        return f"{h_b64}.{p_b64}.{s_b64}"
    
    def build_message(self, msg_type: str, payload: Dict, 
                      session_id: Optional[str] = None,
                      seq: int = 1) -> Dict:
        """构建标准消息格式"""
        msg_id = f"s-{int(time.time() * 1000)}-{seq}"
        
        msg = {
            "type": msg_type,
            "id": msg_id,
            "ts": int(time.time() * 1000),
            "seq": seq,
            "payload": payload
        }
        
        if session_id:
            msg["session_id"] = session_id
        
        return msg
    
    def build_error(self, code: str, detail: str, 
                    session_id: Optional[str] = None,
                    seq: int = 1) -> Dict:
        """构建错误消息"""
        return self.build_message(
            self.MSG_ERROR,
            {"code": code, "detail": detail},
            session_id,
            seq
        )
    
    def build_chat_chunk(self, content: str, conv_id: str,
                          session_id: Optional[str] = None,
                          seq: int = 1) -> Dict:
        """构建 chat.chunk 消息
        
        注意：服务器使用 `content` 字段，不是 `text`
        """
        payload = {"content": content, "conv_id": conv_id}
        return self.build_message(self.MSG_CHAT_CHUNK, payload, session_id, seq)
    
    def build_chat_end(self, conv_id: str,
                       session_id: Optional[str] = None,
                       seq: int = 1) -> Dict:
        """构建 chat.end 消息"""
        payload = {"conv_id": conv_id}
        return self.build_message(self.MSG_CHAT_END, payload, session_id, seq)
    
    def build_stt_result(self, text: str, is_final: bool = True,
                         session_id: Optional[str] = None,
                         seq: int = 1) -> Dict:
        """构建 stt.result 消息"""
        payload = {
            "text": text,
            "is_final": is_final,
            "status": "final" if is_final else "partial"
        }
        if session_id:
            payload["session_id"] = session_id
        return self.build_message(self.MSG_STT_RESULT, payload, session_id, seq)
    
    def build_audio_ack(self, session_id: str, seq: int = 1) -> Dict:
        """构建 audio.ack 消息"""
        return self.build_message(
            self.MSG_AUDIO_ACK,
            {"session_id": session_id},
            session_id,
            seq
        )
    
    def build_hello_response(self, session_id: str, device_id: str,
                              seq: int = 1) -> Dict:
        """构建 hello 响应消息"""
        return self.build_message(
            self.MSG_HELLO,
            {
                "session_id": session_id,
                "device_id": device_id,
                "protocol_version": self.PROTOCOL_VERSION
            },
            session_id,
            seq
        )
    
    async def handle_device_auth(self, request: web.Request) -> web.Response:
        """处理设备认证请求
        
        POST /api/devices/auth
        Body: {"device_id": "...", "device_secret": "..."}
        
        Response: {"access_token": "JWT", "token_type": "bearer", "expires_in": 86400}
        """
        logger.info(f"[HTTP] POST {request.path}")
        
        try:
            body = await request.json()
            logger.debug(f"[HTTP] Request body: device_id={self.mask_secret(body.get('device_id', ''))}")
        except Exception as e:
            logger.warning(f"[HTTP] Invalid JSON: {e}")
            return web.json_response({
                "error": self.ERR_INVALID_JSON,
                "detail": f"JSON parse error: {e}"
            }, status=400)
        
        device_id = body.get('device_id')
        device_secret = body.get('device_secret')
        
        if not device_id or not device_secret:
            logger.warning(f"[HTTP] Missing credentials")
            return web.json_response({
                "error": self.ERR_AUTH_FAILED,
                "detail": "Missing device_id or device_secret"
            }, status=400)
        
        expected_secret = self.valid_credentials.get(device_id)
        if expected_secret is None:
            logger.warning(f"[HTTP] Unknown device_id: {self.mask_secret(device_id)}")
            return web.json_response({
                "error": self.ERR_AUTH_FAILED,
                "detail": "Invalid device credentials"
            }, status=401)
        
        if device_secret != expected_secret:
            logger.warning(f"[HTTP] Invalid secret for device: {self.mask_secret(device_id)}")
            return web.json_response({
                "error": self.ERR_AUTH_FAILED,
                "detail": "Invalid device credentials"
            }, status=401)
        
        token = self.generate_jwt(device_id)
        response = {
            "access_token": token,
            "token_type": "bearer",
            "expires_in": 86400
        }
        
        logger.info(f"[HTTP] Auth successful for device: {self.mask_secret(device_id)}")
        logger.info(f"[HTTP] Token (masked): {self.mask_token(token)}")
        
        return web.json_response(response)
    
    def validate_message(self, msg: Dict) -> tuple[bool, str, Optional[Dict]]:
        """验证消息格式
        
        返回: (is_valid, error_code, error_detail)
        """
        if not isinstance(msg, dict):
            return False, self.ERR_INVALID_JSON, "Message must be an object"
        
        msg_type = msg.get('type')
        if not msg_type:
            return False, self.ERR_INVALID_PAYLOAD, "Missing 'type' field"
        
        payload = msg.get('payload')
        if not isinstance(payload, dict):
            return False, self.ERR_INVALID_PAYLOAD, "'payload' must be an object"
        
        return True, None, None
    
    async def handle_websocket(self, websocket, path: str):
        """处理 WebSocket 连接"""
        conn_id = f"conn-{self.next_conn_id}"
        self.next_conn_id += 1
        
        session_id = f"session-{int(time.time())}-{uuid.uuid4().hex[:8]}"
        conv_id = f"conv-{uuid.uuid4().hex[:12]}"
        
        logger.info(f"[WS] New connection: {conn_id}, path: {path}")
        
        # 从 URL 提取 token (真实服务器支持这种方式)
        token_from_url = None
        if '?' in path:
            query = path.split('?')[1]
            for pair in query.split('&'):
                if '=' in pair:
                    k, v = pair.split('=', 1)
                    if k == 'token':
                        token_from_url = v
                        break
        
        if token_from_url:
            logger.info(f"[WS] Token from URL (masked): {self.mask_token(token_from_url)}")
        
        conn_data = {
            'conn_id': conn_id,
            'session_id': session_id,
            'conv_id': conv_id,
            'device_id': None,
            'authenticated': False,
            'token': token_from_url,
            'audio_buffer': [],
            'seq_counter': 1,
        }
        
        self.connections[conn_id] = conn_data
        
        try:
            async for raw_msg in websocket:
                try:
                    msg = json.loads(raw_msg)
                    msg_type = msg.get('type', 'unknown')
                    
                    # 记录日志（脱敏）
                    log_msg = msg.copy()
                    if 'payload' in log_msg and isinstance(log_msg['payload'], dict):
                        payload = log_msg['payload']
                        if 'token' in payload:
                            payload['token'] = self.mask_token(payload['token'])
                        if 'data' in payload:
                            payload['data'] = f"[base64 data, len={len(payload.get('data',''))}]"
                    
                    logger.info(f"[WS] [{conn_id}] RX: type={msg_type}")
                    logger.debug(f"[WS] [{conn_id}] RX payload: {json.dumps(log_msg.get('payload', {}), ensure_ascii=False)}")
                    
                    # 验证消息格式
                    valid, err_code, err_detail = self.validate_message(msg)
                    if not valid:
                        logger.warning(f"[WS] [{conn_id}] Invalid message: {err_code}")
                        err_msg = self.build_error(err_code, err_detail, session_id, conn_data['seq_counter'])
                        conn_data['seq_counter'] += 1
                        await websocket.send(json.dumps(err_msg))
                        continue
                    
                    payload = msg.get('payload', {})
                    
                    # 处理不同消息类型
                    if msg_type == self.MSG_HELLO:
                        await self._handle_hello(websocket, msg, payload, conn_data)
                    
                    elif msg_type == self.MSG_CHAT:
                        await self._handle_chat(websocket, msg, payload, conn_data)
                    
                    elif msg_type == self.MSG_AUDIO:
                        await self._handle_audio(websocket, msg, payload, conn_data)
                    
                    elif msg_type == self.MSG_PING:
                        await self._handle_ping(websocket, msg, payload, conn_data)
                    
                    else:
                        logger.warning(f"[WS] [{conn_id}] Unknown message type: {msg_type}")
                        err_msg = self.build_error(
                            self.ERR_UNKNOWN_TYPE,
                            f"Unknown message type: {msg_type}",
                            session_id,
                            conn_data['seq_counter']
                        )
                        conn_data['seq_counter'] += 1
                        await websocket.send(json.dumps(err_msg))
                
                except json.JSONDecodeError as e:
                    logger.warning(f"[WS] [{conn_id}] JSON parse error: {e}")
                    err_msg = self.build_error(
                        self.ERR_INVALID_JSON,
                        f"JSON parse error: {e}",
                        session_id,
                        conn_data['seq_counter']
                    )
                    conn_data['seq_counter'] += 1
                    await websocket.send(json.dumps(err_msg))
                
                except Exception as e:
                    logger.error(f"[WS] [{conn_id}] Error handling message: {e}", exc_info=True)
                    err_msg = self.build_error(
                        self.ERR_CHAT_ERROR,
                        f"Internal error: {e}",
                        session_id,
                        conn_data['seq_counter']
                    )
                    conn_data['seq_counter'] += 1
                    await websocket.send(json.dumps(err_msg))
        
        except websockets.exceptions.ConnectionClosed:
            logger.info(f"[WS] [{conn_id}] Connection closed")
        finally:
            if conn_id in self.connections:
                del self.connections[conn_id]
            logger.info(f"[WS] [{conn_id}] Cleaned up")
    
    async def _handle_hello(self, websocket, msg, payload, conn_data):
        """处理 hello 消息"""
        device_id = payload.get('device_id')
        auth_payload = payload.get('auth', {})
        token_from_hello = auth_payload.get('token') if isinstance(auth_payload, dict) else None
        
        conn_data['device_id'] = device_id
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Hello received: device_id={self.mask_secret(device_id or 'none')}")
        
        # 检查认证（URL token 或 hello token）
        token = conn_data.get('token') or token_from_hello
        if token:
            conn_data['authenticated'] = True
            logger.info(f"[WS] [{conn_data['conn_id']}] Authenticated via token")
        
        # 发送 hello 响应
        response = self.build_hello_response(
            session_id=conn_data['session_id'],
            device_id=device_id or 'unknown',
            seq=conn_data['seq_counter']
        )
        conn_data['seq_counter'] += 1
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Sending hello response")
        await websocket.send(json.dumps(response))
    
    async def _handle_chat(self, websocket, msg, payload, conn_data):
        """处理 chat 消息
        
        服务器期望格式：
        {
            "type": "chat",
            "payload": {
                "message": "用户输入的文本",  // 注意：是 message，不是 text
                "turn_id": "可选的 turn_id"
            }
        }
        """
        message = payload.get('message')
        
        # 兼容性检查：检查是否使用旧格式
        if message is None and payload.get('text'):
            logger.warning(f"[WS] [{conn_data['conn_id']}] Using OLD format: 'text' instead of 'message'")
            logger.warning(f"[WS] [{conn_data['conn_id']}] Server expects: payload.message, got: payload.text")
            message = payload.get('text')
        
        if not message:
            logger.warning(f"[WS] [{conn_data['conn_id']}] Chat message missing 'message' field")
            err_msg = self.build_error(
                self.ERR_INVALID_PAYLOAD,
                "Chat message must have 'payload.message' field",
                conn_data['session_id'],
                conn_data['seq_counter']
            )
            conn_data['seq_counter'] += 1
            await websocket.send(json.dumps(err_msg))
            return
        
        turn_id = payload.get('turn_id', 'turn-001')
        session_id = conn_data['session_id']
        conv_id = conn_data['conv_id']
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Chat: '{message}' (turn_id={turn_id})")
        
        # 1. 发送 STT 结果（模拟用户语音已经被识别）
        # 注意：真实服务器中，STT 结果通常在音频结束时发送
        # 这里为了测试，在收到 chat 消息时模拟
        stt_msg = self.build_stt_result(
            text=message,
            is_final=True,
            session_id=session_id,
            seq=conn_data['seq_counter']
        )
        conn_data['seq_counter'] += 1
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Sending stt.result: '{message}'")
        await websocket.send(json.dumps(stt_msg))
        
        # 2. 模拟 LLM 思考延迟
        await asyncio.sleep(0.3)
        
        # 3. 生成 LLM 回复（流式）
        ai_response = f"收到您的消息：{message}。这是一个模拟的 AI 回复，用于测试协议兼容性。"
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Sending chat.chunk stream (len={len(ai_response)})")
        
        seq = conn_data['seq_counter']
        for i, char in enumerate(ai_response):
            chunk_msg = self.build_chat_chunk(
                content=char,  # 注意：是 content，不是 text
                conv_id=conv_id,
                session_id=session_id,
                seq=seq
            )
            seq += 1
            
            await websocket.send(json.dumps(chunk_msg))
            logger.debug(f"[WS] [{conn_data['conn_id']}] chat.chunk [{i+1}/{len(ai_response)}]: '{char}'")
            
            await asyncio.sleep(self.llm_chunk_delay)
        
        conn_data['seq_counter'] = seq
        
        # 4. 发送 chat.end 表示 LLM 结束
        end_msg = self.build_chat_end(
            conv_id=conv_id,
            session_id=session_id,
            seq=conn_data['seq_counter']
        )
        conn_data['seq_counter'] += 1
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Sending chat.end (conv_id={conv_id})")
        await websocket.send(json.dumps(end_msg))
        
        logger.info(f"[WS] [{conn_data['conn_id']}] Chat response complete")
    
    async def _handle_audio(self, websocket, msg, payload, conn_data):
        """处理 audio 消息
        
        服务器期望格式：
        {
            "type": "audio",
            "payload": {
                "data": "base64编码的音频数据",
                "session_id": "会话ID",
                "is_final": true/false  // 是否最后一帧
            }
        }
        """
        data_b64 = payload.get('data')
        session_id = payload.get('session_id', conn_data['session_id'])
        is_final = payload.get('is_final', False)
        
        if not data_b64:
            logger.warning(f"[WS] [{conn_data['conn_id']}] Audio message missing 'data' field")
            err_msg = self.build_error(
                self.ERR_INVALID_PAYLOAD,
                "Audio message must have 'payload.data' field (base64 encoded)",
                session_id,
                conn_data['seq_counter']
            )
            conn_data['seq_counter'] += 1
            await websocket.send(json.dumps(err_msg))
            return
        
        # 验证 base64
        try:
            audio_data = base64.b64decode(data_b64)
            logger.info(f"[WS] [{conn_data['conn_id']}] Audio received: {len(audio_data)} bytes, is_final={is_final}")
        except Exception as e:
            logger.warning(f"[WS] [{conn_data['conn_id']}] Invalid base64: {e}")
            err_msg = self.build_error(
                self.ERR_AUDIO_ERROR,
                f"Invalid base64 data: {e}",
                session_id,
                conn_data['seq_counter']
            )
            conn_data['seq_counter'] += 1
            await websocket.send(json.dumps(err_msg))
            return
        
        # 发送 audio.ack 确认
        ack_msg = self.build_audio_ack(
            session_id=session_id,
            seq=conn_data['seq_counter']
        )
        conn_data['seq_counter'] += 1
        
        logger.debug(f"[WS] [{conn_data['conn_id']}] Sending audio.ack")
        await websocket.send(json.dumps(ack_msg))
        
        # 缓存音频数据
        conn_data['audio_buffer'].append(audio_data)
        
        # 如果是最后一帧，模拟 STT 识别
        if is_final:
            total_bytes = sum(len(b) for b in conn_data['audio_buffer'])
            logger.info(f"[WS] [{conn_data['conn_id']}] Audio complete: {total_bytes} bytes total")
            
            # 模拟 STT 延迟
            await asyncio.sleep(self.stt_delay)
            
            # 模拟 STT 结果
            stt_text = "这是模拟的语音识别结果"
            stt_msg = self.build_stt_result(
                text=stt_text,
                is_final=True,
                session_id=session_id,
                seq=conn_data['seq_counter']
            )
            conn_data['seq_counter'] += 1
            
            logger.info(f"[WS] [{conn_data['conn_id']}] Sending stt.result: '{stt_text}'")
            await websocket.send(json.dumps(stt_msg))
            
            # 清空缓冲区
            conn_data['audio_buffer'] = []
    
    async def _handle_ping(self, websocket, msg, payload, conn_data):
        """处理 ping 消息"""
        nonce = payload.get('nonce', '')
        
        logger.debug(f"[WS] [{conn_data['conn_id']}] Ping received, nonce={nonce}")
        
        # 发送 pong 响应
        pong_msg = self.build_message(
            self.MSG_PONG,
            {"nonce": nonce} if nonce else {},
            conn_data['session_id'],
            conn_data['seq_counter']
        )
        conn_data['seq_counter'] += 1
        
        logger.debug(f"[WS] [{conn_data['conn_id']}] Sending pong")
        await websocket.send(json.dumps(pong_msg))
    
    async def start(self):
        """启动服务器"""
        print("\n" + "=" * 70)
        print("  SPWS v2 Protocol Mock Server")
        print("  (Matches real server code from 01yun)")
        print("=" * 70)
        
        print(f"\n📡 服务器地址:")
        print(f"   HTTP API:  http://{self.host}:{self.http_port}")
        print(f"   WebSocket: ws://{self.host}:{self.ws_port}/ws")
        
        print(f"\n🔑 测试凭证 (device_id / device_secret):")
        for dev_id, secret in self.valid_credentials.items():
            print(f"   '{dev_id}' / '{secret}'")
        
        print(f"\n📋 支持的消息类型 (设备 → 服务器):")
        print(f"   type: 'hello'    - 握手认证 (payload.auth.token)")
        print(f"   type: 'chat'     - 文本消息 (payload.message, NOT 'text')")
        print(f"   type: 'audio'    - 音频消息 (payload.data base64)")
        print(f"   type: 'ping'     - 心跳")
        
        print(f"\n📋 服务器发送的消息类型 (服务器 → 设备):")
        print(f"   type: 'chat.chunk'  - LLM 流式输出 (payload.content, NOT 'text')")
        print(f"   type: 'chat.end'    - LLM 结束")
        print(f"   type: 'stt.result'  - STT 识别结果")
        print(f"   type: 'audio.ack'   - 音频确认")
        print(f"   type: 'error'       - 错误消息")
        
        print(f"\n⚠️  重要协议差异 (注意这些是真实服务器的期望！):")
        print(f"   ❌ 旧格式: type='text', payload.text")
        print(f"   ✅ 新格式: type='chat', payload.message")
        print(f"   ❌ 旧格式: type='llm', payload.text")
        print(f"   ✅ 新格式: type='chat.chunk', payload.content + type='chat.end'")
        print(f"   ❌ 旧格式: type='stt'")
        print(f"   ✅ 新格式: type='stt.result'")
        
        print(f"\n🔧 API 端点:")
        print(f"   POST http://{self.host}:{self.http_port}/api/devices/auth")
        print(f"   WS   ws://{self.host}:{self.ws_port}/ws?token=<JWT>")
        
        print("\n" + "=" * 70)
        print("  服务器运行中，按 Ctrl+C 停止")
        print("=" * 70 + "\n")
        
        # HTTP 服务器
        app = web.Application()
        app.router.add_post('/api/devices/auth', self.handle_device_auth)
        
        runner = web.AppRunner(app)
        await runner.setup()
        http_site = web.TCPSite(runner, self.host, self.http_port)
        await http_site.start()
        
        logger.info(f"HTTP server running on http://{self.host}:{self.http_port}")
        
        # WebSocket 服务器
        ws_server = await websockets.serve(
            self.handle_websocket,
            self.host,
            self.ws_port
        )
        
        logger.info(f"WebSocket server running on ws://{self.host}:{self.ws_port}")
        
        await asyncio.Future()  # 永远运行


def run_server():
    """运行服务器"""
    server = SPWSv2MockServer()
    try:
        asyncio.run(server.start())
    except KeyboardInterrupt:
        print("\n\n服务器已停止")


if __name__ == '__main__':
    run_server()
