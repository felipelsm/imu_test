#!/usr/bin/env python3
import socket
import sys

def send_lua_script(target_ip, script_file):
    with open(script_file, 'r') as f:
        script = f.read()
    
    sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
    sock.settimeout(10.0)

    GLOBAL_SOURCE = '2002:8fd7:b866:0:5a:6bf6:1430:3e23'  #  6to4 address,
    
    try:
        sock.bind((GLOBAL_SOURCE, 0))
        print(f"Bound to global source: {GLOBAL_SOURCE}")
    except Exception as e:
        print(f"Warning: couldn't bind to {GLOBAL_SOURCE}: {e}")
        print("Falling back to automatic source selection")
    
    print(f"Sending to [{target_ip}]:12345")
    print(f"Script length: {len(script)} bytes")
    
    try:
        bytes_sent = sock.sendto(script.encode('utf-8'), (target_ip, 12345))
        print(f"Sent {bytes_sent} bytes")
        
        print("Waiting for response...")
        data, addr = sock.recvfrom(1024)
        print(f"Response: {data.decode('utf-8')}")
        print(f"From: {addr}")
        return True
        
    except socket.timeout:
        print("Timeout - check device logs")
        return False
    except Exception as e:
        print(f"Error: {e}")
        import traceback
        traceback.print_exc()
        return False
    finally:
        sock.close()

if __name__ == "__main__":
    if len(sys.argv) < 3:
        print("Usage: python3 udp.py <ipv6> <lua_file>")
        sys.exit(1)
    
    send_lua_script(sys.argv[1], sys.argv[2])