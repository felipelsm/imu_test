/**
 * @file lua_script_storage.h
 * @brief Persistent Lua script storage using LittleFS
 * 
 * Store Lua scripts in filesystem for:
 * - Startup scripts (auto-execute on boot)
 * - Named scripts (execute by name)
 * - Script library management
 */

#ifndef LUA_SCRIPT_STORAGE_H
#define LUA_SCRIPT_STORAGE_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_SCRIPT_NAME_LEN 32
#define MAX_SCRIPT_SIZE 2048

/**
 * @brief Save a Lua script to filesystem
 * 
 * @param name Script name (e.g., "startup", "motor_control", "imu_calibrate")
 * @param script_content Lua code to save
 * @return 0 on success, negative error code on failure
 */
int lua_script_save(const char *name, const char *script_content);

/**
 * @brief Load and execute a Lua script from filesystem
 * 
 * @param name Script name to execute
 * @return 0 on success, negative error code on failure
 */
int lua_script_execute(const char *name);

/**
 * @brief List all stored Lua scripts
 * 
 * @param buffer Buffer to store script names (one per line)
 * @param buffer_size Size of buffer
 * @return Number of scripts found, or negative error code
 */
int lua_script_list(char *buffer, size_t buffer_size);

/**
 * @brief Delete a stored Lua script
 * 
 * @param name Script name to delete
 * @return 0 on success, negative error code on failure
 */
int lua_script_delete(const char *name);

/**
 * @brief Check if a script exists
 * 
 * @param name Script name to check
 * @return true if exists, false otherwise
 */
bool lua_script_exists(const char *name);

/**
 * @brief Execute startup script if it exists
 * 
 * Called automatically during boot to run any saved startup script
 * 
 * @return 0 if executed successfully or no startup script exists
 */
int lua_script_execute_startup(void);

#endif /* LUA_SCRIPT_STORAGE_H */
