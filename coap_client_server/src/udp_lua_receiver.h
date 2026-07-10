/*
 * UDP Lua Receiver - Remote Lua Script Execution
 * 
 * This module enables remote execution of Lua scripts via UDP messages
 * over the OpenThread mesh network. An external device (e.g., host computer
 * or another Thread device) can send Lua code as a UDP payload to port 12345,
 * and this device will execute it using the embedded Lua interpreter.
 * 
 * SECURITY WARNING:
 * This feature executes arbitrary code received over the network.
 * Use ONLY on trusted, private OpenThread networks.
 * 
 * Protocol:
 * - Sender sends UDP packet to device_ipv6:12345 with Lua code as payload
 * - Device executes the code using luaL_dostring()
 * - Device sends "OK" or "ERROR: <message>" back to sender
 * 
 * Example usage from Python:
 *   import socket
 *   sock = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
 *   sock.sendto(b"set_led(1, 1)", ("fdde:ad00:beef:0:0:ff:fe00:fc00", 12345))
 *   response, addr = sock.recvfrom(1024)
 *   print(response.decode())  # "OK" or "ERROR: ..."
 */

#ifndef UDP_LUA_RECEIVER_H
#define UDP_LUA_RECEIVER_H

#include <openthread/instance.h>

/* Configuration */
#define UDP_LUA_PORT 12345              // Port to listen for Lua scripts
#define MAX_LUA_SCRIPT_SIZE 4096        // Maximum Lua script size in bytes

/**
 * Initialize UDP Lua receiver
 * 
 * Opens a UDP socket on UDP_LUA_PORT and registers a callback to receive
 * Lua scripts. Must be called after OpenThread initialization.
 * 
 * @param instance OpenThread instance (from openthread_get_default_instance())
 * @return 0 on success, negative error code on failure
 */
int udp_lua_init(otInstance *instance);

/**
 * Close UDP Lua receiver
 * 
 * Closes the UDP socket and stops receiving scripts.
 * 
 * @return 0 on success, negative error code on failure
 */
int udp_lua_close(void);

/**
 * Execute the Lua script if ready (called periodically from main loop)
 * 
 * This function checks if a script is waiting to be executed (atomic flag is set).
 * If yes, executes the script. If LOOP_ENABLED is true in the script, the flag
 * stays set and the script will execute again on the next call.
 * 
 * Call this function periodically (e.g., every 1 second) from your main loop:
 *   while (1) {
 *       udp_lua_execute_if_ready();
 *       k_sleep(K_SECONDS(1));
 *   }
 * 
 * @return 0 on success or no script ready, negative error code on failure
 */
int udp_lua_execute_if_ready(void);

#endif /* UDP_LUA_RECEIVER_H */
