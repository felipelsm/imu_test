#!/usr/bin/env python3
"""
Quick test script for LittleFS + Lua integration
Tests that print() now works without crashing
"""

import sys
import socket
import time

if len(sys.argv) < 2:
    print("Usage: python3 quick_test.py <device-ipv6-address>")
    print("Example: python3 quick_test.py fd58:b20:91f2:d94a:9529:a30f:67e5:53ec")
    sys.exit(1)

DEVICE_IP = sys.argv[1]
UDP_PORT = 12345

# Simple test scripts
tests = [
    {
        "name": "Test 1: Simple print()",
        "code": 'print("Hello from Lua!")'
    },
    {
        "name": "Test 2: Multiple arguments",
        "code": 'print("Value:", 123, "Status:", true)'
    },
    {
        "name": "Test 3: Motor control",
        "code": '''
motor_on()
log("Motor ON")
motor_off()
log("Motor OFF")
'''
    },
    {
        "name": "Test 4: IMU data",
        "code": '''
imu = get_imu()
if imu then
    print("IMU Roll:", imu.roll)
    print("IMU Pitch:", imu.pitch)
    print("IMU Yaw:", imu.yaw)
else
    print("No IMU data")
end
'''
    },
    {
        "name": "Test 5: File operations",
        "code": '''
success, msg = write_file("test.txt", "LittleFS works!")
print("Write:", success, msg)

content, err = read_file("test.txt")
if content then
    print("Read:", content)
else
    print("Read error:", err)
end
'''
    }
]

def send_lua_code(code):
    """Send Lua code to device via UDP"""
    try:
        sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        sock.settimeout(2.0)
        
        # Send code
        sock.sendto(code.encode('utf-8'), (DEVICE_IP, UDP_PORT, 0, 0))
        
        # Get response
        data, addr = sock.recvfrom(4096)
        response = data.decode('utf-8', errors='ignore')
        
        sock.close()
        return True, response
    except socket.timeout:
        return False, "Timeout"
    except Exception as e:
        return False, str(e)

print(f"Testing LittleFS + Lua on {DEVICE_IP}:{UDP_PORT}")
print("=" * 60)

passed = 0
failed = 0

for test in tests:
    print(f"\n{test['name']}")
    print("-" * 60)
    print(f"Code: {test['code'][:50]}..." if len(test['code']) > 50 else f"Code: {test['code']}")
    
    success, response = send_lua_code(test['code'])
    
    if success and "OK" in response:
        print("✅ PASS")
        print(f"Response: {response}")
        passed += 1
    else:
        print("❌ FAIL")
        print(f"Response: {response}")
        failed += 1
    
    time.sleep(0.5)

print("\n" + "=" * 60)
print(f"Results: {passed} passed, {failed} failed")
print("=" * 60)

if failed == 0:
    print("✅ All tests passed! LittleFS + Lua working correctly!")
    sys.exit(0)
else:
    print("❌ Some tests failed. Check RTT console for details.")
    sys.exit(1)
