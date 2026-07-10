
#include "lua_bindings.h"
#include <stdbool.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include <stdio.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <openthread/ip6.h>
#include "sensor_data.h"
#include "sensor_types.h"
#include "coap_endpoints.h"
#include "peer_data_store.h"

LOG_MODULE_REGISTER(lua_bindings, LOG_LEVEL_DBG);

// Function prototypes for simplified motor control
void motor_turn_on(void);
void motor_turn_off(void);

// Externs for variables from main.c (declare as needed)
extern char g_sensor_server_addr[];
extern bool g_registered_with_server;
extern bool s_light_on;
extern bool s_filesystem_mounted;
extern int g_client_count;
extern struct fs_mount_t *mountpoint;
extern int sensor_buffer_get_count(void);
extern void motor_set(bool enable);
extern void light_set(bool on);
/* REMOVED dk_set_led functions - LED pins conflict with motor control */
extern imu_sensor_data_entry_t s_last_sensor_entry;
extern bool s_last_sensor_entry_valid;

/* Motor control configuration variables */
extern uint32_t g_lidar_threshold_mm;
// Simplified motor control - no auto-control variables needed

// Forward declarations
static int lua_get_imu_latest(lua_State *L);

// Lua binding implementations (simplified motor control)
static int lua_motor_enable(lua_State *L)
{
    int enable = luaL_optinteger(L, 1, 0);
    LOG_INF("LUA MOTOR CONTROL: motor_enable(%d) called", enable);
    if (enable) {
        motor_turn_on();
    } else {
        motor_turn_off();
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_motor_disable(lua_State *L)
{
    LOG_INF("LUA MOTOR CONTROL: motor_disable() called");
    motor_turn_off();
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_motor_on(lua_State *L)
{
    LOG_INF("LUA MOTOR CONTROL: motor_on() called - turning motor ON");
    motor_turn_on();
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_motor_off(lua_State *L)
{
    LOG_INF("LUA MOTOR CONTROL: motor_off() called - turning motor OFF");
    motor_turn_off();
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_led_on(lua_State *L)
{
    int led_num = luaL_optinteger(L, 1, 0);
    // LED control disabled - all LED pins are used by motor control
    LOG_WRN("LED control disabled: LED pins are used by motor (led_num=%d)", led_num);
    lua_pushboolean(L, 0);
    lua_pushstring(L, "LED control disabled - pins used by motor");
    return 2;
}

static int lua_led_off(lua_State *L)
{
    int led_num = luaL_optinteger(L, 1, 0);
    // LED control disabled - all LED pins are used by motor control
    LOG_WRN("LED control disabled: LED pins are used by motor (led_num=%d)", led_num);
    lua_pushboolean(L, 0);
    lua_pushstring(L, "LED control disabled - pins used by motor");
    return 2;
    return 1;
}

static int lua_get_imu(lua_State *L)
{
    // If no arguments, return full table like get_imu_latest()
    if (lua_gettop(L) == 0) {
        return lua_get_imu_latest(L);
    }
    
    // Otherwise expect a sensor type string
    const char *sensor_type = luaL_optstring(L, 1, "");
    if (!s_last_sensor_entry_valid) {
        lua_pushnil(L);
        return 1;
    }
    if (strcmp(sensor_type, "yaw") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.euler_yaw);
    } else if (strcmp(sensor_type, "pitch") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.euler_pitch);
    } else if (strcmp(sensor_type, "roll") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.euler_roll);
    } else if (strcmp(sensor_type, "quat_r") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.quaternion_r);
    } else if (strcmp(sensor_type, "quat_i") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.quaternion_i);
    } else if (strcmp(sensor_type, "quat_j") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.quaternion_j);
    } else if (strcmp(sensor_type, "quat_k") == 0) {
        lua_pushnumber(L, s_last_sensor_entry.quaternion_k);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int lua_get_imu_latest(lua_State *L)
{
    if (!s_last_sensor_entry_valid) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 8);
    lua_pushnumber(L, s_last_sensor_entry.quaternion_r);
    lua_setfield(L, -2, "quat_r");
    lua_pushnumber(L, s_last_sensor_entry.quaternion_i);
    lua_setfield(L, -2, "quat_i");
    lua_pushnumber(L, s_last_sensor_entry.quaternion_j);
    lua_setfield(L, -2, "quat_j");
    lua_pushnumber(L, s_last_sensor_entry.quaternion_k);
    lua_setfield(L, -2, "quat_k");
    lua_pushnumber(L, s_last_sensor_entry.euler_yaw);
    lua_setfield(L, -2, "yaw");
    lua_pushnumber(L, s_last_sensor_entry.euler_pitch);
    lua_setfield(L, -2, "pitch");
    lua_pushnumber(L, s_last_sensor_entry.euler_roll);
    lua_setfield(L, -2, "roll");
    lua_pushboolean(L, s_last_sensor_entry.valid);
    lua_setfield(L, -2, "valid");
    return 1;
}

static int lua_get_status(lua_State *L)
{
    lua_createtable(L, 0, 8);
    lua_pushstring(L, g_sensor_server_addr);
    lua_setfield(L, -2, "server");
    lua_pushboolean(L, g_registered_with_server);
    lua_setfield(L, -2, "registered");
    lua_pushinteger(L, sensor_buffer_get_count());
    lua_setfield(L, -2, "buffer_count");
    lua_pushboolean(L, s_light_on);
    lua_setfield(L, -2, "led_state");
    // Simple motor status - use shell commands for accurate state
    lua_pushstring(L, "SIMPLE_CONTROL");
    lua_setfield(L, -2, "motor_state");
    lua_pushboolean(L, s_filesystem_mounted);
    lua_setfield(L, -2, "filesystem");
    lua_pushinteger(L, g_client_count);
    lua_setfield(L, -2, "client_count");
    return 1;
}

/**
 * @brief Lua logging function - safe replacement for print()
 * 
 * IMPORTANT: LittleFS and Lua I/O libraries conflict!
 * - Lua's print() tries to use stdout which crashes with LittleFS
 * - Use this log() function instead in Lua scripts
 * 
 * Usage in Lua:
 *   log("Simple message")
 *   log("Value:", 123)
 *   log("Multiple", "arguments", 456)
 */
static int lua_log(lua_State *L)
{
    int nargs = lua_gettop(L);
    char buffer[512];
    int offset = 0;
    
    for (int i = 1; i <= nargs && offset < sizeof(buffer) - 1; i++) {
        if (i > 1) {
            buffer[offset++] = ' ';
        }
        
        const char *str = NULL;
        if (lua_isstring(L, i)) {
            str = lua_tostring(L, i);
        } else if (lua_isnumber(L, i)) {
            double num = lua_tonumber(L, i);
            int written = snprintf(buffer + offset, sizeof(buffer) - offset, "%.7g", num);
            if (written > 0) {
                offset += written;
            }
            continue;
        } else if (lua_isboolean(L, i)) {
            str = lua_toboolean(L, i) ? "true" : "false";
        } else if (lua_isnil(L, i)) {
            str = "nil";
        } else {
            str = luaL_typename(L, i);
        }
        
        if (str) {
            int len = strlen(str);
            int copy_len = (sizeof(buffer) - offset - 1 < len) ? 
                          (sizeof(buffer) - offset - 1) : len;
            memcpy(buffer + offset, str, copy_len);
            offset += copy_len;
        }
    }
    buffer[offset] = '\0';
    
    // Use Zephyr logging instead of stdout
    printk("[LUA] %s\n", buffer);
    
    return 0;
}

/**
 * @brief Safe print() replacement that redirects to log()
 * This function is registered as "print" to override Lua's default print()
 */
static int lua_print(lua_State *L)
{
    return lua_log(L);
}

/**
 * @brief Safe tostring() replacement that doesn't use stdout
 * CRITICAL: Lua's string concatenation (..) uses tostring() internally
 * The default tostring() can crash with LittleFS, so we override it
 */
static int lua_tostring_safe(lua_State *L)
{
    char buffer[128];
    
    if (lua_isstring(L, 1)) {
        lua_pushvalue(L, 1);  // Already a string, return as-is
    } else if (lua_isnumber(L, 1)) {
        double num = lua_tonumber(L, 1);
        snprintf(buffer, sizeof(buffer), "%.7g", num);
        lua_pushstring(L, buffer);
    } else if (lua_isboolean(L, 1)) {
        lua_pushstring(L, lua_toboolean(L, 1) ? "true" : "false");
    } else if (lua_isnil(L, 1)) {
        lua_pushstring(L, "nil");
    } else if (lua_istable(L, 1)) {
        snprintf(buffer, sizeof(buffer), "table: %p", lua_topointer(L, 1));
        lua_pushstring(L, buffer);
    } else if (lua_isfunction(L, 1)) {
        snprintf(buffer, sizeof(buffer), "function: %p", lua_topointer(L, 1));
        lua_pushstring(L, buffer);
    } else {
        snprintf(buffer, sizeof(buffer), "%s: %p", 
                luaL_typename(L, 1), lua_topointer(L, 1));
        lua_pushstring(L, buffer);
    }
    
    return 1;
}

static int lua_write_file(lua_State *L)
{
    const char *filename = luaL_checkstring(L, 1);
    const char *content = luaL_checkstring(L, 2);
    if (!s_filesystem_mounted) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Filesystem not mounted");
        return 2;
    }
    struct fs_file_t file;
    int rc;
    char full_path[255];
    fs_file_t_init(&file);
    snprintf(full_path, sizeof(full_path), "%s/%s", mountpoint->mnt_point, filename);
    rc = fs_open(&file, full_path, FS_O_CREATE | FS_O_WRITE);
    if (rc < 0) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "Failed to open file: %d", rc);
        return 2;
    }
    rc = fs_write(&file, content, strlen(content));
    fs_close(&file);
    if (rc < 0) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "Failed to write file: %d", rc);
        return 2;
    }
    lua_pushboolean(L, 1);
    lua_pushfstring(L, "Written %d bytes to %s", rc, filename);
    return 2;
}

static int lua_read_file(lua_State *L)
{
    const char *filename = luaL_checkstring(L, 1);
    if (!s_filesystem_mounted) {
        lua_pushnil(L);
        lua_pushstring(L, "Filesystem not mounted");
        return 2;
    }
    struct fs_file_t file;
    int rc;
    char full_path[255];
    char buffer[512];
    fs_file_t_init(&file);
    snprintf(full_path, sizeof(full_path), "%s/%s", mountpoint->mnt_point, filename);
    rc = fs_open(&file, full_path, FS_O_READ);
    if (rc < 0) {
        lua_pushnil(L);
        lua_pushfstring(L, "Failed to open file: %d", rc);
        return 2;
    }
    rc = fs_read(&file, buffer, sizeof(buffer) - 1);
    fs_close(&file);
    if (rc < 0) {
        lua_pushnil(L);
        lua_pushfstring(L, "Failed to read file: %d", rc);
        return 2;
    }
    buffer[rc] = '\0';
    lua_pushstring(L, buffer);
    return 1;
}

/* Get peer LiDAR data (for IMU device receiving LiDAR data from peer) */
static int lua_get_peer_lidar(lua_State *L)
{
    lidar_sensor_data_entry_t lidar_data;
    
    if (!peer_data_store_get_latest_lidar(&lidar_data)) {
        lua_pushnil(L);
        lua_pushstring(L, "No peer LiDAR data available");
        return 2;
    }
    
    // Return table with LiDAR data
    lua_newtable(L);
    
    char buf[32];
    snprintf(buf, sizeof(buf), "%u", lidar_data.distance_mm);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "distance_mm");
    
    snprintf(buf, sizeof(buf), "%u", lidar_data.timestamp);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "timestamp");
    
    snprintf(buf, sizeof(buf), "%u", lidar_data.status);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "status");
    
    lua_pushboolean(L, lidar_data.valid);
    lua_setfield(L, -2, "valid");
    
    uint32_t age_ms = peer_data_store_get_lidar_age_ms();
    snprintf(buf, sizeof(buf), "%u", age_ms);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "age_ms");
    
    uint8_t buffer_count = peer_data_store_get_lidar_count();
    snprintf(buf, sizeof(buf), "%u", buffer_count);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "buffer_count");
    
    return 1;
}

/* Get peer IMU data (for LiDAR device receiving IMU data from peer) */
static int lua_get_peer_imu(lua_State *L)
{
    imu_sensor_data_entry_t imu_data;
    
    LOG_DBG("lua_get_peer_imu() called");
    
    if (!peer_data_store_get_latest_imu(&imu_data)) {
        LOG_DBG("No peer IMU data available, returning nil");
        lua_pushnil(L);
        lua_pushstring(L, "No peer IMU data available");
        return 2;
    }
    
    LOG_DBG("Creating table for IMU data");
    // Return table with IMU data
    lua_newtable(L);
    
    // FIXED: Use correct field names matching sensor_types.h (quat_r not quaternion_r)
    lua_pushnumber(L, imu_data.quaternion_r);
    lua_setfield(L, -2, "quat_r");
    
    lua_pushnumber(L, imu_data.quaternion_i);
    lua_setfield(L, -2, "quat_i");
    
    lua_pushnumber(L, imu_data.quaternion_j);
    lua_setfield(L, -2, "quat_j");
    
    lua_pushnumber(L, imu_data.quaternion_k);
    lua_setfield(L, -2, "quat_k");
    
    lua_pushnumber(L, imu_data.euler_yaw);
    lua_setfield(L, -2, "euler_yaw");  // FIXED: Changed from "yaw" to "euler_yaw"
    
    lua_pushnumber(L, imu_data.euler_pitch);
    lua_setfield(L, -2, "euler_pitch");  // FIXED: Changed from "pitch" to "euler_pitch"
    
    lua_pushnumber(L, imu_data.euler_roll);
    lua_setfield(L, -2, "euler_roll");  // FIXED: Changed from "roll" to "euler_roll"
    
    char buf[32];
    snprintf(buf, sizeof(buf), "%u", imu_data.timestamp);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "timestamp");
    
    snprintf(buf, sizeof(buf), "%u", imu_data.status);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "status");
    
    lua_pushboolean(L, imu_data.valid);
    lua_setfield(L, -2, "valid");
    
    uint32_t age_ms = peer_data_store_get_imu_age_ms();
    snprintf(buf, sizeof(buf), "%u", age_ms);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "age_ms");
    
    uint8_t buffer_count = peer_data_store_get_imu_count();
    snprintf(buf, sizeof(buf), "%u", buffer_count);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "buffer_count");
    
    return 1;
}

/* Check if peer data is available and get buffer counts */
static int lua_has_peer_data(lua_State *L)
{
    lua_newtable(L);
    
    lua_pushboolean(L, peer_data_store_has_lidar_data());
    lua_setfield(L, -2, "has_lidar");
    
    lua_pushboolean(L, peer_data_store_has_imu_data());
    lua_setfield(L, -2, "has_imu");
    
    lua_pushinteger(L, peer_data_store_get_lidar_count());
    lua_setfield(L, -2, "lidar_buffer_count");
    
    lua_pushinteger(L, peer_data_store_get_imu_count());
    lua_setfield(L, -2, "imu_buffer_count");
    
    return 1;
}

/* Server address control functions */
extern void openthread_register_with_server(void);

static int lua_set_server(lua_State *L)
{
    const char *address = luaL_checkstring(L, 1);
    
    if (!address || strlen(address) == 0) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Address cannot be empty");
        return 2;
    }
    
    if (strlen(address) >= OT_IP6_ADDRESS_STRING_SIZE) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Address too long");
        return 2;
    }
    
    // Copy address to global variable
    strncpy(g_sensor_server_addr, address, OT_IP6_ADDRESS_STRING_SIZE - 1);
    g_sensor_server_addr[OT_IP6_ADDRESS_STRING_SIZE - 1] = '\0';
    
    // Reset registration flag to trigger new registration
    g_registered_with_server = false;
    
    // FIXED: Set flag instead of calling directly (thread-safe deferred registration)
    extern bool g_registration_pending;
    g_registration_pending = true;
    
    LOG_INF("Server address set to: %s (registration will occur in work queue)", address);
    
    lua_pushboolean(L, 1);
    lua_pushstring(L, "Server address updated");
    return 2;
}

static int lua_get_server(lua_State *L)
{
    if (strlen(g_sensor_server_addr) > 0) {
        lua_pushstring(L, g_sensor_server_addr);
    } else {
        lua_pushstring(L, "");
    }
    return 1;
}

/* Motor threshold control functions */
static int lua_set_motor_threshold(lua_State *L)
{
    int threshold_mm = luaL_checkinteger(L, 1);
    
    if (threshold_mm < 0) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Threshold must be non-negative");
        return 2;
    }
    
    g_lidar_threshold_mm = (uint32_t)threshold_mm;
    lua_pushboolean(L, 1);
    return 1;
}

static int lua_get_motor_threshold(lua_State *L)
{
    lua_pushinteger(L, g_lidar_threshold_mm);
    return 1;
}

static int lua_set_motor_auto_control(lua_State *L)
{
    // Simplified - auto-control is always disabled in simple mode
    lua_pushboolean(L, 0);  // Return false - not supported  
    return 1;
}

static int lua_get_motor_auto_control(lua_State *L)
{
    lua_pushboolean(L, 0);  // Auto-control always disabled
    return 1;
}

static int lua_get_motor_config(lua_State *L)
{
    lua_createtable(L, 0, 3);
    
    lua_pushinteger(L, g_lidar_threshold_mm);
    lua_setfield(L, -2, "threshold_mm");
    
    lua_pushboolean(L, 0);  // Auto-control always disabled
    lua_setfield(L, -2, "auto_control");
    
    lua_pushstring(L, "SIMPLE");  // Simple motor control mode
    lua_setfield(L, -2, "mode");
    
    return 1;
}

void lua_register_functions(lua_State *L)
{
    lua_pushcfunction(L, lua_motor_enable);
    lua_setglobal(L, "motor_enable");
    lua_pushcfunction(L, lua_motor_disable);
    lua_setglobal(L, "motor_disable");
    lua_pushcfunction(L, lua_motor_on);
    lua_setglobal(L, "motor_on");
    lua_pushcfunction(L, lua_motor_off);
    lua_setglobal(L, "motor_off");
    lua_pushcfunction(L, lua_led_on);
    lua_setglobal(L, "led_on");
    lua_pushcfunction(L, lua_led_off);
    lua_setglobal(L, "led_off");
    lua_pushcfunction(L, lua_get_imu);
    lua_setglobal(L, "get_imu");
    lua_pushcfunction(L, lua_get_imu_latest);
    lua_setglobal(L, "get_imu_latest");
    lua_pushcfunction(L, lua_get_status);
    lua_setglobal(L, "get_status");
    lua_pushcfunction(L, lua_log);
    lua_setglobal(L, "log");
    lua_pushcfunction(L, lua_write_file);
    lua_setglobal(L, "write_file");
    lua_pushcfunction(L, lua_read_file);
    lua_setglobal(L, "read_file");
    
    // New peer data access functions
    lua_pushcfunction(L, lua_get_peer_lidar);
    lua_setglobal(L, "get_peer_lidar");
    lua_pushcfunction(L, lua_get_peer_imu);
    lua_setglobal(L, "get_peer_imu");
    lua_pushcfunction(L, lua_has_peer_data);
    lua_setglobal(L, "has_peer_data");
    
    // Motor threshold control functions
    lua_pushcfunction(L, lua_set_motor_threshold);
    lua_setglobal(L, "set_motor_threshold");
    lua_pushcfunction(L, lua_get_motor_threshold);
    lua_setglobal(L, "get_motor_threshold");
    lua_pushcfunction(L, lua_set_motor_auto_control);
    lua_setglobal(L, "set_motor_auto_control");
    lua_pushcfunction(L, lua_get_motor_auto_control);
    lua_setglobal(L, "get_motor_auto_control");
    lua_pushcfunction(L, lua_get_motor_config);
    lua_setglobal(L, "get_motor_config");
    
    // Server address control functions
    lua_pushcfunction(L, lua_set_server);
    lua_setglobal(L, "set_server");
    lua_pushcfunction(L, lua_get_server);
    lua_setglobal(L, "get_server");
}

int lua_init(void)
{
    extern lua_State *lua_state;
    lua_state = luaL_newstate();
    if (!lua_state) {
        LOG_ERR("Failed to create Lua state");
        return -12; // -ENOMEM
    }
    luaL_requiref(lua_state, "_G", luaopen_base, 1);
    lua_pop(lua_state, 1);
    
    // CRITICAL: Override print() and tostring() to prevent crash with LittleFS
    // Lua's default print() uses stdout which conflicts with filesystem I/O
    // String concatenation (..) uses tostring() internally, must override both
    lua_pushcfunction(lua_state, lua_print);
    lua_setglobal(lua_state, "print");
    lua_pushcfunction(lua_state, lua_tostring_safe);
    lua_setglobal(lua_state, "tostring");
    
    luaL_requiref(lua_state, "table", luaopen_table, 1);
    lua_pop(lua_state, 1);
    luaL_requiref(lua_state, "string", luaopen_string, 1);
    lua_pop(lua_state, 1);
    luaL_requiref(lua_state, "math", luaopen_math, 1);
    lua_pop(lua_state, 1);
    luaL_requiref(lua_state, "utf8", luaopen_utf8, 1);
    lua_pop(lua_state, 1);
    
    lua_register_functions(lua_state);
    LOG_INF("Lua initialized with IMU and motor bindings");
    return 0;
}
