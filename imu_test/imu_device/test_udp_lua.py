#!/usr/bin/env python3
"""
UDP Lua Script Sender for imu_device
=====================================

This script sends Lua code to an OpenThread device for remote execution.
The device must be running the imu_device firmware with UDP Lua receiver enabled.

Usage:
    # Send a single Lua command
    python test_udp_lua.py <device_ipv6> "motor_enable()"
    
    # Send a Lua script file
    python test_udp_lua.py <device_ipv6> --file script.lua
    
    # Interactive mode
    python test_udp_lua.py <device_ipv6> --interactive

Examples:
    # Enable motor
    python test_udp_lua.py fdde:ad00:beef:0:0:ff:fe00:fc00 "motor_enable()"
    
    # Get IMU data
    python test_udp_lua.py fdde:ad00:beef:0:0:ff:fe00:fc00 "r, i, j, k = get_imu('quaternion'); print(r, i, j, k)"
    
    # Complex script
    python test_udp_lua.py fdde:ad00:beef:0:0:ff:fe00:fc00 --file motor_control.lua

Security Warning:
    This tool executes arbitrary code on the target device. Only use on trusted
    networks and with devices you control.
"""

import socket
import sys
import argparse
import time
import readline  # For interactive mode command history

# UDP port where the device listens for Lua scripts
UDP_LUA_PORT = 12345
MAX_SCRIPT_SIZE = 1024
RESPONSE_TIMEOUT = 5.0  # seconds

def send_lua_script(ipv6_address, lua_code, timeout=RESPONSE_TIMEOUT):
    """
    Send Lua code to the device and wait for response.
    
    Args:
        ipv6_address: IPv6 address of the target device
        lua_code: Lua code to execute
        timeout: Response timeout in seconds
        
    Returns:
        tuple: (success, response_message)
    """
    if len(lua_code) > MAX_SCRIPT_SIZE:
        return False, f"Script too large ({len(lua_code)} bytes, max {MAX_SCRIPT_SIZE})"
    
    try:
        # Create IPv6 UDP socket
        sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        sock.settimeout(timeout)
        
        # For link-local addresses, you may need to specify interface
        # e.g., "fe80::1%en0" where en0 is the interface name
        target = (ipv6_address, UDP_LUA_PORT)
        
        print(f"Sending {len(lua_code)} bytes to {ipv6_address}:{UDP_LUA_PORT}")
        print(f"Lua code:\n{lua_code}\n")
        
        # Send the Lua script
        sock.sendto(lua_code.encode('utf-8'), target)
        
        # Wait for response
        print("Waiting for response...")
        try:
            response, addr = sock.recvfrom(1024)
            response_str = response.decode('utf-8', errors='ignore')
            print(f"Response from {addr[0]}: {response_str}")
            
            success = response_str.strip().startswith("OK")
            return success, response_str
            
        except socket.timeout:
            return False, "No response from device (timeout)"
            
    except Exception as e:
        return False, f"Error: {str(e)}"
        
    finally:
        sock.close()

def interactive_mode(ipv6_address):
    """
    Interactive Lua REPL mode - send commands one at a time.
    """
    print("=" * 70)
    print(f"Interactive Lua Mode - Device: {ipv6_address}")
    print("=" * 70)
    print("Type Lua commands and press Enter to execute.")
    print("Type 'quit' or 'exit' to exit.")
    print("Type 'help' for available Lua functions.")
    print("-" * 70)
    
    while True:
        try:
            # Read command
            lua_code = input("lua> ")
            
            if not lua_code.strip():
                continue
                
            if lua_code.lower() in ['quit', 'exit']:
                print("Exiting interactive mode.")
                break
                
            if lua_code.lower() == 'help':
                print_lua_help()
                continue
            
            # Send and get response
            success, response = send_lua_script(ipv6_address, lua_code, timeout=3.0)
            
            if not success:
                print(f"ERROR: {response}")
            
            print()  # Blank line between commands
            
        except KeyboardInterrupt:
            print("\nExiting interactive mode.")
            break
        except EOFError:
            print("\nExiting interactive mode.")
            break

def print_lua_help():
    """Print available Lua functions."""
    print("""
Available Lua Functions:
------------------------

Motor Control:
  motor_enable()                    - Turn motor ON
  motor_disable()                   - Turn motor OFF
  motor_set_duration(seconds)       - Set motor run duration
  motor_is_enabled()                - Check if motor is ON
  motor_auto_control_enable()       - Enable automatic motor control
  motor_auto_control_disable()      - Disable automatic motor control

IMU Sensor:
  get_imu("quaternion")             - Get quaternion (returns r, i, j, k)
  get_imu("euler")                  - Get Euler angles (returns yaw, pitch, roll)
  get_imu("timestamp")              - Get timestamp
  get_imu("sequence")               - Get sequence number
  imu_set_threshold(radians)        - Set angular threshold for motor

Server Configuration:
  set_server(ipv6_address)          - Set CoAP server address
  get_server()                      - Get current server address

Data Store:
  get_buffer_info()                 - Get buffer statistics
  get_imu_buffer_info()             - Get IMU buffer statistics

Examples:
  motor_enable(); motor_set_duration(3)
  r, i, j, k = get_imu('quaternion'); print(r, i, j, k)
  yaw, pitch, roll = get_imu('euler'); print(yaw, pitch, roll)
""")

def main():
    parser = argparse.ArgumentParser(
        description='Send Lua scripts to imu_device via UDP',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__
    )
    
    parser.add_argument('ipv6', help='IPv6 address of target device')
    parser.add_argument('code', nargs='?', help='Lua code to execute')
    parser.add_argument('-f', '--file', help='Read Lua code from file')
    parser.add_argument('-i', '--interactive', action='store_true', 
                       help='Interactive mode - send commands one at a time')
    parser.add_argument('-t', '--timeout', type=float, default=RESPONSE_TIMEOUT,
                       help=f'Response timeout in seconds (default: {RESPONSE_TIMEOUT})')
    
    args = parser.parse_args()
    
    # Interactive mode
    if args.interactive:
        interactive_mode(args.ipv6)
        return
    
    # Get Lua code
    lua_code = None
    if args.file:
        try:
            with open(args.file, 'r') as f:
                lua_code = f.read()
        except Exception as e:
            print(f"Error reading file: {e}", file=sys.stderr)
            sys.exit(1)
    elif args.code:
        lua_code = args.code
    else:
        parser.print_help()
        sys.exit(1)
    
    # Send script
    success, response = send_lua_script(args.ipv6, lua_code, timeout=args.timeout)
    
    # Exit with appropriate code
    sys.exit(0 if success else 1)

if __name__ == '__main__':
    main()
