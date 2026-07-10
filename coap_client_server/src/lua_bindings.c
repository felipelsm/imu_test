/*
 * ============================================================================
 * LUA BINDINGS FOR CoAP CLIENT/SERVER - FPU-ENABLED IMPLEMENTATION
 * ============================================================================
 * 
 * This file implements Lua bindings for embedded CoAP client/server control.
 * 
 * SYSTEM CONFIGURATION:
 * - ARM Cortex-M33 with FPU (FPv5-SP-D16)
 * - CONFIG_FPU=y
 * - CONFIG_CBPRINTF_FP_SUPPORT=y
 * - CONFIG_NEWLIB_LIBC=y
 * 
 * With FPU enabled, we can safely use floating point operations!
 * 
 * CRITICAL CONCEPTS FOR LLM INTEGRATION:
 * 
 * 1. WHY POSIX STUBS ARE NEEDED:
 *    - Lua was designed for POSIX systems with full C standard library
 *    - Embedded systems (Zephyr RTOS) don't have complete POSIX support
 *    - Missing functions: times(), setjmp(), longjmp()
 *    - Solution: Provide minimal stub implementations (see posix_stubs.c)
 * 
 * 2. FLOATING POINT HANDLING (WITH FPU):
 *    - FPU is properly configured in hardware and software
 *    - lua_tonumber() is SAFE to use
 *    - snprintf("%f") is SAFE to use
 *    - printk("%f") is SAFE with CONFIG_CBPRINTF_FP_SUPPORT=y
 *    - We can use both integers and floats as needed
 * 
 * 3. STRING LITERAL SAFETY:
 *    - Use lua_setfield() for table field assignment (always safe)
 *    - lua_pushstring() is safe for constant strings
 *    - lua_pushfstring() is safe for formatted strings
 * 
 * 4. MEMORY MANAGEMENT:
 *    - Lua uses garbage collection - don't free Lua strings
 *    - Use luaL_checkstring() to get C strings (automatically managed)
 *    - Return values stay on Lua stack (no manual free needed)
 * 
 * 5. SAFE LOGGING:
 *    - Override print() to use printk() instead of stdout
 *    - This avoids conflicts with LittleFS filesystem
 *    - printk() writes to RTT/UART, not file descriptors
 * 
 */

#include "lua_bindings.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/pwm.h>
#include <dk_buttons_and_leds.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* Include CoAP client/server headers for function access */
#include "coap_client_logic.h"
#include "coap_server_logic.h"
#include "sensor_common.h"
#include "distance_sensor.h"

LOG_MODULE_REGISTER(lua_bindings, LOG_LEVEL_DBG);

/* ========== GLOBAL LUA STATE ========== */

/* Global Lua state - accessible from all modules
 * This allows external components (UDP receiver, shell commands, etc.)
 * to execute Lua scripts via lua_get_state()
 */
lua_State *lua_state = NULL;

/* ========== PERSISTENT STATE VARIABLES ========== */

/* Initialization flag - persists across script executions
 * 0 = not initialized (run initialization code)
 * 1 = initialized (run main loop code)
 */
static int initialized_flag = 0;

/* ========== IMU SENSOR DATA ========== */

/* IMU data structure for storing latest sensor reading */
typedef struct {
    float quaternion_r;       // Real component of quaternion
    float quaternion_i;       // i component of quaternion
    float quaternion_j;       // j component of quaternion
    float quaternion_k;       // k component of quaternion
    float euler_yaw;          // Yaw angle in degrees
    float euler_pitch;        // Pitch angle in degrees
    float euler_roll;         // Roll angle in degrees
    uint32_t timestamp;       // Timestamp in milliseconds
    uint8_t status;           // IMU status code
    bool valid;               // Whether the reading is valid
} imu_sensor_data_t;

// static imu_sensor_data_t s_last_imu_data = {0};
// static bool s_last_imu_valid = false;
extern imu_sensor_data_entry_t s_last_sensor_entry;
extern bool s_last_sensor_entry_valid;
K_MUTEX_DEFINE(imu_data_mutex);

/* ========== SENSOR DATA QUEUE ========== */

/* Circular queue for sensor data history
 * Proper FIFO queue: newest data pushes to tail, oldest at head
 */
#define QUEUE_SIZE 50
static sensor_packet data_queue[QUEUE_SIZE];
static int queue_head = 0;   /* Points to oldest element */
static int queue_tail = 0;   /* Points to next write position */
static int queue_count = 0;  /* Number of elements in queue */
K_MUTEX_DEFINE(queue_mutex);

/* ========== LUA LIBRARY DECLARATIONS ========== */

/* Standard Lua library open functions
 * These are declared in Lua headers but need explicit extern for clarity
 */
extern int luaopen_base(lua_State *L);
extern int luaopen_table(lua_State *L);
extern int luaopen_string(lua_State *L);
extern int luaopen_math(lua_State *L);
extern int luaopen_utf8(lua_State *L);

/* ========== SIMPLE HISTORY FUNCTIONS ========== */

/* Enqueue: Add new data to tail of queue */
void add_to_history(const sensor_packet *packet)
{
    if (!packet) return;
    
    k_mutex_lock(&queue_mutex, K_FOREVER);
    
    /* Add to tail */
    data_queue[queue_tail] = *packet;
    queue_tail = (queue_tail + 1) % QUEUE_SIZE;
    
    /* If queue is full, move head forward (drop oldest) */
    if (queue_count == QUEUE_SIZE) {
        queue_head = (queue_head + 1) % QUEUE_SIZE;
    } else {
        queue_count++;
    }
    
    k_mutex_unlock(&queue_mutex);
}

/* Get element from queue by index (0 = newest, count-1 = oldest) */
static int get_from_queue(int index, sensor_packet *packet)
{
    if (!packet || index < 0 || index >= queue_count) {
        return -1;
    }
    
    k_mutex_lock(&queue_mutex, K_FOREVER);
    
    /* Calculate position: newest is at tail-1, oldest at head
     * index 0 = newest = (tail - 1)
     * index 1 = (tail - 2)
     * index (count-1) = oldest = head
     */
    int actual_index = (queue_tail - 1 - index + QUEUE_SIZE) % QUEUE_SIZE;
    *packet = data_queue[actual_index];

    k_mutex_unlock(&queue_mutex);
    return 0;
}

/* Public accessors for non-Lua callers (e.g. shell commands) */
int sensor_history_count(void)
{
    int count;
    k_mutex_lock(&queue_mutex, K_FOREVER);
    count = queue_count;
    k_mutex_unlock(&queue_mutex);
    return count;
}

int sensor_history_get(int index, sensor_packet *packet)
{
    return get_from_queue(index, packet);
}

/* ========== LED CONTROL FUNCTIONS ========== */

/* PWM device - will be initialized if available */
static const struct device *pwm_dev = NULL;
static bool pwm_initialized = false;

/* LED to PWM channel mapping (nRF52840 DK) */
#define LED_PWM_PERIOD_US 20000  /* 20ms period = 50Hz */

/* Initialize PWM for LEDs */
static int init_led_pwm(void)
{
    if (pwm_initialized) {
        return 0;
    }
    
    pwm_dev = DEVICE_DT_GET(DT_NODELABEL(pwm0));
    if (!device_is_ready(pwm_dev)) {
        LOG_WRN("PWM device not ready, PWM functions disabled");
        return -1;
    }
    
    pwm_initialized = true;
    LOG_INF("PWM initialized for LED control");
    return 0;
}

/**
 * @brief Set LED state from Lua
 * 
 * Lua Usage: set_led(led_num, state)
 *   led_num: 1-4 (user-facing 1-indexed, converted to 0-indexed internally)
 *   state: 0 (off) or 1 (on)
 * 
 * PARAMETER EXTRACTION:
 * - Use luaL_checkinteger() for integer parameters
 * - This extracts Lua number as C long integer directly
 * - Lua will throw error if argument is not a number
 * 
 * Note: We use integers for LED control because LED numbers and states
 * are inherently discrete values (no need for floating point).
 * 
 * ERROR HANDLING:
 * - Returns two values on error: false, "error message"
 * - Returns one value on success: true
 * - Lua can check: success, err = set_led(1, 1)
 * 
 * @param L Lua state
 * @return Number of return values (1 or 2)
 */
static int lua_set_led(lua_State *L)
{
    /* STEP 1: Extract parameters as integers
     * luaL_checkinteger() will throw Lua error if argument is not a number
     * This is safe - Lua will catch the error and return to caller
     * 
     * We use integers because LED numbers are discrete (1, 2, 3, 4)
     * No need for floating point here.
     */
    int led_num = luaL_checkinteger(L, 1);  // First argument
    int state = luaL_checkinteger(L, 2);    // Second argument
    
    /* STEP 2: Convert from 1-indexed (user) to 0-indexed (hardware)
     * LEDs are labeled 1-4 on the dev kit, but DK library uses 0-3
     */
    if (led_num >= 1 && led_num <= 4) {
        led_num = led_num - 1;
    }
    
    /* STEP 3: Validate range
     * Return error if LED number is invalid
     */
    if (led_num < 0 || led_num > 3) {
        lua_pushboolean(L, 0);  // Push false
        lua_pushstring(L, "Invalid LED number (1-4)");  // Push error message
        return 2;  // Return 2 values: false, error_msg
    }
    
    /* STEP 4: Call Nordic DK LED library
     * These are hardware abstraction functions from Nordic SDK
     */
    if (state) {
        dk_set_led_on(led_num);
    } else {
        dk_set_led_off(led_num);
    }
    
    /* STEP 5: Return success
     * Push true and return 1 value
     */
    lua_pushboolean(L, 1);
    return 1;
}

/**
 * @brief Set LED brightness with hardware PWM
 * 
 * Lua Usage: set_led_pwm(led_num, brightness)
 *   led_num: 1-4 (user-facing 1-indexed)
 *   brightness: 0-100 (0=off, 100=full brightness)
 * 
 * Uses nRF52840's hardware PWM for efficient brightness control.
 * Falls back to simple on/off if PWM is not available.
 * 
 * @param L Lua state
 * @return 1 or 2 (boolean, optional error string)
 */
static int lua_set_led_pwm(lua_State *L)
{
    int led_num = luaL_checkinteger(L, 1);
    int brightness = luaL_checkinteger(L, 2);
    
    /* Convert from 1-indexed to 0-indexed */
    if (led_num >= 1 && led_num <= 4) {
        led_num = led_num - 1;
    }
    
    /* Validate LED number */
    if (led_num < 0 || led_num > 3) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Invalid LED number (1-4)");
        return 2;
    }
    
    /* Clamp brightness to 0-100 */
    if (brightness < 0) brightness = 0;
    if (brightness > 100) brightness = 100;
    
    /* Initialize PWM if needed */
    if (init_led_pwm() != 0) {
        /* PWM not available, fall back to on/off */
        if (brightness > 50) {
            dk_set_led_on(led_num);
        } else if (brightness == 0) {
            dk_set_led_off(led_num);
        } else {
            /* Simulate with blinking for middle brightness */
            dk_set_led_on(led_num);
            k_usleep(brightness * 10);
            dk_set_led_off(led_num);
        }
        lua_pushboolean(L, 1);
        return 1;
    }
    
    /* Calculate PWM pulse width (duty cycle) */
    uint32_t pulse_us = (LED_PWM_PERIOD_US * brightness) / 100;
    
    /* Set PWM for LED channel */
    int ret = pwm_set(pwm_dev, led_num, 
                     PWM_USEC(LED_PWM_PERIOD_US), 
                     PWM_USEC(pulse_us), 
                     0);
    
    if (ret != 0) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "PWM set failed: %d", ret);
        return 2;
    }
    
    lua_pushboolean(L, 1);
    return 1;
}

/**
 * @brief Pulse LED (fade in and out)
 * 
 * Lua Usage: pulse_led(led_num, duration_ms)
 *   led_num: 1-4
 *   duration_ms: Total pulse duration in milliseconds
 * 
 * Creates a smooth fade in/out effect using hardware PWM.
 * 
 * @param L Lua state
 * @return 1 (boolean)
 */
static int lua_pulse_led(lua_State *L)
{
    int led_num = luaL_checkinteger(L, 1);
    int duration = luaL_checkinteger(L, 2);
    
    /* Convert from 1-indexed to 0-indexed */
    if (led_num >= 1 && led_num <= 4) {
        led_num = led_num - 1;
    }
    
    /* Validate */
    if (led_num < 0 || led_num > 3) {
        lua_pushboolean(L, 0);
        return 1;
    }
    
    if (duration < 100) duration = 100;  /* Min 100ms */
    
    /* Initialize PWM */
    if (init_led_pwm() != 0) {
        /* Fallback to simple blink */
        dk_set_led_on(led_num);
        k_msleep(duration / 2);
        dk_set_led_off(led_num);
        k_msleep(duration / 2);
        lua_pushboolean(L, 1);
        return 1;
    }
    
    int steps = 20;  /* Number of brightness steps */
    int step_delay = duration / (steps * 2);  /* Time per step */
    
    /* Fade in */
    for (int i = 0; i <= steps; i++) {
        int brightness = (i * 100) / steps;
        uint32_t pulse_us = (LED_PWM_PERIOD_US * brightness) / 100;
        pwm_set(pwm_dev, led_num, 
               PWM_USEC(LED_PWM_PERIOD_US), 
               PWM_USEC(pulse_us), 0);
        k_msleep(step_delay);
    }
    
    /* Fade out */
    for (int i = steps; i >= 0; i--) {
        int brightness = (i * 100) / steps;
        uint32_t pulse_us = (LED_PWM_PERIOD_US * brightness) / 100;
        pwm_set(pwm_dev, led_num, 
               PWM_USEC(LED_PWM_PERIOD_US), 
               PWM_USEC(pulse_us), 0);
        k_msleep(step_delay);
    }
    
    /* Turn off */
    pwm_set(pwm_dev, led_num, PWM_USEC(LED_PWM_PERIOD_US), 0, 0);
    
    lua_pushboolean(L, 1);
    return 1;
}

/* ========== TIME SYNC FUNCTIONS ========== */

/**
 * @brief Convert a uint64 value to a decimal string.
 *
 * Lua numbers are doubles (53-bit mantissa) so a 64-bit microsecond
 * timestamp cannot be represented exactly. We pass time as a string instead.
 */
static void uint64_to_str(uint64_t val, char *buf, size_t size)
{
    char tmp[21]; /* max 20 digits for uint64 */
    int i = 0;
    if (val == 0) {
        tmp[i++] = '0';
    } else {
        while (val > 0 && i < 20) {
            tmp[i++] = '0' + (int)(val % 10);
            val /= 10;
        }
    }
    int j;
    for (j = 0; j < i && j < (int)size - 1; j++) {
        buf[j] = tmp[i - 1 - j];
    }
    buf[j] = '\0';
}

/**
 * @brief Get the current OpenThread network time.
 *
 * Lua Usage: time_str, status = get_network_time_us()
 * Returns: network time in microseconds as a string, sync status integer
 *          (status: -1=unsynced, 0=resync needed, 1=synchronized)
 */
static int lua_get_network_time_us(lua_State *L)
{
    uint64_t time_us = 0;
    int status = 0;
    coap_server_get_network_time(&time_us, &status);
    char buf[24];
    uint64_to_str(time_us, buf, sizeof(buf));
    lua_pushstring(L, buf);
    lua_pushinteger(L, status);
    return 2;
}

/**
 * @brief Precise wait until OT network time reaches a target.
 *
 * Lua Usage: ok = wait_until_us(target_str [, timeout_ms])
 *   target_str: target network time in microseconds (string)
 *   timeout_ms: max time to wait, default 10000 ms
 * Returns: true if fired on time, false + "timeout" if exceeded.
 *
 * Uses k_msleep for the bulk wait, then a short busy-spin. Note: the local
 * clock (k_uptime_get) is millisecond-granular, so effective precision is
 * ~1ms, not microsecond.
 */
static int lua_wait_until_us(lua_State *L)
{
    const char *target_str = luaL_checkstring(L, 1);
    int timeout_ms = luaL_optinteger(L, 2, 10000);
    uint64_t target = (uint64_t)strtoull(target_str, NULL, 10);
    uint32_t deadline = k_uptime_get_32() + (uint32_t)timeout_ms;

    /* Read OT time and local time together to build a mapping */
    uint64_t ot_now = 0;
    int status = 0;
    coap_server_get_network_time(&ot_now, &status);
    int64_t local_now_us = (int64_t)k_uptime_get() * 1000;

    int64_t delta_us = (int64_t)(target - ot_now);
    int64_t local_target_us = local_now_us + delta_us;

    /* If target is already in the past, fire immediately */
    if (delta_us <= 0) {
        lua_pushboolean(L, 1);
        return 1;
    }

    /* Coarse sleep: k_msleep for the bulk, wake ~2ms early */
    int64_t sleep_ms = (delta_us / 1000) - 2;
    if (sleep_ms > 0) {
        k_msleep((int32_t)(sleep_ms > INT32_MAX ? INT32_MAX : sleep_ms));
    }

    /* Tight spin for the last ~2ms using local time */
    while (1) {
        int64_t now_us = (int64_t)k_uptime_get() * 1000;
        if (now_us >= local_target_us) {
            lua_pushboolean(L, 1);
            return 1;
        }
        if (k_uptime_get_32() >= deadline) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "timeout");
            return 2;
        }
    }
}

/* ========== COAP CLIENT CONTROL FUNCTIONS ========== */

/**
 * @brief Get sensor data by address AND resource (for multiple sensors on same device)
 * 
 * Lua Usage: data = get_sensor_data_by_resource("fd00::1", "sensor")
 *            data = get_sensor_data_by_resource("fd00::1", "imu")
 * Returns: table with sensor information or nil if no data
 * 
 * Use this when you have multiple sensors on the same device:
 *   observe_server("fd00::1", "sensor")  -- distance sensor
 *   observe_server("fd00::1", "imu")     -- IMU sensor
 *   
 *   distance = get_sensor_data_by_resource("fd00::1", "sensor")
 *   imu = get_sensor_data_by_resource("fd00::1", "imu")
 * 
 * @param L Lua state
 * @return 1 (table or nil)
 */
static int lua_get_sensor_data_by_resource(lua_State *L)
{
    /* Get address and resource arguments from Lua */
    const char *address = luaL_checkstring(L, 1);
    const char *resource = luaL_checkstring(L, 2);
    
    /* Get sensor data from specific server + resource */
    sensor_packet packet;
    int ret = coap_get_sensor_data_by_resource(address, resource, &packet);
    
    /* Check if data is valid */
    if (ret < 0 || !sensor_packet_is_valid(&packet)) {
        lua_pushnil(L);
        return 1;
    }
    
    /* Add to history buffer */
    add_to_history(&packet);
    
    /* Create Lua table for return value as an ARRAY */
    lua_createtable(L, 5, 0);
    
    /* Parse sensor-specific data */
    if (packet.sensor_id == SENSOR_TYPE_DISTANCE) {
        distance_data dist_data;
        if (unpack_distance_data(&packet, &dist_data) == 0) {
            char buf[16];
            
            snprintf(buf, sizeof(buf), "%u", dist_data.distance_mm);
            lua_pushstring(L, buf);
            lua_seti(L, -2, 1);
            
            snprintf(buf, sizeof(buf), "%u", dist_data.confidence);
            lua_pushstring(L, buf);
            lua_seti(L, -2, 5);
        } else {
            lua_pushstring(L, "0");
            lua_seti(L, -2, 1);
            lua_pushstring(L, "0");
            lua_seti(L, -2, 5);
        }
    } else {
        /* Unknown sensor type - just return raw data length as placeholder */
        lua_pushstring(L, "0");
        lua_seti(L, -2, 1);
        lua_pushstring(L, "0");
        lua_seti(L, -2, 5);
    }
    
    char buf[16];
    snprintf(buf, sizeof(buf), "%u", packet.sensor_id);
    lua_pushstring(L, buf);
    lua_seti(L, -2, 2);
    
    snprintf(buf, sizeof(buf), "%u", packet.data_len);
    lua_pushstring(L, buf);
    lua_seti(L, -2, 3);
    
    lua_pushboolean(L, sensor_packet_is_valid(&packet));
    lua_seti(L, -2, 4);
    
    return 1;
}

/**
 * @brief Reset CoAP observer (stop receiving notifications)
 * 
 * Lua Usage: reset_observer()
 * Returns: true on success
 * 
 * This sends a CoAP OBSERVE deregister request to the server
 * and clears all local observation state.
 * 
 * THREAD SAFETY:
 * - coap_reset_observer() uses internal mutexes
 * - Safe to call from Lua execution context
 * - Will properly deregister even if called multiple times
 * 
 * @param L Lua state
 * @return 1 (boolean)
 */
static int lua_reset_observer(lua_State *L)
{
    /* Call C function to reset observer state
     * This is defined in coap_client_logic.c
     * It handles all CoAP protocol details
     */
    coap_reset_observer();
    
    /* Return success */
    lua_pushboolean(L, 1);
    return 1;
}

/**
 * @brief Start CoAP observer for a specific server (combined function)
 * 
 * Lua Usage: observe_server(address, [resource])
 *   address: IPv6 address of the server to observe
 *   resource: Optional resource path (defaults to "sensor")
 * Returns: true on success, false + error on failure
 * 
 * This is the PREFERRED function for multi-server scenarios.
 * It directly passes the address to the observation function without
 * storing it in intermediate state, avoiding race conditions when
 * observing multiple servers in a loop.
 * 
 * @param L Lua state
 * @return 1 (boolean) or 2 (boolean + error string)
 */
static int lua_observe_server(lua_State *L)
{
    /* Get required address parameter */
    const char *server_addr = luaL_checkstring(L, 1);
    
    if (!server_addr || strlen(server_addr) == 0) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Invalid server address");
        return 2;
    }
    
    /* Get optional resource parameter, default to "sensor" */
    const char *resource = luaL_optstring(L, 2, "sensor");
    
    /* Call C function directly with the provided address */
    int ret = coap_observe_server_by_address(server_addr, resource);
    
    if (ret == 0) {
        lua_pushboolean(L, 1);
        return 1;
    } else {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "Failed to send OBSERVE request: %d", ret);
        return 2;
    }
}

/**
 * @brief Get historical sensor data
 * 
 * Lua Usage: data = get_history(index)
 *   index: 0 = most recent, 1 = second most recent, etc.
 * Returns: table with sensor data or nil if index out of range
 * 
 * Example:
 *   current = get_history(0)     -- most recent
 *   previous = get_history(1)    -- one reading ago
 *   old = get_history(10)        -- 10 readings ago
 * 
 * @param L Lua state
 * @return 1 (table or nil)
 */
static int lua_get_history(lua_State *L)
{
    int index = luaL_checkinteger(L, 1);
    
    /* Get from queue */
    sensor_packet packet;
    if (get_from_queue(index, &packet) != 0) {
        lua_pushnil(L);
        return 1;
    }
    
    /* Create Lua table */
    lua_createtable(L, 5, 0);
    
    /* Parse sensor data like get_sensor_data_by_resource does */
    if (packet.sensor_id == SENSOR_TYPE_DISTANCE) {
        distance_data dist_data;
        if (unpack_distance_data(&packet, &dist_data) == 0) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%u", dist_data.distance_mm);
            lua_pushstring(L, buf);
            lua_seti(L, -2, 1);
            
            snprintf(buf, sizeof(buf), "%u", dist_data.confidence);
            lua_pushstring(L, buf);
            lua_seti(L, -2, 5);
        }
    }
    
    char buf[16];
    snprintf(buf, sizeof(buf), "%u", packet.sensor_id);
    lua_pushstring(L, buf);
    lua_seti(L, -2, 2);
    
    snprintf(buf, sizeof(buf), "%u", packet.timestamp);
    lua_pushstring(L, buf);
    lua_seti(L, -2, 3);
    
    lua_pushboolean(L, sensor_packet_is_valid(&packet));
    lua_seti(L, -2, 4);
    
    return 1;
}

/**
 * @brief Get number of historical entries available
 * 
 * Lua Usage: count = get_history_count()
 * Returns: number of available history entries (0 to 50)
 * 
 * @param L Lua state
 * @return 1 (integer as string)
 */
static int lua_get_history_count(lua_State *L)
{
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", queue_count);
    lua_pushstring(L, buf);
    return 1;
}

/**
 * @brief Get initialization flag
 * 
 * Lua Usage: flag = get_initialized()
 * Returns: "0" or "1" (as string)
 * 
 * This allows Lua scripts to check if the device has been initialized.
 * Scripts can use this to decide whether to run initialization code
 * or normal operation code.
 * 
 * RETURNS STRING INSTEAD OF INTEGER:
 * - Due to LUA_32BITS + LUA_FLOAT_FLOAT configuration bug
 * - lua_pushinteger() has broken range checking in luaconf.h
 * - String conversion is the standard embedded Lua workaround
 * 
 * @param L Lua state
 * @return 1 (string: "0" or "1")
 */
static int lua_get_initialized(lua_State *L)
{
    /* Convert to string to avoid Lua 32-bit integer conversion bug */
    char buf[4];
    snprintf(buf, sizeof(buf), "%d", initialized_flag);
    lua_pushstring(L, buf);
    return 1;
}

/**
 * @brief Set initialization flag
 * 
 * Lua Usage: set_initialized("1") or set_initialized(1)
 * Returns: true
 * 
 * Sets the persistent initialization flag. Use set_initialized("1") after
 * completing initialization to mark the device as ready for normal operation.
 * 
 * ACCEPTS STRING OR NUMBER:
 * - Checks if argument is string first (lua_isstring)
 * - Falls back to number for compatibility (lua_isnumber)
 * - This handles both set_initialized("1") and set_initialized(1)
 * 
 * @param L Lua state
 * @return 1 (boolean)
 */
static int lua_set_initialized(lua_State *L)
{
    int value = 0;
    
    /* Accept either string or number */
    if (lua_isstring(L, 1)) {
        const char *str = lua_tostring(L, 1);
        value = atoi(str);
    } else if (lua_isnumber(L, 1)) {
        /* Try to get as number (may not work due to Lua bug, but try anyway) */
        value = (int)lua_tonumber(L, 1);
    }
    
    initialized_flag = (value != 0) ? 1 : 0;
    
    LOG_INF("Initialization flag set to: %d", initialized_flag);
    
    lua_pushboolean(L, 1);
    return 1;
}

/**
 * @brief Reset initialization flag to 0
 * 
 * C API function (not exposed to Lua) to reset the initialized_flag
 * when a new script is loaded. This ensures each new script starts
 * with the flag at 0, allowing it to run initialization code.
 * 
 * Called by udp_lua_receiver when a new script arrives.
 */
void lua_reset_initialized_flag(void)
{
    initialized_flag = 0;
    LOG_INF("Initialization flag reset to 0 for new script");
}


/* ========== SAFE PRINT FUNCTION ========== */

/**
 * @brief Safe logging function for Lua
 * 
 * Lua Usage: log("message", value1, value2, ...)
 * 
 * WHY THIS IS CRITICAL:
 * - Lua's default print() uses stdout which crashes with LittleFS filesystem
 * - LittleFS and stdout share underlying file descriptors
 * - This implementation uses Zephyr's printk() which writes to RTT/UART
 * 
 * FLOAT HANDLING (WITH FPU ENABLED):
 * - We can safely use lua_tonumber() to get doubles
 * - We can safely use snprintf() with %f formatting
 * - FPU handles all floating point operations in hardware
 * - CONFIG_CBPRINTF_FP_SUPPORT=y enables float formatting in printk()
 * 
 * @param L Lua state
 * @return 0 (no return values)
 */
static int lua_log(lua_State *L)
{
    int nargs = lua_gettop(L);  // Get number of arguments
    char buffer[512];           // Output buffer
    int offset = 0;             // Current position in buffer
    
    /* Iterate through all arguments */
    for (int i = 1; i <= nargs && offset < sizeof(buffer) - 1; i++) {
        /* Add space between arguments */
        if (i > 1) {
            buffer[offset++] = ' ';
        }
        
        const char *str = NULL;
        
        /* Handle different Lua types */
        if (lua_isstring(L, i)) {
            /* String - extract directly */
            str = lua_tostring(L, i);
            
        } else if (lua_isnumber(L, i)) {
            /* Number - WITH FPU, we can safely use float formatting!
             * 
             * This is much simpler than integer conversion.
             * snprintf() with %f is safe because:
             * 1. FPU is enabled in hardware (-mfpu=fpv5-sp-d16 -mfloat-abi=hard)
             * 2. Newlib has full printf support (CONFIG_NEWLIB_LIBC=y)
             * 3. CONFIG_FPU=y enables FPU in Zephyr
             * 4. No risk of hard fault with proper configuration
             */
            double num = lua_tonumber(L, i);
            int written = snprintf(buffer + offset, sizeof(buffer) - offset,
                                  "%.2f", num);
            if (written > 0) {
                offset += written;
            }
            continue;  // Already added to buffer
            
        } else if (lua_isboolean(L, i)) {
            str = lua_toboolean(L, i) ? "true" : "false";
            
        } else if (lua_isnil(L, i)) {
            str = "nil";
            
        } else {
            /* Unknown type - print type name */
            str = luaL_typename(L, i);
        }
        
        /* Copy string to buffer */
        if (str) {
            int len = strlen(str);
            int copy_len = (sizeof(buffer) - offset - 1 < len) ?
                          (sizeof(buffer) - offset - 1) : len;
            memcpy(buffer + offset, str, copy_len);
            offset += copy_len;
        }
    }
    
    buffer[offset] = '\0';  // Null terminate
    
    /* Output using Zephyr's printk (RTT/UART output)
     * This is safe - does not conflict with filesystem
     */
    printk("[LUA] %s\n", buffer);
    
    return 0;  // No return values
}

/**
 * @brief Override Lua's default print() function
 * 
 * This redirects print() calls to our safe log() implementation.
 * Registered as "print" to replace the standard library version.
 * 
 * @param L Lua state
 * @return 0
 */
static int lua_print(lua_State *L)
{
    return lua_log(L);
}

/* ========== IMU SENSOR FUNCTIONS ========== */

/**
 * @brief Update IMU data from sensor event
 * 
 * Called from main loop to store latest IMU reading
 * Makes the data available to Lua scripts
 * 
 * @param value SH2 sensor value containing quaternion data
 */
void lua_update_imu_data(sh2_SensorValue_t *value)
{
    if (!value || value->sensorId != SH2_ROTATION_VECTOR) {
        return;
    }
    
    k_mutex_lock(&imu_data_mutex, K_FOREVER);
    
    // Extract quaternion components
    s_last_imu_data.quaternion_r = value->un.rotationVector.real;
    s_last_imu_data.quaternion_i = value->un.rotationVector.i;
    s_last_imu_data.quaternion_j = value->un.rotationVector.j;
    s_last_imu_data.quaternion_k = value->un.rotationVector.k;
    
    // Convert to Euler angles
    imu_quaternion_to_ypr(s_last_imu_data.quaternion_r,
                          s_last_imu_data.quaternion_i,
                          s_last_imu_data.quaternion_j,
                          s_last_imu_data.quaternion_k,
                          &s_last_imu_data.euler_yaw,
                          &s_last_imu_data.euler_pitch,
                          &s_last_imu_data.euler_roll);
    
    // Convert radians to degrees for Euler angles
    s_last_imu_data.euler_yaw *= (180.0f / 3.14159265f);
    s_last_imu_data.euler_pitch *= (180.0f / 3.14159265f);
    s_last_imu_data.euler_roll *= (180.0f / 3.14159265f);
    
    s_last_imu_data.valid = true;
    s_last_imu_valid = true;
    
    k_mutex_unlock(&imu_data_mutex);
}

/**
 * @brief Get latest IMU sensor reading as Lua table
 * 
 * Lua Usage: imu = get_imu_latest()
 * Returns: Table with quaternion, Euler angles, and validity
 * 
 * Table format:
 * {
 *   quat_r = float,      -- Quaternion real component
 *   quat_i = float,      -- Quaternion imaginary i
 *   quat_j = float,      -- Quaternion imaginary j
 *   quat_k = float,      -- Quaternion imaginary k
 *   yaw = float,         -- Yaw angle in degrees
 *   pitch = float,       -- Pitch angle in degrees
 *   roll = float,        -- Roll angle in degrees
 *   valid = boolean      -- Whether reading is valid
 * }
 * 
 * @param L Lua state
 * @return 1 (table or nil)
 */
static int lua_get_imu_latest(lua_State *L)
{
    k_mutex_lock(&imu_data_mutex, K_FOREVER);
    
    if (!s_last_imu_valid) {
        k_mutex_unlock(&imu_data_mutex);
        lua_pushnil(L);
        return 1;
    }
    
    // Create Lua table with 8 fields
    lua_createtable(L, 0, 8);
    
    // Push quaternion values
    lua_pushnumber(L, s_last_imu_data.quaternion_r);
    lua_setfield(L, -2, "quat_r");
    
    lua_pushnumber(L, s_last_imu_data.quaternion_i);
    lua_setfield(L, -2, "quat_i");
    
    lua_pushnumber(L, s_last_imu_data.quaternion_j);
    lua_setfield(L, -2, "quat_j");
    
    lua_pushnumber(L, s_last_imu_data.quaternion_k);
    lua_setfield(L, -2, "quat_k");
    
    // Push Euler angles
    lua_pushnumber(L, s_last_imu_data.euler_yaw);
    lua_setfield(L, -2, "yaw");
    
    lua_pushnumber(L, s_last_imu_data.euler_pitch);
    lua_setfield(L, -2, "pitch");
    
    lua_pushnumber(L, s_last_imu_data.euler_roll);
    lua_setfield(L, -2, "roll");
    
    // Push validity
    lua_pushboolean(L, s_last_imu_data.valid);
    lua_setfield(L, -2, "valid");
    
    k_mutex_unlock(&imu_data_mutex);
    return 1;
}

/**
 * @brief Get specific IMU field value
 * 
 * Lua Usage: yaw = get_imu("yaw")
 *            pitch = get_imu("pitch")
 *            roll = get_imu("roll")
 *            r = get_imu("quat_r")
 *            i = get_imu("quat_i")
 *            j = get_imu("quat_j")
 *            k = get_imu("quat_k")
 * 
 * Returns: Float value or nil if invalid
 * 
 * Valid field names:
 * - "yaw", "pitch", "roll" - Euler angles in degrees
 * - "quat_r", "quat_i", "quat_j", "quat_k" - Quaternion components
 * 
 * @param L Lua state
 * @return 1 (number or nil)
 */
static int lua_get_imu(lua_State *L)
{
    // If no arguments, return full table like get_imu_latest()
    if (lua_gettop(L) == 0) {
        return lua_get_imu_latest(L);
    }

    const char *field = luaL_optstring(L, 1, "");
    
    k_mutex_lock(&imu_data_mutex, K_FOREVER);
    
    if (!s_last_imu_valid) {
        k_mutex_unlock(&imu_data_mutex);
        lua_pushnil(L);
        return 1;
    }
    
    float value = 0.0f;
    bool found = false;
    
    if (strcmp(field, "yaw") == 0) {
        value = s_last_imu_data.euler_yaw;
        found = true;
    } else if (strcmp(field, "pitch") == 0) {
        value = s_last_imu_data.euler_pitch;
        found = true;
    } else if (strcmp(field, "roll") == 0) {
        value = s_last_imu_data.euler_roll;
        found = true;
    } else if (strcmp(field, "quat_r") == 0) {
        value = s_last_imu_data.quaternion_r;
        found = true;
    } else if (strcmp(field, "quat_i") == 0) {
        value = s_last_imu_data.quaternion_i;
        found = true;
    } else if (strcmp(field, "quat_j") == 0) {
        value = s_last_imu_data.quaternion_j;
        found = true;
    } else if (strcmp(field, "quat_k") == 0) {
        value = s_last_imu_data.quaternion_k;
        found = true;
    }
    
    k_mutex_unlock(&imu_data_mutex);
    
    if (found) {
        lua_pushnumber(L, value);
    } else {
        lua_pushnil(L);
    }
    
    return 1;
}

/* ========== FUNCTION REGISTRATION ========== */

/**
 * @brief Register all C functions with Lua VM
 * 
 * This makes C functions callable from Lua scripts.
 * Each function is registered as a global Lua function.
 * 
 * REGISTRATION PATTERN:
 * 1. lua_pushcfunction(L, c_function) - Push C function pointer
 * 2. lua_setglobal(L, "lua_name") - Assign to global variable
 * 
 * After registration, Lua scripts can call:
 *   set_led(1, 1)
 *   data = get_sensor_data_by_resource("fd00::1", "sensor")
 *   log("Hello from Lua")
 * 
 * @param L Lua state
 */
void lua_register_functions(lua_State *L)
{
    /* LED Control */
    lua_pushcfunction(L, lua_set_led);
    lua_setglobal(L, "set_led");
    
    lua_pushcfunction(L, lua_set_led_pwm);
    lua_setglobal(L, "set_led_pwm");
    
    lua_pushcfunction(L, lua_pulse_led);
    lua_setglobal(L, "pulse_led");

    /* Time Sync */
    lua_pushcfunction(L, lua_get_network_time_us);
    lua_setglobal(L, "get_network_time_us");

    lua_pushcfunction(L, lua_wait_until_us);
    lua_setglobal(L, "wait_until_us");

    /* CoAP Client Control */
    lua_pushcfunction(L, lua_get_sensor_data_by_resource);
    lua_setglobal(L, "get_sensor_data_by_resource");
    
    lua_pushcfunction(L, lua_reset_observer);
    lua_setglobal(L, "reset_observer");
    
    lua_pushcfunction(L, lua_observe_server);
    lua_setglobal(L, "observe_server");
    
    /* History Access */
    lua_pushcfunction(L, lua_get_history);
    lua_setglobal(L, "get_history");
    
    lua_pushcfunction(L, lua_get_history_count);
    lua_setglobal(L, "get_history_count");
    
    /* Persistent State Control */
    lua_pushcfunction(L, lua_get_initialized);
    lua_setglobal(L, "get_initialized");
    
    lua_pushcfunction(L, lua_set_initialized);
    lua_setglobal(L, "set_initialized");

    /* IMU Sensor */
    lua_pushcfunction(L, lua_get_imu);
    lua_setglobal(L, "get_imu");
    
    lua_pushcfunction(L, lua_get_imu_latest);
    lua_setglobal(L, "get_imu_latest");
    
    /* Safe Logging */
    lua_pushcfunction(L, lua_log);
    lua_setglobal(L, "log");
    
    LOG_INF("Lua functions registered successfully");
}

/* ========== LUA INITIALIZATION ========== */

/**
 * @brief Initialize Lua virtual machine
 * 
 * This creates a new Lua state and sets up the environment:
 * 1. Create Lua VM
 * 2. Load standard libraries (base, table, string, math, utf8)
 * 3. Override print() and tostring() for safety
 * 4. Register our C functions
 * 
 * STANDARD LIBRARIES:
 * - base: Basic functions (type, pairs, ipairs, etc.)
 * - table: Table manipulation (table.insert, table.sort, etc.)
 * - string: String functions (string.sub, string.find, etc.)
 * - math: Math functions (math.abs, math.floor, etc.)
 * - utf8: UTF-8 string handling
 * 
 * NOT LOADED (to save memory):
 * - io: File I/O (use our custom file functions instead)
 * - os: OS functions (not applicable in embedded)
 * - debug: Debugging library (too large for embedded)
 * - package: Module loading (not needed)
 * 
 * CRITICAL OVERRIDES:
 * - print() -> lua_print() to avoid stdout crash
 * - tostring() not overridden here (could be added if needed)
 * 
 * @return 0 on success, negative error code on failure
 */
int lua_init(void)
{
    /* STEP 1: Create new Lua state
     * luaL_newstate() allocates memory for Lua VM
     * Returns NULL if memory allocation fails
     */
    lua_state = luaL_newstate();
    if (!lua_state) {
        LOG_ERR("Failed to create Lua state");
        return -ENOMEM;
    }
    
    /* STEP 2: Load base library
     * luaL_requiref() loads library and leaves it on stack
     * lua_pop() removes it from stack (we don't need it there)
     */
    luaL_requiref(lua_state, LUA_GNAME, luaopen_base, 1);
    lua_pop(lua_state, 1);
    
    /* STEP 3: Override print() BEFORE user code runs
     * CRITICAL: Must override default print() to prevent stdout crash
     * The default print() uses stdout which conflicts with LittleFS
     */
    lua_pushcfunction(lua_state, lua_print);
    lua_setglobal(lua_state, "print");
    
    /* STEP 4: Load other standard libraries */
    luaL_requiref(lua_state, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(lua_state, 1);
    
    luaL_requiref(lua_state, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(lua_state, 1);
    
    luaL_requiref(lua_state, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(lua_state, 1);
    
    luaL_requiref(lua_state, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(lua_state, 1);
    
    /* STEP 5: Register our custom C functions */
    lua_register_functions(lua_state);
    
    LOG_INF("Lua initialized with CoAP client/server bindings");
    return 0;
}

/**
 * @brief Get global Lua state
 * 
 * Provides access to Lua VM for external modules.
 * Used by UDP receiver, shell commands, etc. to execute Lua code.
 * 
 * @return Lua state pointer, or NULL if not initialized
 */
lua_State *lua_get_state(void)
{
    return lua_state;
}
