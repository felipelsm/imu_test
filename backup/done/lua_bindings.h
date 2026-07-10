/*
 * Lua Bindings for CoAP Client/Server
 * 
 * This header defines the Lua integration API for the combined
 * CoAP client and server firmware.
 * 
 * PURPOSE:
 * - Expose CoAP client/server functionality to Lua scripts
 * - Enable LLM-driven control through Lua function calls
 * - Provide safe embedded scripting interface
 * 
 * KEY FUNCTIONS:
 * - GET requests: coap_get_sensor_data() - Read latest sensor data
 * - RESET requests: coap_reset_observer() - Stop observation
 * - LED control: set_led() - Control LEDs from Lua
 * - Status queries: get_status() - Check system state
 */

#ifndef LUA_BINDINGS_H
#define LUA_BINDINGS_H

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include <stdint.h>
#include <stdbool.h>
#include "sh2.h"
#include "sh2_SensorValue.h"

/* ========== INITIALIZATION ========== */

/* Default loop interval in milliseconds */
#define LOOP_INTERVAL_MS 1000

/**
 * @brief Initialize Lua virtual machine
 * 
 * Creates a new Lua state and registers standard libraries.
 * Must be called once during system initialization before any
 * Lua functions can be used.
 * 
 * @return 0 on success, negative error code on failure
 * 
 * CRITICAL: This function sets up safe print() and tostring() overrides
 * to prevent crashes when using LittleFS filesystem. The default Lua
 * print() uses stdout which conflicts with Zephyr's filesystem I/O.
 */
int lua_init(void);

/**
 * @brief Register all C functions with Lua VM
 * 
 * Makes C functions callable from Lua scripts by registering them
 * as global Lua functions. This includes:
 * - LED control functions
 * - Sensor data access functions
 * - CoAP client control functions
 * - System status queries
 * 
 * @param L Lua state (created by lua_init())
 * 
 * Called automatically by lua_init(), but can be called again to
 * re-register functions if needed.
 */
void lua_register_functions(lua_State *L);

/* ========== LUA STATE ACCESS ========== */

/**
 * @brief Get the global Lua state
 * 
 * Provides access to the Lua VM for executing scripts.
 * This is used by external modules (like UDP receiver) to
 * execute Lua code strings.
 * 
 * @return Pointer to Lua state, or NULL if not initialized
 */
lua_State *lua_get_state(void);

/* ========== INITIALIZATION FLAG CONTROL ========== */

/**
 * @brief Reset the initialized flag to 0
 * 
 * Resets the persistent initialization flag that Lua scripts use
 * to track whether they have completed initialization.
 * 
 * This should be called when a new script is loaded to ensure
 * the new script starts with initialized_flag = 0, allowing it
 * to run its initialization code properly.
 * 
 * Called automatically by udp_lua_receiver when a new script arrives.
 */
void lua_reset_initialized_flag(void);

/* ========== IMU SENSOR DATA UPDATES ========== */

/**
 * @brief Update latest IMU sensor data for Lua access
 * 
 * Called from the main loop after reading new IMU data.
 * Stores the quaternion and Euler angles for retrieval by Lua scripts.
 * 
 * Lua scripts can access this data via:
 *   imu = get_imu_latest()  -- Get full table
 *   yaw = get_imu("yaw")    -- Get specific field
 * 
 * @param value Sensor value from BNO08x IMU (sh2_SensorValue_t)
 */
void lua_update_imu_data(sh2_SensorValue_t *value);

#endif // LUA_BINDINGS_H
