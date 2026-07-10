import socket
import sys

target = "fd58:b20:91f2:d94a:f4a0:f44f:3493:435b"  # Replace with actual device address
port = 12345  # ✅ FIXED: Match device's UDP_PORT (was 61616)
message = "Test UDP packet from macOS"

try:
    # Create IPv6 UDP socket
    sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
    
    # Set socket timeout to avoid hanging
    sock.settimeout(5.0)
    
    print(f"Sending UDP packet to [{target}]:{port}")
    print(f"Message: {message}")
    
    # Send the packet
    bytes_sent = sock.sendto(message.encode('utf-8'), (target, port))
    print(f"✅ Packet sent successfully! ({bytes_sent} bytes)")
    
except socket.gaierror as e:
    print(f"❌ Address resolution error: {e}")
    print("Make sure the IPv6 address is correct and reachable")
except socket.timeout:
    print("❌ Socket timeout - no response from device")
except socket.error as e:
    print(f"❌ Socket error: {e}")
except Exception as e:
    print(f"❌ Unexpected error: {e}")
finally:
    if 'sock' in locals():
        sock.close()
        print("Socket closed")