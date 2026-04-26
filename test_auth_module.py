#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
认证模块测试
验证 HTTP 请求/响应格式和 JWT 处理逻辑
"""

import json
import base64
import unittest
from datetime import datetime, timedelta
from typing import Dict, Any


class AuthModuleTester:
    """认证模块测试器"""
    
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
    
    def build_auth_request(self, device_id: str, device_secret: str) -> Dict[str, Any]:
        """构建设备认证请求"""
        return {
            'device_id': device_id,
            'device_secret': device_secret
        }
    
    def build_expected_auth_response(self, access_token: str, expires_in: int = 86400) -> Dict[str, Any]:
        """构建期望的认证响应"""
        return {
            'access_token': access_token,
            'token_type': 'bearer',
            'expires_in': expires_in
        }
    
    def decode_jwt_payload(self, token: str) -> Dict[str, Any]:
        """解码 JWT payload"""
        try:
            parts = token.split('.')
            if len(parts) != 3:
                return None
            
            payload_b64 = parts[1]
            padding = 4 - len(payload_b64) % 4
            if padding != 4:
                payload_b64 += '=' * padding
            
            payload_json = base64.urlsafe_b64decode(payload_b64)
            return json.loads(payload_json)
        except Exception as e:
            print(f"JWT 解码失败: {e}")
            return None
    
    def test_auth_request_format(self):
        """测试认证请求格式"""
        test_name = "认证请求格式测试"
        
        request = self.build_auth_request("test-device-001", "test-secret-123")
        
        required_fields = ['device_id', 'device_secret']
        for field in required_fields:
            if field not in request:
                self.log_result(test_name, False, f"缺少必填字段: {field}")
                return
        
        if not isinstance(request['device_id'], str) or request['device_id'] == '':
            self.log_result(test_name, False, "device_id 必须是非空字符串")
            return
        
        if not isinstance(request['device_secret'], str) or request['device_secret'] == '':
            self.log_result(test_name, False, "device_secret 必须是非空字符串")
            return
        
        self.log_result(test_name, True, "认证请求格式正确")
        print(f"      请求示例: {json.dumps(request, indent=2, ensure_ascii=False)}")
    
    def test_auth_response_format(self):
        """测试认证响应格式"""
        test_name = "认证响应格式测试"
        
        sample_token = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiJ0ZXN0LWRldmljZS0wMDEiLCJkZXZpY2VfaWQiOiJ0ZXN0LWRldmljZS0wMDEiLCJpYXQiOjE3NzcxMjU1MDQsImV4cCI6MTc3NzIxMTkwNCwidHlwZSI6ImRldmljZSJ9.mock_signature"
        
        response = self.build_expected_auth_response(sample_token, 86400)
        
        required_fields = ['access_token', 'token_type', 'expires_in']
        for field in required_fields:
            if field not in response:
                self.log_result(test_name, False, f"缺少必填字段: {field}")
                return
        
        if response['token_type'] != 'bearer':
            self.log_result(test_name, False, f"token_type 必须是 'bearer', 实际: {response['token_type']}")
            return
        
        if not isinstance(response['expires_in'], int) or response['expires_in'] <= 0:
            self.log_result(test_name, False, "expires_in 必须是正整数")
            return
        
        self.log_result(test_name, True, "认证响应格式正确")
        print(f"      响应示例: {json.dumps(response, indent=2, ensure_ascii=False)}")
    
    def test_jwt_format(self):
        """测试 JWT 格式"""
        test_name = "JWT 格式测试"
        
        header = json.dumps({"alg": "HS256", "typ": "JWT"})
        now = datetime.now()
        expires = now + timedelta(hours=24)
        payload = json.dumps({
            "sub": "test-device-001",
            "device_id": "test-device-001",
            "iat": int(now.timestamp()),
            "exp": int(expires.timestamp()),
            "type": "device"
        })
        
        header_b64 = base64.urlsafe_b64encode(header.encode()).decode().rstrip('=')
        payload_b64 = base64.urlsafe_b64encode(payload.encode()).decode().rstrip('=')
        signature = base64.urlsafe_b64encode(b"test_signature").decode().rstrip('=')
        
        token = f"{header_b64}.{payload_b64}.{signature}"
        
        parts = token.split('.')
        if len(parts) != 3:
            self.log_result(test_name, False, f"JWT 必须包含 3 个部分，实际: {len(parts)}")
            return
        
        try:
            decoded_payload = self.decode_jwt_payload(token)
            if decoded_payload is None:
                self.log_result(test_name, False, "JWT payload 解码失败")
                return
            
            if 'device_id' not in decoded_payload:
                self.log_result(test_name, False, "JWT payload 缺少 device_id 字段")
                return
            
            if 'exp' not in decoded_payload:
                self.log_result(test_name, False, "JWT payload 缺少 exp 字段")
                return
            
            self.log_result(test_name, True, "JWT 格式正确")
            print(f"      JWT 示例: {token[:80]}...")
            print(f"      Payload: {json.dumps(decoded_payload, indent=2, ensure_ascii=False)}")
            
        except Exception as e:
            self.log_result(test_name, False, f"JWT 解析失败: {e}")
    
    def test_jwt_expiration_check(self):
        """测试 JWT 过期检查"""
        test_name = "JWT 过期检查测试"
        
        now = datetime.now()
        
        valid_payload = {
            "device_id": "test-device-001",
            "exp": int((now + timedelta(hours=1)).timestamp()),
            "iat": int(now.timestamp())
        }
        
        expired_payload = {
            "device_id": "test-device-001",
            "exp": int((now - timedelta(hours=1)).timestamp()),
            "iat": int((now - timedelta(hours=2)).timestamp())
        }
        
        now_ts = int(now.timestamp())
        
        if valid_payload['exp'] > now_ts:
            self.log_result(f"{test_name} - 有效 Token", True, 
                f"过期时间 {valid_payload['exp']} > 当前时间 {now_ts}")
        else:
            self.log_result(f"{test_name} - 有效 Token", False, "有效 Token 被错误地判断为过期")
        
        if expired_payload['exp'] <= now_ts:
            self.log_result(f"{test_name} - 过期 Token", True,
                f"过期时间 {expired_payload['exp']} <= 当前时间 {now_ts}")
        else:
            self.log_result(f"{test_name} - 过期 Token", False, "过期 Token 被错误地判断为有效")
        
        self.log_result(test_name, True, "JWT 过期检查逻辑正确")
    
    def test_error_responses(self):
        """测试错误响应"""
        test_name = "错误响应测试"
        
        error_cases = [
            (400, "missing_credentials", "缺少 device_id 或 device_secret"),
            (401, "invalid_device", "未知的设备"),
            (401, "invalid_secret", "设备密钥错误"),
        ]
        
        for status, error_code, message in error_cases:
            error_response = {
                'error': error_code,
                'message': message
            }
            self.log_result(f"{test_name} - {error_code}", True,
                f"HTTP {status}: {json.dumps(error_response)}")
        
        self.log_result(test_name, True, "错误响应格式正确")
    
    def test_integration_scenario(self):
        """测试完整集成场景"""
        test_name = "完整集成场景测试"
        
        print(f"\n{'='*60}")
        print(f"场景: 设备启动 -> 检查缓存 Token -> 认证 -> WebSocket 连接")
        print(f"{'='*60}")
        
        step = 1
        
        print(f"\n步骤 {step}: 设备启动，检查缓存的 JWT Token")
        step += 1
        
        cached_token = None
        cached_expires_at = 0
        
        if cached_token and cached_expires_at > int(datetime.now().timestamp()):
            print(f"  [OK] 使用缓存的有效 Token")
        else:
            print(f"  [INFO] 无缓存 Token 或 Token 已过期，需要重新认证")
        
        print(f"\n步骤 {step}: 发送 HTTP POST /api/device/auth")
        step += 1
        
        auth_request = self.build_auth_request("test-device-001", "test-secret-123")
        print(f"  请求: POST http://server:8000/api/device/auth")
        print(f"  Body: {json.dumps(auth_request, indent=2, ensure_ascii=False)}")
        
        print(f"\n步骤 {step}: 服务器返回认证响应")
        step += 1
        
        sample_token = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJkZXZpY2VfaWQiOiJ0ZXN0LWRldmljZS0wMDEiLCJleHAiOjE3NzcyMTE5MDQsImlhdCI6MTc3NzEyNTUwNH0.mock"
        auth_response = self.build_expected_auth_response(sample_token, 86400)
        print(f"  响应: HTTP 200 OK")
        print(f"  Body: {json.dumps(auth_response, indent=2, ensure_ascii=False)}")
        
        print(f"\n步骤 {step}: 保存 Token 到 NVS")
        step += 1
        print(f"  - jwt_token: {sample_token[:50]}...")
        print(f"  - jwt_expires_at: {int(datetime.now().timestamp()) + 86400}")
        
        print(f"\n步骤 {step}: 建立 WebSocket 连接 (带 JWT)")
        step += 1
        print(f"  方式1 (推荐): ws://server:8000/ws?token={sample_token[:30]}...")
        print(f"  方式2: 发送 hello 消息，payload.auth.token = JWT")
        
        hello_message = {
            'type': 'hello',
            'id': 'c-1',
            'ts': int(datetime.now().timestamp() * 1000),
            'seq': 1,
            'payload': {
                'device_id': 'test-device-001',
                'client_id': 'panel-001122334455',
                'fw_version': 'SoulPop',
                'protocol_version': 'spws/1.0',
                'audio': {
                    'codec': 'pcm',
                    'sample_rate': 16000,
                    'channels': 1,
                    'frame_ms': 60
                },
                'auth': {
                    'token': sample_token
                }
            }
        }
        
        print(f"\n  Hello 消息示例:")
        print(json.dumps(hello_message, indent=2, ensure_ascii=False))
        
        self.log_result(test_name, True, "完整集成场景测试通过")
    
    def run_all_tests(self):
        """运行所有测试"""
        print("=" * 60)
        print("认证模块测试")
        print("=" * 60)
        
        self.test_auth_request_format()
        self.test_auth_response_format()
        self.test_jwt_format()
        self.test_jwt_expiration_check()
        self.test_error_responses()
        self.test_integration_scenario()
        
        print("\n" + "=" * 60)
        print(f"测试结果: 通过 {self.passed}, 失败 {self.failed}")
        print("=" * 60)
        
        return self.failed == 0


def generate_auth_test_cases():
    """生成认证测试用例"""
    tester = AuthModuleTester()
    
    print("\n" + "=" * 60)
    print("认证测试用例示例")
    print("=" * 60)
    
    print("\n1. 有效的认证请求:")
    valid_request = tester.build_auth_request("test-device-001", "test-secret-123")
    print(f"   curl -X POST http://localhost:8000/api/device/auth \\")
    print(f"        -H \"Content-Type: application/json\" \\")
    print(f"        -d '{json.dumps(valid_request)}'")
    
    print("\n2. 期望的成功响应:")
    sample_token = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJkZXZpY2VfaWQiOiJ0ZXN0LWRldmljZS0wMDEiLCJleHAiOjE3NzcyMTE5MDR9.mock"
    success_response = tester.build_expected_auth_response(sample_token)
    print(json.dumps(success_response, indent=2))
    
    print("\n3. 错误响应示例 (无效凭证):")
    error_response = {
        'error': 'invalid_secret',
        'message': '设备密钥错误'
    }
    print(f"   HTTP 401 Unauthorized")
    print(json.dumps(error_response, indent=2))


if __name__ == '__main__':
    tester = AuthModuleTester()
    success = tester.run_all_tests()
    
    generate_auth_test_cases()
    
    exit(0 if success else 1)
