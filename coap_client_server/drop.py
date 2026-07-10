#!/usr/bin/env python3
"""
Send Lua script directly to nRF5340 device over Thread network from MacBook
"""

import socket
import sys
import os

# Your nRF5340 Thread address
DEVICE_IP = "fda9:e4b2:f3c5:1:c4a3:72e:6279:a666"
UDP_PORT = 12345  # Port where nRF5340 is listening
TIMEOUT = 5.0

def send_lua_script(device_ip, lua_file, port=UDP_PORT, timeout=TIMEOUT):
    """Send Lua script to nRF5340 device via IPv6"""
    
    # Check file exists
    if not os.path.exists(lua_file):
        print(f"File not found: {lua_file}")
        return False
    
    # Read Lua code
    try:
        with open(lua_file, 'r') as f:
            lua_code = f.read()
    except Exception as e:
        print(f"Error reading file: {e}")
        return False
    
    print("=" * 70)
    print("Sending Lua Script to nRF5340")
    print("=" * 70)
    print(f"Target:   [{device_ip}]:{port}")
    print(f"File:     {lua_file}")
    print(f"Size:     {len(lua_code)} bytes")
    print("=" * 70)
    
    try:
        # Create IPv6 UDP socket
        sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        sock.settimeout(timeout)
        
        # Send to nRF5340
        print("Sending...")
        sock.sendto(lua_code.encode('utf-8'), (device_ip, port))
        
        print("Sent! Waiting for response...")
        
        # Wait for response from nRF5340
        try:
            response, addr = sock.recvfrom(1024)
            response_str = response.decode('utf-8', errors='ignore')
            
            print("=" * 70)
            print(f"Response from [{addr[0]}]:")
            print(f"   {response_str}")
            print("=" * 70)
            
            success = response_str.startswith("OK")
            sock.close()
            return success
            
        except socket.timeout:
            print("=" * 70)
            print("TIMEOUT - Device did not respond")
            print("=" * 70)
            sock.close()
            return False
            
    except OSError as e:
        if "Network is unreachable" in str(e):
            print("=" * 70)
            print("Network unreachable")
            print("\nFix:")
            print(f"      ping6 {device_ip}")
            print("=" * 70)
        else:
            print(f"Socket error: {e}")
        return False
        
    except Exception as e:
        print(f"Unexpected error: {e}")
        return False

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 send_lua_to_nrf.py <script.lua> [device_ip] [port]")
        print(f"\nDefaults:")
        print(f"  Device IP: {DEVICE_IP}")
        print(f"  Port:      {UDP_PORT}")
        print("\nExample:")
        print("  python3 send_lua_to_nrf.py test.lua")
        print("  python3 send_lua_to_nrf.py test.lua fda9:e4b2:f3c5:1:xxxx:xxxx:xxxx:xxxx")
        print("  python3 send_lua_to_nrf.py test.lua fda9:e4b2:f3c5:1:xxxx:xxxx:xxxx:xxxx 5555")
        return 1
    
    lua_file = sys.argv[1]
    device_ip = sys.argv[2] if len(sys.argv) > 2 else DEVICE_IP
    port = int(sys.argv[3]) if len(sys.argv) > 3 else UDP_PORT
    
    success = send_lua_script(device_ip, lua_file, port)
    
    print()
    if success:
        print("Script executed successfully!")
        return 0
    else:
        print("Script execution failed")
        return 1

if __name__ == '__main__':
    sys.exit(main())