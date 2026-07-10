/*
 * Lua Script Execution Thread Implementation
 * 
 * Background thread that periodically executes Lua scripts received via UDP.
 * Works in conjunction with udp_lua_receiver module.
 */

#include "lua_script.h"
#include "udp_lua_receiver.h"
#include "imu_handler.h"
#include "lua_bindings.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <sh2.h>
#include <sh2_SensorValue.h>

LOG_MODULE_REGISTER(lua_script, LOG_LEVEL_INF);

/* Thread configuration */
#define LUA_THREAD_STACK_SIZE 8192  /* Increased for Lua VM + sensor data + CoAP calls */
#define LUA_THREAD_PRIORITY 5

/* Thread stack and data */
K_THREAD_STACK_DEFINE(lua_thread_stack, LUA_THREAD_STACK_SIZE);
static struct k_thread lua_thread_data;

/**
 * Lua execution thread entry point
 * 
 * This thread runs in an infinite loop:
 * 1. Polls IMU sensor for new data
 * 2. Updates Lua IMU data if new reading available
 * 3. Calls udp_lua_execute_if_ready() to check and execute scripts
 * 4. Sleeps for 100ms
 * 5. Repeats
 * 
 * The actual execution logic is in udp_lua_receiver.c which handles:
 * - Atomic flag checking (new script arrived?)
 * - Loop flag checking (should continue executing?)
 * - Mutex-protected Lua execution
 */
static void lua_execution_thread(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg1);
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);
    
    LOG_INF("Lua execution thread started");
    
    while (1) {
        /* Poll IMU sensor for new data */
        sh2_SensorValue_t imu_event;
        if (imu_get_sensor_event(&imu_event)) {
            /* New IMU data available - update Lua */
            lua_update_imu_data(&imu_event);
            LOG_DBG("IMU updated: Yaw=%.1f° (quat r=%.3f)", 
                    imu_quaternion_to_yaw(imu_event.un.rotationVector.real,
                                         imu_event.un.rotationVector.i,
                                         imu_event.un.rotationVector.j,
                                         imu_event.un.rotationVector.k) * 180.0f / 3.14159f,
                    imu_event.un.rotationVector.real);
        }
        
        /* Execute script if ready (checks atomic flag or loop flag) */
        udp_lua_execute_if_ready();
        
        /* Sleep for 100ms (faster polling for responsive sensor updates) */
        k_sleep(K_MSEC(100));
    }
}

/**
 * Start the Lua execution thread
 * 
 * Creates the thread with configured stack size and priority.
 * The thread starts immediately and runs continuously.
 */
void start_lua_execution_thread(void)
{
    k_thread_create(&lua_thread_data, lua_thread_stack,
                    K_THREAD_STACK_SIZEOF(lua_thread_stack),
                    lua_execution_thread,
                    NULL, NULL, NULL,
                    LUA_THREAD_PRIORITY, 0, K_NO_WAIT);
    
    // Set thread name 
    k_thread_name_set(&lua_thread_data, "lua_exec");
    
    LOG_INF("Lua execution thread created");
}
