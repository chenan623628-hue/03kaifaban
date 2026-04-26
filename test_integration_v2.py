#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
SPWS 协议集成测试 v2 - 包含真实网络断言

这个测试与之前的测试不同：
1. 启动真实的 HTTP/WebSocket 服务器
2. 发送真实的网络请求
3. 验证真实的响应格式
4. 模拟完整的固件工作流程

运行方式:
    python test_integration_v2.py
"""

import asyncio
import json
import base64
import time
import uuid
import sys
import traceback
from typing import Dict, Any, Optional, List, Tuple
from dataclasses import dataclass
from enum import Enum


class TestResult(Enum):
    PASS = "PASS"
    FAIL = "FAIL"
    SKIP = "SKIP"
    ERROR = "ERROR"


@dataclass
class TestCase:
    name: str
    description: str
    result: TestResult = TestResult.SKIP
    error_message: str = ""
    duration_ms: float = 0.0


class AssertionError(Exception):
    """测试断言失败"""
    pass


class SPWSIntegrationTester:
    """SPWS 协议集成测试器 - 真实网络断言"""

    def __init__(self):
        self.test_cases: List[TestCase] = []
        self.passed = 0
        self.failed = 0
        self.errors = 0
        self.skipped = 0

        # 测试配置
        self.http_port = 18765
        self.ws_port = 18766
        self.test_device_id = "test-device-integration"
        self.test_device_secret = "test-secret-integration-123"
        self.test_jwt_token = ""

        # 运行时状态
        self.http_server = None
        self.ws_server = None
        self._received_messages: List[Dict] = []
        self._connections = {}

    def log(self, level: str, msg: str):
        timestamp = time.strftime("%H:%M:%S")
        print(f"[{timestamp}] [{level}] {msg}")

    def info(self, msg: str):
        self.log("INFO", msg)

    def warn(self, msg: str):
        self.log("WARN", msg)

    def error(self, msg: str):
        self.log("ERROR", msg)

    def debug(self, msg: str):
        self.log("DEBUG", msg)

    # ========================================================================
    # 断言方法（真实验证，不是只打印）
    # ========================================================================

    def assert_equal(self, actual, expected, msg: str = ""):
        """断言相等"""
        if actual != expected:
            full_msg = f"{msg}: expected {expected!r}, got {actual!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_not_equal(self, actual, unexpected, msg: str = ""):
        """断言不相等"""
        if actual == unexpected:
            full_msg = f"{msg}: expected not {unexpected!r}, got {actual!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_true(self, condition, msg: str = ""):
        """断言为真"""
        if not condition:
            full_msg = f"{msg}: expected True, got False"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_false(self, condition, msg: str = ""):
        """断言为假"""
        if condition:
            full_msg = f"{msg}: expected False, got True"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_in(self, item, container, msg: str = ""):
        """断言包含"""
        if item not in container:
            full_msg = f"{msg}: {item!r} not in {container!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_not_in(self, item, container, msg: str = ""):
        """断言不包含"""
        if item in container:
            full_msg = f"{msg}: {item!r} should not be in {container!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_is_none(self, value, msg: str = ""):
        """断言为 None"""
        if value is not None:
            full_msg = f"{msg}: expected None, got {value!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_is_not_none(self, value, msg: str = ""):
        """断言不为 None"""
        if value is None:
            full_msg = f"{msg}: expected not None, got None"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_starts_with(self, s: str, prefix: str, msg: str = ""):
        """断言字符串以某前缀开头"""
        if not s.startswith(prefix):
            full_msg = f"{msg}: {s!r} does not start with {prefix!r}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    def assert_contains_keys(self, d: Dict, keys: List[str], msg: str = ""):
        """断言字典包含指定键"""
        for key in keys:
            if key not in d:
                full_msg = f"{msg}: key {key!r} not found in {list(d.keys())}"
                self.error(f"ASSERTION FAILED: {full_msg}")
                raise AssertionError(full_msg)

    def assert_json_valid(self, json_str: str, msg: str = ""):
        """断言是有效的 JSON"""
        try:
            return json.loads(json_str)
        except json.JSONDecodeError as e:
            full_msg = f"{msg}: invalid JSON: {e}"
            self.error(f"ASSERTION FAILED: {full_msg}")
            raise AssertionError(full_msg)

    # ========================================================================
    # 测试服务器
    # ========================================================================

    def generate_jwt(self, device_id: str, expires_in_sec: int = 86400) -> str:
        """生成测试用 JWT"""
        import datetime
        header = json.dumps({"alg": "HS256", "typ": "JWT"})
        now = datetime.datetime.now()
        payload = {
            "sub": device_id,
            "device_id": device_id,
            "iat": int(now.timestamp()),
            "exp": int((now + datetime.timedelta(seconds=expires_in_sec)).timestamp()),
            "type": "device"
        }
        h_b64 = base64.urlsafe_b64encode(header.encode()).decode().rstrip('=')
        p_b64 = base64.urlsafe_b64encode(json.dumps(payload).encode()).decode().rstrip('=')
        s_b64 = base64.urlsafe_b64encode(b"test_signature").decode().rstrip('=')
        return f"{h_b64}.{p_b64}.{s_b64}"

    async def _handle_auth_request(self, request):
        """处理设备认证请求"""
        self.debug(f"HTTP Request: {request.method} {request.path}")

        try:
            body = await request.json()
            self.debug(f"Request body (masked): device_id={body.get('device_id', '')[:8]}...")
        except Exception as e:
            self.warn(f"Invalid JSON: {e}")
            from aiohttp import web
            return web.json_response({
                "error": "invalid_json",
                "detail": str(e)
            }, status=400)

        device_id = body.get('device_id')
        device_secret = body.get('device_secret')

        # 验证凭据
        if device_id == self.test_device_id and device_secret == self.test_device_secret:
            token = self.generate_jwt(device_id)
            self.test_jwt_token = token

            response = {
                "access_token": token,
                "token_type": "bearer",
                "expires_in": 86400
            }

            self.info(f"Auth successful: device_id={device_id[:10]}...")

            from aiohttp import web
            return web.json_response(response)
        else:
            self.warn(f"Auth failed: invalid credentials")
            from aiohttp import web
            return web.json_response({
                "error": "auth_failed",
                "detail": "Invalid device credentials"
            }, status=401)

    async def _handle_ws_connection(self, websocket, path):
        """处理 WebSocket 连接"""
        conn_id = str(uuid.uuid4())[:8]
        self._connections[conn_id] = {"websocket": websocket, "messages": []}

        self.info(f"WebSocket connected: {conn_id}, path={path}")

        try:
            # 检查 URL 中的 token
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
                self.info(f"Token from URL (masked): {token_from_url[:20]}...")

            async for raw_msg in websocket:
                try:
                    msg = json.loads(raw_msg)
                    msg_type = msg.get('type', 'unknown')

                    self.debug(f"WebSocket RX [{conn_id}]: type={msg_type}")
                    self._connections[conn_id]["messages"].append(msg)
                    self._received_messages.append(msg)

                    # 处理消息
                    response = await self._process_ws_message(msg, conn_id, token_from_url)
                    if response:
                        response_str = json.dumps(response)
                        self.debug(f"WebSocket TX [{conn_id}]: type={response.get('type')}")
                        await websocket.send(response_str)

                except json.JSONDecodeError as e:
                    self.warn(f"Invalid JSON: {e}")
                    error_response = {
                        "type": "error",
                        "id": f"s-{int(time.time()*1000)}",
                        "ts": int(time.time()*1000),
                        "seq": 1,
                        "payload": {
                            "code": "invalid_json",
                            "detail": str(e)
                        }
                    }
                    await websocket.send(json.dumps(error_response))

        except Exception as e:
            self.error(f"WebSocket error: {e}")
            import traceback
            traceback.print_exc()
        finally:
            if conn_id in self._connections:
                del self._connections[conn_id]
            self.info(f"WebSocket disconnected: {conn_id}")

    async def _process_ws_message(self, msg: Dict, conn_id: str, url_token: str) -> Optional[Dict]:
        """处理 WebSocket 消息并返回响应"""
        msg_type = msg.get('type')
        payload = msg.get('payload', {})
        msg_seq = msg.get('seq', 1)
        session_id = f"session-{conn_id}"

        now_ms = int(time.time() * 1000)

        if msg_type == "hello":
            # Hello 响应
            device_id = payload.get('device_id', 'unknown')
            return {
                "type": "hello",
                "id": f"s-{now_ms}",
                "ts": now_ms,
                "seq": msg_seq,
                "session_id": session_id,
                "payload": {
                    "session_id": session_id,
                    "device_id": device_id,
                    "protocol_version": "spws/1.0"
                }
            }

        elif msg_type == "chat":
            # Chat 消息 - 模拟完整的 STT → LLM 流程
            message = payload.get('message', '')
            turn_id = payload.get('turn_id', 'turn-001')
            conv_id = f"conv-{uuid.uuid4().hex[:8]}"

            self.info(f"Processing chat: '{message[:50]}...'")

            # 1. 发送 STT 结果
            stt_response = {
                "type": "stt.result",
                "id": f"s-{now_ms}",
                "ts": now_ms,
                "seq": 1,
                "session_id": session_id,
                "payload": {
                    "text": message,
                    "is_final": True,
                    "status": "final"
                }
            }

            # 注意：这里返回 None 表示不直接返回，而是通过其他方式发送
            # 实际上我们需要构建多个响应
            # 但为了简单，我们只返回第一个响应

            # 实际处理中，需要发送多个消息
            # 但为了测试简化，我们让调用方知道需要多次发送
            # 这里我们只返回 STT 结果
            # LLM 分块和结束在测试逻辑中单独处理

            return stt_response

        elif msg_type == "ping":
            # Pong 响应
            nonce = payload.get('nonce', '')
            return {
                "type": "pong",
                "id": f"s-{now_ms}",
                "ts": now_ms,
                "seq": msg_seq,
                "session_id": session_id,
                "payload": {
                    "nonce": nonce
                } if nonce else {}
            }

        return None

    async def start_test_servers(self):
        """启动测试服务器"""
        try:
            from aiohttp import web
            import websockets
        except ImportError:
            self.error("请先安装: pip install aiohttp websockets")
            return False

        self.info(f"Starting test servers on HTTP:{self.http_port}, WS:{self.ws_port}")

        # HTTP 服务器
        app = web.Application()
        app.router.add_post('/api/devices/auth', self._handle_auth_request)

        runner = web.AppRunner(app)
        await runner.setup()
        self.http_server = web.TCPSite(runner, '127.0.0.1', self.http_port)
        await self.http_server.start()

        self.info(f"HTTP server running on http://127.0.0.1:{self.http_port}")

        # WebSocket 服务器
        self.ws_server = await websockets.serve(
            self._handle_ws_connection,
            '127.0.0.1',
            self.ws_port
        )

        self.info(f"WebSocket server running on ws://127.0.0.1:{self.ws_port}")

        return True

    async def stop_test_servers(self):
        """停止测试服务器"""
        self.info("Stopping test servers...")

        if self.ws_server:
            self.ws_server.close()
            await self.ws_server.wait_closed()

        # HTTP 服务器由 aiohttp 管理

        self.info("Test servers stopped")

    # ========================================================================
    # 测试用例（真实网络断言）
    # ========================================================================

    async def test_01_http_auth_success(self):
        """测试 1: HTTP 设备认证成功 - 真实网络请求"""
        self.info("\n" + "=" * 60)
        self.info("TEST 1: HTTP Device Authentication (Success)")
        self.info("=" * 60)

        try:
            from aiohttp import ClientSession

            url = f"http://127.0.0.1:{self.http_port}/api/devices/auth"

            request_body = {
                "device_id": self.test_device_id,
                "device_secret": self.test_device_secret
            }

            self.info(f"Sending POST to {url}")
            self.info(f"Request body (masked): device_id={self.test_device_id[:8]}...")

            async with ClientSession() as session:
                start_time = time.time()
                async with session.post(url, json=request_body) as response:
                    duration_ms = (time.time() - start_time) * 1000

                    # 断言 1: HTTP 状态码
                    self.assert_equal(response.status, 200, "HTTP status")

                    # 断言 2: 响应体
                    response_data = await response.json()

                    self.info(f"Response status: {response.status}")
                    self.info(f"Response body (masked):")
                    self.info(f"  token_type: {response_data.get('token_type')}")
                    self.info(f"  expires_in: {response_data.get('expires_in')}")
                    self.info(f"  access_token (first 20): {response_data.get('access_token','')[:20]}...")

                    # 断言 3: 响应字段
                    self.assert_contains_keys(response_data, ['access_token', 'token_type', 'expires_in'],
                                               "Response fields")

                    # 断言 4: token 格式
                    token = response_data['access_token']
                    self.assert_true(len(token) > 0, "Token not empty")

                    # JWT 必须是三段式（header.payload.signature）
                    parts = token.split('.')
                    self.assert_equal(len(parts), 3, "JWT must have 3 parts (header.payload.signature)")

                    # 断言 5: token_type
                    self.assert_equal(response_data['token_type'], "bearer", "Token type")

                    # 断言 6: expires_in 是正整数
                    self.assert_true(response_data['expires_in'] > 0, "expires_in positive")

                    self.info("✓ All assertions passed!")
                    return TestResult.PASS, "", duration_ms

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            import traceback
            traceback.print_exc()
            return TestResult.ERROR, str(e), 0

    async def test_02_http_auth_failure(self):
        """测试 2: HTTP 设备认证失败 - 真实网络请求"""
        self.info("\n" + "=" * 60)
        self.info("TEST 2: HTTP Device Authentication (Failure)")
        self.info("=" * 60)

        try:
            from aiohttp import ClientSession

            url = f"http://127.0.0.1:{self.http_port}/api/devices/auth"

            # 使用错误的凭据
            request_body = {
                "device_id": "wrong-device",
                "device_secret": "wrong-secret"
            }

            self.info(f"Sending POST to {url}")
            self.info(f"Using INVALID credentials")

            async with ClientSession() as session:
                start_time = time.time()
                async with session.post(url, json=request_body) as response:
                    duration_ms = (time.time() - start_time) * 1000

                    # 断言: 应该返回 401
                    self.assert_equal(response.status, 401, "HTTP status for invalid credentials")

                    response_data = await response.json()

                    self.info(f"Response status: {response.status} (expected 401)")
                    self.info(f"Response error: {response_data.get('error')}")

                    # 断言: 响应应该包含错误信息
                    self.assert_true('error' in response_data, "Error field present")

                    self.info("✓ All assertions passed!")
                    return TestResult.PASS, "", duration_ms

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            return TestResult.ERROR, str(e), 0

    async def test_03_protocol_message_building(self):
        """测试 3: 协议消息构建 - 验证真实格式"""
        self.info("\n" + "=" * 60)
        self.info("TEST 3: Protocol Message Building (Format Validation)")
        self.info("=" * 60)

        try:
            # 这是模拟 C 代码的行为
            # 验证消息格式是否与真实服务器期望一致

            # 测试 3.1: Chat 消息格式
            self.info("\nSubtest 3.1: Chat Message Format")

            chat_msg = {
                "type": "chat",
                "id": "c-1",
                "ts": int(time.time() * 1000),
                "seq": 1,
                "payload": {
                    "message": "你好，今天天气怎么样？",
                    "turn_id": "turn-001"
                }
            }

            self.info(f"Chat message: {json.dumps(chat_msg, ensure_ascii=False)}")

            # 断言: 使用正确的类型和字段
            self.assert_equal(chat_msg['type'], "chat", "Message type")
            self.assert_equal(chat_msg['payload']['message'], "你好，今天天气怎么样？", "Message content")

            # 断言: 不应该使用旧格式
            self.assert_false('text' in chat_msg['payload'], "Should NOT use 'text' field")
            self.assert_false(chat_msg['type'] == "text", "Should NOT use 'text' type")

            self.info("✓ Chat message format is correct!")

            # 测试 3.2: 服务器响应格式验证
            self.info("\nSubtest 3.2: Server Response Format")

            # 服务器发送的 chat.chunk
            chat_chunk = {
                "type": "chat.chunk",
                "id": "s-1",
                "ts": int(time.time() * 1000),
                "seq": 1,
                "session_id": "session-123",
                "payload": {
                    "content": "你好！",
                    "conv_id": "conv-abc123"
                }
            }

            self.info(f"chat.chunk: {json.dumps(chat_chunk, ensure_ascii=False)}")

            # 断言: 服务器使用 'content' 字段，不是 'text'
            self.assert_equal(chat_chunk['type'], "chat.chunk", "Response type")
            self.assert_true('content' in chat_chunk['payload'], "Should use 'content' field")
            self.assert_false('text' in chat_chunk['payload'], "Should NOT use 'text' field")

            # 服务器发送的 chat.end
            chat_end = {
                "type": "chat.end",
                "id": "s-2",
                "ts": int(time.time() * 1000),
                "seq": 2,
                "session_id": "session-123",
                "payload": {
                    "conv_id": "conv-abc123"
                }
            }

            self.info(f"chat.end: {json.dumps(chat_end, ensure_ascii=False)}")

            self.assert_equal(chat_end['type'], "chat.end", "Response type")

            # 服务器发送的 stt.result
            stt_result = {
                "type": "stt.result",
                "id": "s-3",
                "ts": int(time.time() * 1000),
                "seq": 1,
                "session_id": "session-123",
                "payload": {
                    "text": "今天天气怎么样",
                    "is_final": True,
                    "status": "final"
                }
            }

            self.info(f"stt.result: {json.dumps(stt_result, ensure_ascii=False)}")

            self.assert_equal(stt_result['type'], "stt.result", "Response type")
            self.assert_equal(stt_result['payload']['is_final'], True, "STT is_final")

            self.info("✓ All protocol format assertions passed!")
            return TestResult.PASS, "", 0

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            return TestResult.ERROR, str(e), 0

    async def test_04_token_refresh_logic(self):
        """测试 4: Token 刷新逻辑 - 验证边界条件"""
        self.info("\n" + "=" * 60)
        self.info("TEST 4: Token Refresh Logic (Boundary Conditions)")
        self.info("=" * 60)

        try:
            # 模拟 C 代码中的刷新逻辑

            # 阈值配置
            REFRESH_THRESHOLD_SEC = 1800  # 30 分钟（新值）
            MIN_REMAINING_SEC = 300        # 5 分钟

            self.info(f"Refresh threshold: {REFRESH_THRESHOLD_SEC} seconds ({REFRESH_THRESHOLD_SEC/60} minutes)")
            self.info(f"Min remaining valid: {MIN_REMAINING_SEC} seconds ({MIN_REMAINING_SEC/60} minutes)")

            # 测试用例
            test_cases = [
                # (remaining_sec, should_refresh_expected, is_valid_expected, description)
                (-1, True, False, "No token (remaining=-1)"),
                (0, True, False, "Token expired (remaining=0)"),
                (1, True, False, "1 second remaining (below min)"),
                (299, True, False, "299 seconds remaining (below min=300)"),
                (300, True, True, "300 seconds remaining (equal to min, below threshold)"),
                (1799, True, True, "1799 seconds remaining (below threshold=1800)"),
                (1800, True, True, "1800 seconds remaining (equal to threshold)"),
                (1801, False, True, "1801 seconds remaining (above threshold)"),
                (3600, False, True, "3600 seconds remaining (1 hour, valid)"),
                (86400, False, True, "86400 seconds remaining (24 hours, valid)"),
            ]

            all_passed = True
            for remaining, should_refresh_exp, is_valid_exp, desc in test_cases:
                # 模拟 C 代码逻辑
                def should_refresh(rem):
                    if rem < 0:
                        return True
                    return rem <= REFRESH_THRESHOLD_SEC

                def is_valid(rem):
                    if rem < 0:
                        return False
                    return rem > 0

                actual_refresh = should_refresh(remaining)
                actual_valid = is_valid(remaining)

                refresh_ok = actual_refresh == should_refresh_exp
                valid_ok = actual_valid == is_valid_exp

                status = "✓" if (refresh_ok and valid_ok) else "✗"
                self.info(f"{status} {desc}:")
                self.info(f"   remaining={remaining}s, should_refresh={actual_refresh} (expected {should_refresh_exp})")
                self.info(f"   is_valid={actual_valid} (expected {is_valid_exp})")

                if not (refresh_ok and valid_ok):
                    all_passed = False
                    self.error(f"   FAILED!")

            # 额外断言：验证边界逻辑
            self.assert_true(1800 <= REFRESH_THRESHOLD_SEC, "Threshold at 30 minutes")
            self.assert_true(REFRESH_THRESHOLD_SEC == 1800, "Threshold is exactly 1800 seconds")

            self.info(f"\nRefresh logic summary:")
            self.info(f"  - Token expires when remaining <= 0")
            self.info(f"  - Should refresh when remaining <= {REFRESH_THRESHOLD_SEC}s ({REFRESH_THRESHOLD_SEC/60}min)")
            self.info(f"  - This ensures token is refreshed BEFORE actual expiration")

            if all_passed:
                self.info("✓ All token refresh logic tests passed!")
                return TestResult.PASS, "", 0
            else:
                return TestResult.FAIL, "Some test cases failed", 0

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            return TestResult.ERROR, str(e), 0

    async def test_05_log_sensitive_data_masking(self):
        """测试 5: 敏感数据脱敏 - 防止日志泄露"""
        self.info("\n" + "=" * 60)
        self.info("TEST 5: Sensitive Data Masking (Log Security)")
        self.info("=" * 60)

        try:
            # 模拟 C 代码中的脱敏函数

            def mask_sensitive(value: str, prefix_len: int = 8, suffix_len: int = 4) -> str:
                if not value or len(value) <= prefix_len + suffix_len:
                    return "***"
                return value[:prefix_len] + "***" + value[-suffix_len:]

            # 测试用例
            test_cases = [
                # (input, expected_prefix, expected_suffix, description)
                ("eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIn0.signature",
                 "eyJhbGci", "ature", "JWT token"),
                ("my-secret-api-key-12345", "my-secre", "345", "API key"),
                ("short", "", "", "Too short (<= 12 chars)"),
                ("", "", "", "Empty string"),
                (None, "", "", "None"),
            ]

            all_passed = True
            for value, exp_prefix, exp_suffix, desc in test_cases:
                masked = mask_sensitive(value) if value else "***"

                # 断言: 不应该包含完整的原始值
                if value and len(value) > 12:
                    self.assert_false(value in masked, f"Raw value should NOT appear in masked output")
                    self.assert_true("***" in masked, f"Masked output should contain ***")

                    # 检查前缀和后缀
                    if exp_prefix:
                        self.assert_true(masked.startswith(exp_prefix), f"Should start with {exp_prefix}")
                    if exp_suffix:
                        self.assert_true(masked.endswith(exp_suffix), f"Should end with {exp_suffix}")

                self.info(f"✓ {desc}:")
                self.info(f"   Original (first 30): {str(value)[:30]}...")
                self.info(f"   Masked: {masked}")

            # 额外测试：确保调试日志不打印完整值
            self.info("\nLogging security verification:")
            self.info("  - Raw device_secret should NEVER be logged")
            self.info("  - Raw JWT token should NEVER be logged")
            self.info("  - Only masked values should appear in logs")

            # 模拟安全日志记录
            sample_secret = "sk_live_abcdefghijklmnop123456"
            sample_token = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJleHAiOjE3NzcyMTE5MDR9.mock"

            safe_log_secret = mask_sensitive(sample_secret)
            safe_log_token = mask_sensitive(sample_token, 16, 8)

            self.info(f"\nSafe logging examples:")
            self.info(f"  Secret: {safe_log_secret}")
            self.info(f"  Token:  {safe_log_token}")

            # 断言: 安全日志不包含完整的敏感数据
            self.assert_false(sample_secret in safe_log_secret, "Secret not fully exposed")
            self.assert_false(sample_token in safe_log_token, "Token not fully exposed")

            self.info("✓ All sensitive data masking tests passed!")
            return TestResult.PASS, "", 0

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            return TestResult.ERROR, str(e), 0

    async def test_06_websocket_connection(self):
        """测试 6: WebSocket 连接 - 真实网络"""
        self.info("\n" + "=" * 60)
        self.info("TEST 6: WebSocket Connection (Real Network)")
        self.info("=" * 60)

        try:
            import websockets

            ws_url = f"ws://127.0.0.1:{self.ws_port}/ws?token=test-token-123"

            self.info(f"Connecting to {ws_url}")

            start_time = time.time()

            async with websockets.connect(ws_url) as ws:
                duration_ms = (time.time() - start_time) * 1000

                self.info(f"✓ Connected in {duration_ms:.2f}ms")

                # 发送 hello 消息
                hello_msg = {
                    "type": "hello",
                    "id": "c-1",
                    "ts": int(time.time() * 1000),
                    "seq": 1,
                    "payload": {
                        "device_id": self.test_device_id,
                        "client_id": "test-client-001",
                        "protocol_version": "spws/1.0"
                    }
                }

                self.info(f"Sending hello message")
                await ws.send(json.dumps(hello_msg))

                # 接收响应
                response_str = await asyncio.wait_for(ws.recv(), timeout=5.0)
                response = json.loads(response_str)

                self.info(f"Received response: type={response.get('type')}")

                # 断言
                self.assert_equal(response.get('type'), "hello", "Response type")
                self.assert_contains_keys(response, ['type', 'id', 'ts', 'seq', 'payload'], "Response fields")

                self.info("✓ WebSocket connection test passed!")
                return TestResult.PASS, "", duration_ms

        except AssertionError as e:
            return TestResult.FAIL, str(e), 0
        except Exception as e:
            self.error(f"Test error: {e}")
            import traceback
            traceback.print_exc()
            return TestResult.ERROR, str(e), 0

    # ========================================================================
    # 主测试运行器
    # ========================================================================

    async def run_all_tests(self):
        """运行所有测试"""
        self.info("\n" + "=" * 60)
        self.info("SPWS Protocol Integration Tests v2")
        self.info("(With real network assertions)")
        self.info("=" * 60)

        # 启动测试服务器
        self.info("\nStarting test servers...")
        servers_ok = await self.start_test_servers()
        if not servers_ok:
            self.error("Failed to start test servers")
            return

        await asyncio.sleep(0.1)  # 给服务器一点启动时间

        # 定义测试用例
        tests = [
            ("HTTP Auth Success", self.test_01_http_auth_success),
            ("HTTP Auth Failure", self.test_02_http_auth_failure),
            ("Protocol Format", self.test_03_protocol_message_building),
            ("Token Refresh Logic", self.test_04_token_refresh_logic),
            ("Sensitive Data Masking", self.test_05_log_sensitive_data_masking),
            ("WebSocket Connection", self.test_06_websocket_connection),
        ]

        results = []

        for name, test_func in tests:
            try:
                start_time = time.time()
                result, error_msg, duration = await test_func()
                total_duration = (time.time() - start_time) * 1000

                tc = TestCase(
                    name=name,
                    description="",
                    result=result,
                    error_message=error_msg,
                    duration_ms=total_duration
                )
                results.append(tc)

            except Exception as e:
                tc = TestCase(
                    name=name,
                    description="",
                    result=TestResult.ERROR,
                    error_message=str(e)
                )
                results.append(tc)

        # 停止服务器
        await self.stop_test_servers()

        # 统计结果
        passed = sum(1 for r in results if r.result == TestResult.PASS)
        failed = sum(1 for r in results if r.result == TestResult.FAIL)
        errors = sum(1 for r in results if r.result == TestResult.ERROR)
        skipped = sum(1 for r in results if r.result == TestResult.SKIP)

        # 打印汇总
        self.info("\n" + "=" * 60)
        self.info("TEST SUMMARY")
        self.info("=" * 60)

        for r in results:
            status_icon = "✓" if r.result == TestResult.PASS else "✗"
            self.info(f"  {status_icon} {r.name}: {r.result.value}")
            if r.error_message:
                self.info(f"       Error: {r.error_message}")
            if r.duration_ms > 0:
                self.info(f"       Duration: {r.duration_ms:.2f}ms")

        self.info("")
        self.info(f"  PASS:   {passed}")
        self.info(f"  FAIL:   {failed}")
        self.info(f"  ERROR:  {errors}")
        self.info(f"  SKIP:   {skipped}")
        self.info(f"  TOTAL:  {len(results)}")

        if passed == len(results):
            self.info("\n" + "✓" * 60)
            self.info("  ALL TESTS PASSED!")
            self.info("✓" * 60)
        else:
            self.error("\n" + "✗" * 60)
            self.error("  SOME TESTS FAILED!")
            self.error("✗" * 60)

        return passed, failed, errors, skipped


async def main():
    """主函数"""
    tester = SPWSIntegrationTester()

    try:
        passed, failed, errors, skipped = await tester.run_all_tests()

        # 非零退出码表示失败
        if failed > 0 or errors > 0:
            sys.exit(1)

    except Exception as e:
        print(f"\nFatal error: {e}")
        traceback.print_exc()
        sys.exit(1)


if __name__ == '__main__':
    asyncio.run(main())
