/* Shell Commands for CoAP Client-Server
 *
 * Provides interactive shell commands for testing and debugging
 */

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/logging/log.h>
#include <stdlib.h>
#include <string.h>
#include "coap_client_logic.h"
#include "coap_server_logic.h"
#include "sensor_common.h"
#include "lua_bindings.h"
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>

LOG_MODULE_REGISTER(shell_commands, LOG_LEVEL_INF);

/* Print a single sensor packet's decoded fields (distance sensors only). */
static void print_sensor_packet(const struct shell *sh, const sensor_packet *packet)
{
    if (packet->sensor_id == SENSOR_TYPE_DISTANCE && packet->data_len >= 2) {
        uint16_t distance_mm;
        memcpy(&distance_mm, packet->data, sizeof(uint16_t));
        uint8_t confidence = (packet->data_len >= 3) ? packet->data[2] : 0;
        shell_print(sh, "  %s: %u mm, confidence %u%%, ts %u ms",
                    sensor_type_to_string(packet->sensor_id),
                    distance_mm, confidence, packet->timestamp);
    } else {
        shell_print(sh, "  %s (ID %d), %u bytes, ts %u ms",
                    sensor_type_to_string(packet->sensor_id),
                    packet->sensor_id, packet->data_len, packet->timestamp);
    }
}

/* Command: sensor
 * Usage: sensor
 * Description: Reads and displays current sensor data from the client buffer
 */
static int cmd_sensor(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    sensor_packet packet;
    
    if (coap_get_sensor_data(&packet) != 0) {
        shell_error(sh, "Failed to read sensor data");
        return -1;
    }
    
    /* Check if we have valid data */
    if (!sensor_packet_is_valid(&packet)) {
        shell_warn(sh, "No valid sensor data received yet");
        shell_print(sh, "Notifications received: %u", coap_get_notification_count());
        return 0;
    }
    
    shell_print(sh, "=== Client Received Sensor Data ===");
    shell_print(sh, "Sensor Type:  %s (ID: %d)", 
                sensor_type_to_string(packet.sensor_id), packet.sensor_id);
    shell_print(sh, "Timestamp:    %u ms", packet.timestamp);
    shell_print(sh, "Data Length:  %u bytes", packet.data_len);
    shell_print(sh, "Notifications: %u", coap_get_notification_count());
    
    /* Display sensor-specific data */
    switch (packet.sensor_id) {
        case SENSOR_TYPE_DISTANCE:
            if (packet.data_len >= 2) {
                uint16_t distance_mm;
                memcpy(&distance_mm, packet.data, sizeof(uint16_t));
                shell_print(sh, "Distance:     %u mm", distance_mm);
                
                if (packet.data_len >= 3) {
                    uint8_t confidence;
                    memcpy(&confidence, &packet.data[2], sizeof(uint8_t));
                    shell_print(sh, "Confidence:   %u%%", confidence);
                }
            }
            break;
            
        case SENSOR_TYPE_IMU:
            shell_print(sh, "IMU data (not yet implemented)");
            break;
            
        case SENSOR_TYPE_TEMPERATURE:
            shell_print(sh, "Temperature data (not yet implemented)");
            break;
            
        default:
            shell_print(sh, "Unknown sensor type");
            break;
    }
    
    /* Display raw data in hex */
    shell_print(sh, "Raw Data:     ");
    for (int i = 0; i < packet.data_len && i < 16; i++) {
        shell_fprintf(sh, SHELL_NORMAL, "%02X ", packet.data[i]);
    }
    if (packet.data_len > 16) {
        shell_fprintf(sh, SHELL_NORMAL, "...");
    }
    shell_fprintf(sh, SHELL_NORMAL, "\n");
    
    return 0;
}

/* Command: observers
 * Usage: observers
 * Description: Shows the number of active observers for this device's server
 */
static int cmd_observers(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    int count = coap_server_get_observer_count();
    
    shell_print(sh, "=== Server Status ===");
    shell_print(sh, "Active observers: %d", count);
    
    return 0;
}

/* Command: observe
 * Usage: observe <ipv6_address> [resource]
 * Description: Start observing a server
 *   - observe fd46:...           : Observe "distance" on specific server
 *   - observe fd46:... temp      : Observe "temp" on specific server
 */
static int cmd_observe(const struct shell *sh, size_t argc, char **argv)
{
    const char *resource = "distance";  /* Default resource */
    const char *server_addr = NULL;
    
    /* Parse arguments */
    if (argc < 2) {
        shell_error(sh, "Usage: coap observe <ipv6_address> [resource]");
        shell_print(sh, "Example: coap observe fd46:85df:88c3:2f3a::1 distance");
        return -1;
    }
    
    server_addr = argv[1];
    
    if (argc >= 3) {
        resource = argv[2];
    }
    
    shell_print(sh, "Starting observation of %s on %s...", resource, server_addr);
    int ret = coap_observe_server_by_address(server_addr, resource);
    
    if (ret == 0) {
        shell_print(sh, "OBSERVE request sent successfully");
    } else {
        shell_error(sh, "Failed to send OBSERVE request (error %d)", ret);
    }
    
    return ret;
}

/* Command: reset
 * Usage: reset
 * Description: Reset observer state and deregister from server
 */
static int cmd_reset(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "Resetting observer state...");
    coap_reset_observer();
    shell_print(sh, "Observer state reset complete.");
    
    return 0;
}

/* Command: list
 * Usage: list
 * Description: List all active observations
 */
static int cmd_list(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    server_observation_info servers[4];
    int count = coap_get_active_observations(servers, 4);
    
    if (count == 0) {
        shell_print(sh, "No active observations");
        return 0;
    }
    
    shell_print(sh, "=== Active Observations (%d/4) ===", count);
    for (int i = 0; i < count; i++) {
        shell_print(sh, "[%d] Server: %s", i + 1, servers[i].address);
        shell_print(sh, "    Resource: /%s", servers[i].resource);
        shell_print(sh, "    Token: 0x%02X", servers[i].token);
        shell_print(sh, "    Packets received: %u", servers[i].packet_count);
        shell_print(sh, "");
    }
    
    return 0;
}

/* Command: local
 * Usage: local
 * Description: Reads and displays this device's own (on-board) sensor reading
 */
static int cmd_local(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    sensor_packet packet;
    if (coap_server_get_local_sensor(&packet) != 0) {
        shell_warn(sh, "No valid local sensor reading yet");
        return 0;
    }

    shell_print(sh, "=== Local (on-board) Sensor ===");
    print_sensor_packet(sh, &packet);
    return 0;
}

/* Command: history
 * Usage: history [count]
 * Description: Show stored sensor history (newest first). Optional count limits
 *              how many entries are printed (default: all).
 */
static int cmd_history(const struct shell *sh, size_t argc, char **argv)
{
    int total = sensor_history_count();
    if (total == 0) {
        shell_print(sh, "No sensor history yet");
        return 0;
    }

    int limit = total;
    if (argc >= 2) {
        limit = atoi(argv[1]);
        if (limit <= 0 || limit > total) {
            limit = total;
        }
    }

    shell_print(sh, "=== Sensor History (showing %d/%d, newest first) ===",
                limit, total);
    for (int i = 0; i < limit; i++) {
        sensor_packet packet;
        if (sensor_history_get(i, &packet) != 0) {
            break;
        }
        shell_print(sh, "[%d]", i);
        print_sensor_packet(sh, &packet);
    }
    return 0;
}

/* ========== LUA SENSOR TESTING COMMANDS ========== */

/* Command: luaget
 * Usage: luaget
 * Description: Test Lua get_sensor_data() function
 */
static int cmd_luaget(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    lua_State *L = lua_get_state();
    if (!L) {
        shell_error(sh, "Lua not initialized");
        return -1;
    }
    
    shell_print(sh, "Testing Lua: get_sensor_data()");
    
    /* Call the Lua function */
    lua_getglobal(L, "get_sensor_data");
    int ret = lua_pcall(L, 0, 1, 0);
    if (ret != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        shell_error(sh, "Lua error: %s", err);
        lua_pop(L, 1);
        return -1;
    }
    
    /* Check if we got data back */
    if (lua_istable(L, -1)) {
        shell_print(sh, "Received sensor data:");
        
        /* Array format: {distance_mm, sensor_id, data_len, valid, confidence} */
        /* table[1] = distance_mm */
        lua_geti(L, -1, 1);
        if (lua_isstring(L, -1)) {
            const char *str_val = lua_tostring(L, -1);
            shell_print(sh, "  distance_mm: %s", str_val);
        }
        lua_pop(L, 1);
        
        /* table[4] = valid */
        lua_geti(L, -1, 4);
        if (lua_isboolean(L, -1)) {
            shell_print(sh, "  valid: %s", lua_toboolean(L, -1) ? "true" : "false");
        }
        lua_pop(L, 1);
        
        /* table[5] = confidence */
        lua_geti(L, -1, 5);
        if (lua_isstring(L, -1)) {
            const char *str_val = lua_tostring(L, -1);
            shell_print(sh, "  confidence: %s%%", str_val);
        }
        lua_pop(L, 1);
    } else if (lua_isnil(L, -1)) {
        shell_error(sh, "No sensor data available yet!");
        shell_print(sh, "Start observing first: coap luaobserve");
    }
    
    lua_pop(L, 1);
    return 0;
}

/* Command: lualed
 * Usage: lualed <led_num> <state>
 * Description: Test Lua set_led() function
 */
static int cmd_lualed(const struct shell *sh, size_t argc, char **argv)
{
    if (argc != 3) {
        shell_error(sh, "Usage: lualed <led_num> <state>");
        shell_print(sh, "  led_num: 1-4");
        shell_print(sh, "  state: 0 (off) or 1 (on)");
        return -1;
    }
    
    lua_State *L = lua_get_state();
    if (!L) {
        shell_error(sh, "Lua not initialized");
        return -1;
    }
    
    int led = atoi(argv[1]);
    int state = atoi(argv[2]);
    
    shell_print(sh, "Testing Lua: set_led(%d, %d)", led, state);
    
    /* Call the Lua function */
    lua_getglobal(L, "set_led");
    lua_pushinteger(L, led);
    lua_pushinteger(L, state);
    int ret = lua_pcall(L, 2, 1, 0);
    if (ret != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        shell_error(sh, "Lua error: %s", err);
        lua_pop(L, 1);
        return -1;
    }
    
    
    lua_pop(L, 1);
    return 0;
}

/* Command: luaobserve
 * Usage: luaobserve <ipv6_address> [resource]
 * Description: Test Lua observe_server() function
 */
static int cmd_luaobserve(const struct shell *sh, size_t argc, char **argv)
{
    if (argc < 2) {
        shell_error(sh, "Usage: luaobserve <ipv6_address> [resource]");
        shell_print(sh, "Example: luaobserve fd46:85df:88c3:2f3a::1 distance");
        return -1;
    }
    
    lua_State *L = lua_get_state();
    if (!L) {
        shell_error(sh, "Lua not initialized");
        return -1;
    }
    
    const char *addr = argv[1];
    const char *resource = (argc >= 3) ? argv[2] : "distance";
    
    shell_print(sh, "Testing Lua: observe_server('%s', '%s')", addr, resource);
    
    lua_getglobal(L, "observe_server");
    lua_pushstring(L, addr);
    lua_pushstring(L, resource);
    int ret = lua_pcall(L, 2, 1, 0);
    if (ret != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        shell_error(sh, "Lua error: %s", err);
        lua_pop(L, 1);
        return -1;
    }
    
    lua_pop(L, 1);
    return 0;
}

/* Command: luareset
 * Usage: luareset
 * Description: Test Lua reset_observer() function
 */
static int cmd_luareset(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    lua_State *L = lua_get_state();
    if (!L) {
        shell_error(sh, "Lua not initialized");
        return -1;
    }
    
    shell_print(sh, "Testing Lua: reset_observer()");
    
    lua_getglobal(L, "reset_observer");
    int ret = lua_pcall(L, 0, 1, 0);
    if (ret != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        shell_error(sh, "Lua error: %s", err);
        lua_pop(L, 1);
        return -1;
    }

    
    lua_pop(L, 1);
    return 0;
}

/* Register shell commands */
SHELL_STATIC_SUBCMD_SET_CREATE(coap_cmds,
    SHELL_CMD(sensor, NULL, "Read client sensor data", cmd_sensor),
    SHELL_CMD(local, NULL, "Read this device's on-board sensor", cmd_local),
    SHELL_CMD(history, NULL, "Show sensor history: history [count]", cmd_history),
    SHELL_CMD(observers, NULL, "Show server observer count", cmd_observers),
    SHELL_CMD(observe, NULL, "Observe server: observe <ipv6> [resource]", cmd_observe),
    SHELL_CMD(list, NULL, "List all active observations", cmd_list),
    SHELL_CMD(reset, NULL, "Reset observer state and deregister", cmd_reset),
    SHELL_CMD(luaget, NULL, "Test Lua get_sensor_data()", cmd_luaget),
    SHELL_CMD(lualed, NULL, "Test Lua set_led()", cmd_lualed),
    SHELL_CMD(luaobserve, NULL, "Test Lua observe_server()", cmd_luaobserve),
    SHELL_CMD(luareset, NULL, "Test Lua reset_observer()", cmd_luareset),
    SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(coap, &coap_cmds, "CoAP client-server commands", NULL);
