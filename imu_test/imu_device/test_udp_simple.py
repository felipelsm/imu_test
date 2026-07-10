#!/usr/bin/env python3
"""
UDP Message Sender for Reliability Testing
===========================================

Sends UDP messages to test device reception reliability.
Can send single messages or multiple messages quickly to test for packet loss.

Usage:
    python3 test_udp_simple.py <device_ipv6_address>                    # Send 10 test messages
    python3 test_udp_simple.py <device_ipv6_address> -c 5 -d 0.5       # Send 5 messages with 0.5s delay
    python3 test_udp_simple.py <device_ipv6_address> -m "Hello World"   # Send single custom message

Examples:
    python3 test_udp_simple.py fd58:b20:91f2:d94a:f4a0:f44f:3493:435b
    python3 test_udp_simple.py fd58:b20:91f2:d94a:f4a0:f44f:3493:435b -c 20 -d 0.05
"""

import socket
import sys
import time
import argparse  # Added missing import

UDP_PORT = 12345
TIMEOUT = 5.0

def send_test_message(target_addr, message="Hello from Python!"):
    """Send a single UDP test message"""
    
    try:
        # Create IPv6 UDP socket
        sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
        sock.settimeout(TIMEOUT)
        
        # Bind to ensure consistent port
        sock.bind(('', 0))
        
        print(f"=" * 60)
        print(f"UDP Single Test")
        print(f"=" * 60)
        print(f"Target: [{target_addr}]:{UDP_PORT}")
        print(f"Message: '{message}'")
        print(f"Message length: {len(message)} bytes")
        print(f"-" * 60)
        
        # Send the message
        bytes_sent = sock.sendto(message.encode('utf-8'), (target_addr, UDP_PORT))
        print(f"✓ Sent {bytes_sent} bytes")
        
        print(f"✓ Message sent successfully - check device logs for reception")
        print(f"  (No response expected - device only receives and logs messages)")
        
        return True
            
    except socket.error as e:
        print(f"✗ Socket error: {e}")
        return False
    except Exception as e:
        print(f"✗ Unexpected error: {e}")
        return False
    finally:
        sock.close()
        print(f"=" * 60)

def send_multiple_test_messages(target_addr, count=10, delay=0.1):
    """Send multiple test messages quickly to test reliability"""
    
    print(f"=" * 70)
    print(f"Sending {count} UDP test messages with {delay}s delay between each")
    print(f"=" * 70)
    
    success_count = 0
    
    for i in range(1, count + 1):
        message = f"Test message #{i} at {time.time():.2f}"
        
        try:
            # Create IPv6 UDP socket for each message
            sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
            sock.settimeout(1.0)
            
            # Bind to ensure consistent port
            sock.bind(('', 0))
            
            print(f"[{i:2d}] Sending: {message}")
            
            # Send the message
            bytes_sent = sock.sendto(message.encode('utf-8'), (target_addr, UDP_PORT))
            
            success_count += 1
            sock.close()
            
            if delay > 0:
                time.sleep(delay)
                
        except Exception as e:
            print(f"[{i:2d}] ERROR: {e}")
            break
    
    print(f"=" * 70)
    print(f"Sent {success_count}/{count} messages successfully")
    print(f"=" * 70)
    
    return success_count == count

def main():
    parser = argparse.ArgumentParser(
        description='Send UDP messages to device for testing reliability',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__
    )
    
    parser.add_argument('ipv6', help='IPv6 address of target device')
    parser.add_argument('-c', '--count', type=int, default=10,
                       help='Number of messages to send (default: 10)')
    parser.add_argument('-d', '--delay', type=float, default=0.1,
                       help='Delay between messages in seconds (default: 0.1)')
    parser.add_argument('-m', '--message', help='Single message to send')
    
    args = parser.parse_args()
    
    if args.message:
        # Send single message
        success = send_test_message(args.ipv6, args.message)
    else:
        # Send multiple messages for reliability testing
        success = send_multiple_test_messages(args.ipv6, args.count, args.delay)
    
    print(f"\nTroubleshooting tips:")
    print(f"  1. Check device IP: Use 'ot ipaddr' in device shell")
    print(f"  2. Check Thread state: Use 'ot state' in device shell")
    print(f"  3. Check device logs for 'UDP LUA MESSAGE RECEIVED' messages")
    print(f"  4. Ping device: ping6 {args.ipv6}")
    print(f"  5. Verify device is running imu_device firmware (not coap)")
    
    sys.exit(0 if success else 1)
