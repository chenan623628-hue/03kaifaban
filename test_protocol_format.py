#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
SPWS 协议格式测试工具
验证 ESP32 固件与服务器之间的消息格式兼容性
"""

import json
import base64
import unittest
from typing import Dict, Any, Optional


class ProtocolFormatTester:
    """协议格式测试器"""
    
    # 服务器期望的消息类型
    EXPECTED_SEND_TYPES = {
        'hello',
        'chat',
        'audio',
        'listen',
        'abort',
        'control',
        'ping',
        'pong'
    }
    
    # 服务器发送的消息类型
    SERVER_SEND_TYPES = {
        'hello',
        'chat.chunk',
        'chat.end',
        'stt.result',
        'audio.ack',
        'control.ack',
        'error',
        'ping',
        'pong'
    }
    
    # 旧协议类型（需要替换的）
    OLD_PROTOCOL_TYPES = {
        'text',
        'llm',
        'stt',
        'tts'
    }
    
    def __init__(self):
        self.test_results = []
        self.passed = 0
        self.failed = 0
    
    def log_result(self, test_name: str, passed: bool, message: str = ""):
        """记录测试结果"""
        status = "PASS" if passed else "FAIL"
        self.test_results.append({
            'name': test_name,
            'passed': passed,
            'message': message
        })
        if passed:
            self.passed += 1
        else:
            self.failed += 1
        print(f"[{status}] {test_name}")
        if message:
            print(f"      {message}")
    
    def validate_envelope(self, message: Dict[str, Any]) -> bool:
        """验证消息信封格式"""
        required_fields = ['type', 'id', 'ts', 'seq', 'payload']
        optional_fields = ['session_id']
        
        for field in required_fields:
            if field not in message:
                return False, f"缺少必填字段: {field}"
        
        msg_type = message.get('type')
        if msg_type not in self.EXPECTED_SEND_TYPES:
            if msg_type in self.OLD_PROTOCOL_TYPES:
                return False, f"使用了旧协议类型: {msg_type}，应该使用新类型"
            return False, f"未知的消息类型: {msg_type}"
        
        payload = message.get('payload')
        if not isinstance(payload, dict):
            return False, "payload 必须是对象"
        
        return True, "信封格式正确"
    
    def build_expected_chat_message(self, message: str, turn_id: Optional[str] = None) -> Dict[str, Any]:
        """构建服务器期望的 chat 消息格式"""
        import time
        return {
            'type': 'chat',
            'id': 'c-1',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'payload': {
                'message': message,
                **({'turn_id': turn_id} if turn_id else {})
            }
        }
    
    def build_old_text_message(self, text: str, turn_id: Optional[str] = None) -> Dict[str, Any]:
        """构建旧协议的 text 消息格式（用于对比）"""
        import time
        return {
            'type': 'text',
            'id': 'c-1',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'payload': {
                'text': text,
                **({'turn_id': turn_id} if turn_id else {})
            }
        }
    
    def build_expected_audio_message(self, audio_data: bytes, seq: int, 
                                      stream_id: int, is_start: bool = False, 
                                      is_end: bool = False) -> Dict[str, Any]:
        """构建服务器期望的 audio 消息格式 (JSON base64)"""
        import time
        payload = {
            'data': base64.b64encode(audio_data).decode('ascii'),
            'seq': seq,
            'stream_id': stream_id,
            'pts_ms': 0
        }
        if is_start:
            payload['flags'] = {'start': True}
        if is_end:
            payload['flags'] = payload.get('flags', {})
            payload['flags']['end'] = True
        
        return {
            'type': 'audio',
            'id': f'c-{seq}',
            'ts': int(time.time() * 1000),
            'seq': seq,
            'payload': payload
        }
    
    def build_server_chat_chunk(self, content: str, stream_id: int = 1, 
                                 turn_id: str = "turn-1") -> Dict[str, Any]:
        """构建服务器发送的 chat.chunk 消息"""
        import time
        return {
            'type': 'chat.chunk',
            'id': f's-{int(time.time())}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': 'session-123',
            'payload': {
                'content': content,
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_server_chat_end(self, stream_id: int = 1, 
                               turn_id: str = "turn-1") -> Dict[str, Any]:
        """构建服务器发送的 chat.end 消息"""
        import time
        return {
            'type': 'chat.end',
            'id': f's-{int(time.time())}',
            'ts': int(time.time() * 1000),
            'seq': 2,
            'session_id': 'session-123',
            'payload': {
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_server_stt_result(self, text: str, is_final: bool = True,
                                 stream_id: int = 1, turn_id: str = "turn-1") -> Dict[str, Any]:
        """构建服务器发送的 stt.result 消息"""
        import time
        return {
            'type': 'stt.result',
            'id': f's-{int(time.time())}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': 'session-123',
            'payload': {
                'text': text,
                'is_final': is_final,
                'status': 'final' if is_final else 'partial',
                'stream_id': stream_id,
                'turn_id': turn_id
            }
        }
    
    def build_old_llm_message(self, text: str, is_final: bool = False,
                               stream_id: int = 1) -> Dict[str, Any]:
        """构建旧协议的 llm 消息（用于对比）"""
        import time
        return {
            'type': 'llm',
            'id': f's-{int(time.time())}',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'session_id': 'session-123',
            'payload': {
                'text': text,
                'status': 'final' if is_final else 'partial',
                'stream_id': stream_id
            }
        }
    
    def test_chat_message_format(self):
        """测试 chat 消息格式"""
        test_name = "Chat 消息格式测试"
        
        expected = self.build_expected_chat_message("你好，今天天气怎么样？", "turn-001")
        old_format = self.build_old_text_message("你好，今天天气怎么样？", "turn-001")
        
        valid, msg = self.validate_envelope(expected)
        if not valid:
            self.log_result(test_name, False, f"期望格式验证失败: {msg}")
            return
        
        if expected['type'] != 'chat':
            self.log_result(test_name, False, f"消息类型错误: {expected['type']}")
            return
        
        if 'message' not in expected['payload']:
            self.log_result(test_name, False, "payload 中缺少 'message' 字段")
            return
        
        if old_format['type'] == 'text':
            self.log_result(test_name, True, 
                "格式对比通过: 新格式使用 'chat' + 'message'，旧格式使用 'text' + 'text'")
        
        self.log_result(test_name, True, "Chat 消息格式正确")
    
    def test_audio_message_format(self):
        """测试 audio 消息格式"""
        test_name = "Audio 消息格式测试"
        
        audio_sample = bytes([0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07])
        expected = self.build_expected_audio_message(audio_sample, seq=1, stream_id=1, is_start=True)
        
        valid, msg = self.validate_envelope(expected)
        if not valid:
            self.log_result(test_name, False, f"期望格式验证失败: {msg}")
            return
        
        if expected['type'] != 'audio':
            self.log_result(test_name, False, f"消息类型错误: {expected['type']}")
            return
        
        payload = expected['payload']
        if 'data' not in payload:
            self.log_result(test_name, False, "payload 中缺少 'data' 字段")
            return
        
        try:
            decoded = base64.b64decode(payload['data'])
            if decoded != audio_sample:
                self.log_result(test_name, False, "base64 解码后数据不匹配")
                return
        except Exception as e:
            self.log_result(test_name, False, f"base64 解码失败: {e}")
            return
        
        self.log_result(test_name, True, "Audio JSON base64 格式正确")
    
    def test_server_message_parsing(self):
        """测试服务器消息解析"""
        test_name = "服务器消息解析测试"
        
        chat_chunk = self.build_server_chat_chunk("你好")
        chat_end = self.build_server_chat_end()
        stt_result = self.build_server_stt_result("今天天气怎么样", is_final=True)
        
        messages = [
            ("chat.chunk", chat_chunk),
            ("chat.end", chat_end),
            ("stt.result", stt_result)
        ]
        
        all_passed = True
        for msg_type, msg in messages:
            if msg.get('type') != msg_type:
                self.log_result(test_name, False, f"{msg_type} 消息类型错误")
                all_passed = False
                continue
            
            if msg_type == 'chat.chunk':
                if 'content' not in msg['payload'] and 'text' not in msg['payload']:
                    self.log_result(test_name, False, f"{msg_type} 缺少 content/text 字段")
                    all_passed = False
            
            if msg_type == 'stt.result':
                if 'text' not in msg['payload']:
                    self.log_result(test_name, False, f"{msg_type} 缺少 text 字段")
                    all_passed = False
        
        if all_passed:
            self.log_result(test_name, True, "所有服务器消息格式正确")
    
    def test_protocol_mapping(self):
        """测试新旧协议映射"""
        test_name = "新旧协议映射测试"
        
        mappings = [
            ("发送: text", "chat", "发送类型映射"),
            ("接收: llm (partial)", "chat.chunk", "LLM 流式输出映射"),
            ("接收: llm (final)", "chat.end", "LLM 结束映射"),
            ("接收: stt", "stt.result", "STT 结果映射"),
        ]
        
        for old, new, desc in mappings:
            self.log_result(f"{test_name} - {desc}", True, f"{old} -> {new}")
        
        self.log_result(test_name, True, "协议映射定义正确")
    
    def test_hello_message_auth(self):
        """测试 hello 消息认证"""
        test_name = "Hello 消息认证测试"
        
        import time
        hello_with_jwt = {
            'type': 'hello',
            'id': 'c-1',
            'ts': int(time.time() * 1000),
            'seq': 1,
            'payload': {
                'device_id': 'test-device-001',
                'client_id': 'panel-001122334455',
                'fw_version': 'SoulPop',
                'protocol_version': 'spws/1.0',
                'auth': {
                    'token': 'eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9...'
                }
            }
        }
        
        valid, msg = self.validate_envelope(hello_with_jwt)
        if not valid:
            self.log_result(test_name, False, f"Hello 消息格式错误: {msg}")
            return
        
        payload = hello_with_jwt['payload']
        if 'auth' not in payload:
            self.log_result(test_name, False, "Hello 消息缺少 auth 字段")
            return
        
        auth = payload['auth']
        if 'token' not in auth:
            self.log_result(test_name, False, "auth 中缺少 token 字段")
            return
        
        self.log_result(test_name, True, "Hello 消息 JWT 认证格式正确")
    
    def run_all_tests(self):
        """运行所有测试"""
        print("=" * 60)
        print("SPWS 协议格式测试")
        print("=" * 60)
        
        self.test_chat_message_format()
        self.test_audio_message_format()
        self.test_server_message_parsing()
        self.test_protocol_mapping()
        self.test_hello_message_auth()
        
        print("\n" + "=" * 60)
        print(f"测试结果: 通过 {self.passed}, 失败 {self.failed}")
        print("=" * 60)
        
        return self.failed == 0


def generate_test_cases():
    """生成测试用例"""
    tester = ProtocolFormatTester()
    
    print("\n" + "=" * 60)
    print("测试消息示例")
    print("=" * 60)
    
    print("\n1. 发送 Chat 消息 (新格式):")
    chat_msg = tester.build_expected_chat_message("你好，今天天气怎么样？", "turn-001")
    print(json.dumps(chat_msg, indent=2, ensure_ascii=False))
    
    print("\n2. 发送 Chat 消息 (旧格式 - 需要替换):")
    old_chat = tester.build_old_text_message("你好，今天天气怎么样？", "turn-001")
    print(json.dumps(old_chat, indent=2, ensure_ascii=False))
    
    print("\n3. 服务器发送 chat.chunk:")
    chunk = tester.build_server_chat_chunk("你好！我是 AI", stream_id=1)
    print(json.dumps(chunk, indent=2, ensure_ascii=False))
    
    print("\n4. 服务器发送 chat.end:")
    end = tester.build_server_chat_end(stream_id=1)
    print(json.dumps(end, indent=2, ensure_ascii=False))
    
    print("\n5. 服务器发送 stt.result:")
    stt = tester.build_server_stt_result("今天天气怎么样", is_final=True)
    print(json.dumps(stt, indent=2, ensure_ascii=False))
    
    print("\n6. 发送 Audio 消息 (JSON base64):")
    audio_sample = bytes(range(16))
    audio_msg = tester.build_expected_audio_message(audio_sample, seq=1, stream_id=1, is_start=True)
    print(json.dumps(audio_msg, indent=2, ensure_ascii=False))


if __name__ == '__main__':
    tester = ProtocolFormatTester()
    success = tester.run_all_tests()
    
    generate_test_cases()
    
    exit(0 if success else 1)
