/* Shell Commands Implementation for Merged IMU Device
 * Contains all user-facing shell commands for device control and monitoring
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/shell/shell.h>
#include <zephyr/fs/fs.h>
#include <string.h>
#include <stdlib.h>

#include "shell_commands.h"
#include "sensor_data.h"
#include "openthread_handler.h"
#include "filesystem_handler.h"
#include "peer_data_store.h"
#include "lua_bindings.h"
#include "udp_test.h"

#include <zephyr/drivers/gpio.h>
#include <openthread/thread.h>
#include <zephyr/net/openthread.h>

LOG_MODULE_REGISTER(shell_commands, LOG_LEVEL_INF);

/* Configuration constants from main.c */
#define SENSOR_BUFFER_SIZE 32
#define MAX_CLIENTS 4
#define PEER_LIDAR_BUFFER_SIZE 16
#define PEER_IMU_BUFFER_SIZE 16
#define MAX_PATH_LEN 255

/* External variables from main.c */
extern char g_sensor_server_addr[OT_IP6_ADDRESS_STRING_SIZE];
extern bool g_registered_with_server;
extern imu_sensor_data_entry_t g_local_sensor_data;
extern char g_client_addresses[MAX_CLIENTS][OT_IP6_ADDRESS_STRING_SIZE];
extern int g_client_count;
extern bool s_light_on;
extern uint32_t g_lidar_threshold_mm;
extern uint32_t g_imu_read_attempts;
extern uint32_t g_imu_read_successes;
extern lua_State *lua_state;
extern const struct gpio_dt_spec motor_dir1;

/* External functions from main.c */
extern uint8_t sensor_buffer_get_count(void);
extern void motor_turn_on(void);
extern void motor_turn_off(void);

#if IS_ENABLED(CONFIG_SHELL)

int sh_set_server(const struct shell *sh, size_t argc, char **argv)
{
    if (argc < 2) {
        shell_print(sh, "Usage: setserver <ipv6_address>");
        shell_print(sh, "Current: %s", 
                   strlen(g_sensor_server_addr) > 0 ? g_sensor_server_addr : "Not set");
        return -EINVAL;
    }

    strncpy(g_sensor_server_addr, argv[1], sizeof(g_sensor_server_addr) - 1);
    g_sensor_server_addr[sizeof(g_sensor_server_addr) - 1] = '\0';
    g_registered_with_server = false;
    
    shell_print(sh, "Server set to: %s", g_sensor_server_addr);
    
    otInstance *inst = openthread_get_default_instance();
    otDeviceRole role = otThreadGetDeviceRole(inst);
    if (role != OT_DEVICE_ROLE_DETACHED && role != OT_DEVICE_ROLE_DISABLED) {
        openthread_register_with_server();
    }
    
    return 0;
}

int sh_status(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "=== Merged IMU Device Status ===");
    shell_print(sh, "\n--- CLIENT MODE ---");
    shell_print(sh, "Peer Server: %s", 
               strlen(g_sensor_server_addr) > 0 ? g_sensor_server_addr : "Not set");
    shell_print(sh, "Registered: %s", g_registered_with_server ? "Yes" : "No");
    shell_print(sh, "RX Buffer: %u/%d", sensor_buffer_get_count(), SENSOR_BUFFER_SIZE);
    shell_print(sh, "LED: %s", s_light_on ? "ON" : "OFF");
    // FIXED: Motor is active-low: pin=0 means ON, pin=1 means OFF
    shell_print(sh, "Motor: %s (active-low hardware)", gpio_pin_get_dt(&motor_dir1) ? "OFF" : "ON");
    
    shell_print(sh, "\n--- SERVER MODE ---");
    shell_print(sh, "Local IMU: Ready");
    shell_print(sh, "Local Orientation: yaw=%.2f°, pitch=%.2f°, roll=%.2f°", 
               g_local_sensor_data.euler_yaw, 
               g_local_sensor_data.euler_pitch, 
               g_local_sensor_data.euler_roll);
    shell_print(sh, "IMU Valid: %s", g_local_sensor_data.valid ? "Yes" : "No");
    shell_print(sh, "Registered Clients: %d", g_client_count);
    for (int i = 0; i < g_client_count; i++) {
        shell_print(sh, "  Client %d: %s", i + 1, g_client_addresses[i]);
    }
    
    shell_print(sh, "\n--- SYSTEM ---");
    shell_print(sh, "Filesystem: %s", s_filesystem_mounted ? "Mounted" : "Not mounted");
    shell_print(sh, "Lua State: %s", lua_state ? "Initialized" : "Not initialized");
    
    return 0;
}

int sh_list_clients(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "Registered Clients (%d):", g_client_count);
    for (int i = 0; i < g_client_count; i++) {
        shell_print(sh, "  %d: %s", i + 1, g_client_addresses[i]);
    }
    
    return 0;
}

int sh_clear_clients(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    g_client_count = 0;
    shell_print(sh, "All clients cleared");
    return 0;
}

int sh_imu_status(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "Local IMU Status:");
    shell_print(sh, "  Quaternion: r=%.6f, i=%.6f, j=%.6f, k=%.6f", 
               (double)g_local_sensor_data.quaternion_r, (double)g_local_sensor_data.quaternion_i,
               (double)g_local_sensor_data.quaternion_j, (double)g_local_sensor_data.quaternion_k);
    shell_print(sh, "  Euler: yaw=%.2f°, pitch=%.2f°, roll=%.2f°", 
               (double)g_local_sensor_data.euler_yaw, (double)g_local_sensor_data.euler_pitch, 
               (double)g_local_sensor_data.euler_roll);
    shell_print(sh, "  Timestamp: %u ms", g_local_sensor_data.timestamp);
    shell_print(sh, "  Status Code: %u", g_local_sensor_data.status);
    shell_print(sh, "  Valid: %s", g_local_sensor_data.valid ? "Yes" : "No");
    
    // Show read statistics
    if (g_imu_read_attempts > 0) {
        float success_rate = (100.0f * g_imu_read_successes) / g_imu_read_attempts;
        shell_print(sh, "  Read Stats: %u/%u successful (%.1f%%)", 
                   g_imu_read_successes, g_imu_read_attempts, (double)success_rate);
    } else {
        shell_print(sh, "  Read Stats: No attempts yet");
    }
    
    return 0;
}

int sh_motor_control(const struct shell *sh, size_t argc, char **argv)
{
    if (argc < 2) {
        shell_print(sh, "Usage: motor <on|off|threshold>");
        shell_print(sh, "Current:");
        // FIXED: Motor is active-low: pin=0 means ON, pin=1 means OFF
        shell_print(sh, "  Motor: %s", gpio_pin_get_dt(&motor_dir1) ? "OFF" : "ON");
        shell_print(sh, "  Threshold: %u mm", g_lidar_threshold_mm);
        return -EINVAL;
    }

    if (strcmp(argv[1], "on") == 0) {
        motor_turn_on();
        shell_print(sh, "Motor turned ON");
    } else if (strcmp(argv[1], "off") == 0) {
        motor_turn_off();
        shell_print(sh, "Motor turned OFF");
    } else if (strcmp(argv[1], "threshold") == 0 && argc >= 3) {
        int threshold = atoi(argv[2]);
        if (threshold < 0) {
            shell_error(sh, "Threshold must be non-negative");
            return -EINVAL;
        }
        g_lidar_threshold_mm = (uint32_t)threshold;
        shell_print(sh, "Motor threshold set to %u mm", g_lidar_threshold_mm);
    } else {
        shell_print(sh, "Usage: motor <on|off|threshold>");
        shell_print(sh, "  on           - Turn motor ON");
        shell_print(sh, "  off          - Turn motor OFF");  
        shell_print(sh, "  threshold <mm> - Set LiDAR distance threshold");
        return -EINVAL;
    }
    
    return 0;
}

int sh_lua_exec(const struct shell *shell, size_t argc, char *argv[])
{
    if (!lua_state) {
        shell_error(shell, "Lua not initialized");
        return -ENODEV;
    }

    if (argc < 2) {
        shell_print(shell, "Usage: lua_exec <lua_code>");
        return -EINVAL;
    }

    char lua_cmd[256] = {0};
    size_t offset = 0;
    for (size_t i = 1; i < argc && offset < sizeof(lua_cmd) - 1; i++) {
        if (i > 1) {
            lua_cmd[offset++] = ' ';
        }
        size_t len = strlen(argv[i]);
        if (offset + len < sizeof(lua_cmd)) {
            strcpy(lua_cmd + offset, argv[i]);
            offset += len;
        }
    }

    int result = luaL_dostring(lua_state, lua_cmd);
    if (result != LUA_OK) {
        const char *error = lua_tostring(lua_state, -1);
        shell_error(shell, "Lua error: %s", error);
        lua_pop(lua_state, 1);
        return -1;
    }

    shell_print(shell, "Lua command executed successfully");
    return 0;
}

int sh_lua_file(const struct shell *shell, size_t argc, char *argv[])
{
    if (!lua_state) {
        shell_error(shell, "Lua not initialized");
        return -ENODEV;
    }

    if (argc < 2) {
        shell_print(shell, "Usage: lua_file <filename>");
        return -EINVAL;
    }

    if (!s_filesystem_mounted) {
        shell_error(shell, "Filesystem not mounted");
        return -ENODEV;
    }

    struct fs_file_t file;
    char full_path[MAX_PATH_LEN];
    char buffer[512];
    int rc;

    fs_file_t_init(&file);
    snprintf(full_path, sizeof(full_path), "%s/%s", mountpoint->mnt_point, argv[1]);
    
    rc = fs_open(&file, full_path, FS_O_READ);
    if (rc < 0) {
        shell_error(shell, "Failed to open file: %d", rc);
        return rc;
    }

    rc = fs_read(&file, buffer, sizeof(buffer) - 1);
    fs_close(&file);
    
    if (rc < 0) {
        shell_error(shell, "Failed to read file: %d", rc);
        return rc;
    }

    buffer[rc] = '\0';
    
    int result = luaL_dostring(lua_state, buffer);
    if (result != LUA_OK) {
        const char *error = lua_tostring(lua_state, -1);
        shell_error(shell, "Lua error: %s", error);
        lua_pop(lua_state, 1);
        return -1;
    }

    shell_print(shell, "Lua script executed successfully");
    return 0;
}

int sh_filesystem_control(const struct shell *sh, size_t argc, char **argv)
{
    if (argc < 2) {
        shell_print(sh, "Usage: fslog <on|off>");
        shell_print(sh, "Controls filesystem logging (currently disabled to prevent storage overflow)");
        return -EINVAL;
    }

    if (strcmp(argv[1], "on") == 0) {
        filesystem_set_logging_enabled(true);
        shell_print(sh, "Filesystem logging ENABLED");
        shell_print(sh, "WARNING: This may fill up storage quickly!");
    } else if (strcmp(argv[1], "off") == 0) {
        filesystem_set_logging_enabled(false);
        shell_print(sh, "Filesystem logging DISABLED");
    } else {
        shell_print(sh, "Invalid argument. Use 'on' or 'off'");
        return -EINVAL;
    }
    
    return 0;
}

int sh_peer_status(const struct shell *sh, size_t argc, char **argv)
{
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    
    shell_print(sh, "=== Peer Sensor Data Status ===");
    
    // Show peer LiDAR data (controls our motor)
    shell_print(sh, "\n--- Peer LiDAR Data (Controls Motor) ---");
    shell_print(sh, "Buffer Count: %u/%d", peer_data_store_get_lidar_count(), PEER_LIDAR_BUFFER_SIZE);
    shell_print(sh, "Threshold: %u mm (motor triggers if distance < threshold)", g_lidar_threshold_mm);
    shell_print(sh, "Control: Simple (always active)");
    
    lidar_sensor_data_entry_t latest_lidar;
    if (peer_data_store_get_latest_lidar(&latest_lidar)) {
        shell_print(sh, "Latest: %u mm, age: %u ms, valid: %s", 
                   latest_lidar.distance_mm, 
                   peer_data_store_get_lidar_age_ms(),
                   latest_lidar.valid ? "Yes" : "No");
        shell_print(sh, "Motor Control: ON (would trigger: %s)", 
                   (latest_lidar.distance_mm < g_lidar_threshold_mm) ? "Yes" : "No");
    } else {
        shell_print(sh, "No LiDAR data received from peers");
    }
    
    // Show peer IMU data (for coordination)
    shell_print(sh, "\n--- Peer IMU Data (Coordination) ---");
    shell_print(sh, "Buffer Count: %u/%d", peer_data_store_get_imu_count(), PEER_IMU_BUFFER_SIZE);
    
    imu_sensor_data_entry_t latest_imu;
    if (peer_data_store_get_latest_imu(&latest_imu)) {
        shell_print(sh, "Latest: yaw=%.2f°, pitch=%.2f°, roll=%.2f°", 
                   latest_imu.euler_yaw, latest_imu.euler_pitch, latest_imu.euler_roll);
        shell_print(sh, "Age: %u ms, valid: %s", 
                   peer_data_store_get_imu_age_ms(),
                   latest_imu.valid ? "Yes" : "No");
    } else {
        shell_print(sh, "No IMU data received from peers");
    }
    
    return 0;
}

int sh_udp_test(const struct shell *shell, size_t argc, char *argv[])
{
    if (argc < 2) {
        shell_print(shell, "Usage: udptest <stats|send <addr> <port> <message>>");
        shell_print(shell, "  stats              - Show UDP test statistics");
        shell_print(shell, "  send <addr> <port> <msg> - Send test message");
        shell_print(shell, "Examples:");
        shell_print(shell, "  udptest stats");
        shell_print(shell, "  udptest send fd58::1 12345 'Hello World'");
        return -EINVAL;
    }
    
    if (strcmp(argv[1], "stats") == 0) {
        uint32_t received, sent;
        udp_test_get_stats(&received, &sent);
        shell_print(shell, "UDP Test Statistics:");
        shell_print(shell, "  Packets received: %u", received);
        shell_print(shell, "  Packets sent:     %u", sent);
        return 0;
    }
    
    if (strcmp(argv[1], "send") == 0) {
        if (argc < 5) {
            shell_error(shell, "Usage: udptest send <addr> <port> <message>");
            return -EINVAL;
        }
        
        const char *addr = argv[2];
        uint16_t port = (uint16_t)strtoul(argv[3], NULL, 10);
        const char *message = argv[4];
        
        int rc = udp_test_send(addr, port, message);
        if (rc == 0) {
            shell_print(shell, "UDP test message sent successfully");
        } else {
            shell_error(shell, "Failed to send UDP test message: %d", rc);
        }
        return rc;
    }
    
    shell_error(shell, "Unknown command: %s", argv[1]);
    return -EINVAL;
}

/* Shell command registration - Keep in main.c since it uses SHELL_CMD_REGISTER macro */

#endif /* CONFIG_SHELL */
