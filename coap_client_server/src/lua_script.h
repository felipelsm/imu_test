/*
 * Lua Script Execution Thread
 * 
 * This module provides a background thread that periodically executes
 * Lua scripts received via UDP. The thread runs every 1 second and
 * calls udp_lua_execute_if_ready() to check if there's a script to execute.
 * 
 * The execution model:
 * 1. UDP receiver loads script and sets atomic flag
 * 2. This thread wakes up, sees the flag, executes the script
 * 3. If script has LOOP_ENABLED=true, it continues executing every second
 * 4. If script has LOOP_ENABLED=false, it executes once and stops
 */

#ifndef LUA_SCRIPT_H
#define LUA_SCRIPT_H

/**
 * Start the Lua execution thread
 * 
 * Creates and starts a background thread that periodically checks for
 * and executes Lua scripts. The thread runs with a 1-second interval.
 * 
 * This should be called after:
 * - OpenThread is initialized
 * - Lua engine is initialized (lua_init())
 * - UDP Lua receiver is initialized (udp_lua_init())
 * 
 * The thread will run continuously until the device is reset.
 */
void start_lua_execution_thread(void);

#endif /* LUA_SCRIPT_H */
