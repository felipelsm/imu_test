/**
 * @file udp_lua_receiver.h
 * @brief UDP receiver for remote Lua script execution
 * 
 * This module provides a UDP socket that listens for Lua scripts
 * sent over the OpenThread network and executes them using the
 * embedded Lua interpreter.
 * 
 * Features:
 * - Listen on UDP port 5555 for Lua code
 * - Execute received code using luaL_dostring()
 * - Send execution results back to sender
 * - Thread-safe execution with mutex protection
 * - Maximum script size: 1024 bytes
 * 
 * Usage:
 *   udp_lua_init(otInstance);  // Initialize after OpenThread setup
 * 
 * Security Note:
 *   This executes arbitrary code! Only use on trusted networks.
 *   Consider adding authentication in production.
 */

#ifndef UDP_LUA_RECEIVER_H
#define UDP_LUA_RECEIVER_H

#include <openthread/thread.h>

/**
 * @brief UDP port for Lua script reception
 */
#define UDP_LUA_PORT 12345

/**
 * @brief Maximum Lua script size (bytes)
 */
#define MAX_LUA_SCRIPT_SIZE 1024

/**
 * @brief Initialize UDP Lua receiver
 * 
 * Opens a UDP socket on UDP_LUA_PORT and registers a callback
 * to receive and execute Lua scripts.
 * 
 * @param instance OpenThread instance pointer
 * @return 0 on success, negative error code on failure
 */
int udp_lua_init(otInstance *instance);

/**
 * @brief Close UDP Lua receiver
 * 
 * Closes the UDP socket and frees resources.
 * 
 * @return 0 on success, negative error code on failure
 */
int udp_lua_close(void);

/**
 * @brief Get statistics about received scripts
 * 
 * @param total_received Total scripts received (output)
 * @param successful Total scripts executed successfully (output)
 * @param failed Total scripts that failed to execute (output)
 */
void udp_lua_get_stats(uint32_t *total_received, uint32_t *successful, uint32_t *failed);

#endif /* UDP_LUA_RECEIVER_H */
