/* Merged CoAP Client+Server for nRF5340 with OpenThread - IMU Version
 * Combines functionality from:
 *   - coap_client: Lua integration, filesystem, sensor data reception, LED control
 *   - coap_server: IMU sensor reading, CoAP server, client management
 * 
 * This device can:
 *   - Read its own BNO08x IMU sensor and push data to clients (SERVER role)
 *   - Register with another device and receive its sensor data (CLIENT role)
 *   - Control motor based on received sensor data or IMU thresholds
 *   - Use Lua scripting for custom logic
 *   - Store data to filesystem
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/shell/shell.h>
#include <zephyr/device.h>
/* REMOVED: #include <dk_buttons_and_leds.h> - conflicts with motor GPIO control */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <zephyr/net/openthread.h>

/* Define M_PI if not already defined */
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <openthread/instance.h>
#include <openthread/thread.h>
#include <openthread/thread_ftd.h>
#include <openthread/tasklet.h>
#include <openthread/ip6.h>
#include <openthread/dataset_ftd.h>
#include <openthread/coap.h>
#include <openthread/udp.h>
#include <openthread/message.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/storage/flash_map.h>

/* GPIO and I2C for IMU */
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/devicetree.h>

/* IMU sensor headers */
#include <sh2.h>
#include <sh2_err.h>
#include <sh2_hal.h>
#include <sh2_SensorValue.h>
#include <sh2_util.h>
#include <shtp.h>

/* Lua headers */
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* Interface headers */
#include "sensor_data.h"
#include "coap_endpoints.h"

/* Lua library function declarations */
extern int luaopen_base(lua_State *L);
extern int luaopen_table(lua_State *L);
extern int luaopen_string(lua_State *L);
extern int luaopen_math(lua_State *L);
extern int luaopen_utf8(lua_State *L);

LOG_MODULE_REGISTER(ot_merged_imu_device, LOG_LEVEL_INF);

/* ========== CONFIGURATION ========== */

/* LED Configuration - Using direct GPIO control (no DK library) */
/* NOTE: LED0 and LED1 are used by motor control, so we use LED2/LED3 for indicators */
// We'll define GPIO specs for LED2 and LED3 below with motor pins

/* IMU Sensor Configuration */
#define IMU_THRESHOLD_RADIANS 0.1f  // Threshold for motor activation (angular change)
#define I2C_MAX_BUFFER_SIZE 256

/* Sensor Data Buffer Configuration */
#define SENSOR_BUFFER_SIZE 32       
#define BUFFER_PROCESSING_INTERVAL_MS 1000

/* File System Configuration */
#define MAX_PATH_LEN 255

/* Server Configuration */
#define MAX_CLIENTS 4
#define SENSOR_UPDATE_INTERVAL_MS 100  // 10Hz polling, but service sensor 5x per poll

/* Static IPv6 Address Configuration */
/* Each device gets a unique, stable address: fd58:b20:91f2:d94a::DEVICE_ID
 * This address never changes, making it easy to connect to devices.
 * Device IDs:
 *   0x1000 = IMU device (this device)
 *   0x2000 = LiDAR device
 *   0x3000 = Other sensor device
 * To connect: python3 script.py fd58:b20:91f2:d94a::1000
 */
#define IMU_DEVICE_ID 0x1000

/* ========== GPIO AND I2C SETUP ========== */

/* Motor control GPIO pins */
// WARNING: Motor uses LED pins! Do NOT use these LEDs for other purposes:
// - motor_dir1 = LED1 (main motor control pin - ACTIVE LOW: 0=ON, 1=OFF)
// - motor_enable = LED0
// - motor_dir0 = LED2  
// - motor_mode = LED3
// Therefore: Use LED2 and LED3 for status/light indicators only!
#define MOTOR_ENABLE_NODE DT_NODELABEL(led0)
#define MOTOR_DIRECTION_NODE0 DT_NODELABEL(led2)
#define MOTOR_DIRECTION_NODE1 DT_NODELABEL(led1)  // MAIN MOTOR CONTROL PIN
#define MOTOR_MODE_NODE DT_NODELABEL(led3)

static const struct gpio_dt_spec motor_enable = GPIO_DT_SPEC_GET(MOTOR_ENABLE_NODE, gpios);
static const struct gpio_dt_spec motor_dir0 = GPIO_DT_SPEC_GET(MOTOR_DIRECTION_NODE0, gpios);
const struct gpio_dt_spec motor_dir1 = GPIO_DT_SPEC_GET(MOTOR_DIRECTION_NODE1, gpios);  // Non-static for shell commands
static const struct gpio_dt_spec motor_mode = GPIO_DT_SPEC_GET(MOTOR_MODE_NODE, gpios);

/* Status LED GPIO pins - using LEDs that don't conflict with motor 
 * NOTE: We CANNOT use motor pins for LEDs, so these are currently disabled
 * If you need LEDs, add separate GPIO pins in device tree */
// DISABLED: static const struct gpio_dt_spec status_led = GPIO_DT_SPEC_GET(DT_NODELABEL(led2), gpios);
// DISABLED: static const struct gpio_dt_spec light_led = GPIO_DT_SPEC_GET(DT_NODELABEL(led3), gpios);

/* IMU control GPIO pins */
#define BOOTN_NODE  DT_NODELABEL(bootn)
#define RESETN_NODE DT_NODELABEL(resetn)
#define INTN_NODE   DT_NODELABEL(intn)
#define CS_NODE   DT_NODELABEL(cs)

static const struct gpio_dt_spec bootn = GPIO_DT_SPEC_GET(BOOTN_NODE, gpios);
static const struct gpio_dt_spec resetn = GPIO_DT_SPEC_GET(RESETN_NODE, gpios);
static const struct gpio_dt_spec intn = GPIO_DT_SPEC_GET(INTN_NODE, gpios);
static const struct gpio_dt_spec cs = GPIO_DT_SPEC_GET(CS_NODE, gpios);
static const struct gpio_dt_spec clksel0 = GPIO_DT_SPEC_GET(DT_NODELABEL(clksel0), gpios);

/* I2C device for IMU */
static const struct i2c_dt_spec i2c_dev = I2C_DT_SPEC_GET(DT_NODELABEL(bno086));

/* ========== DATA STRUCTURES ========== */

/* Circular buffer for received sensor data */
typedef struct {
    imu_sensor_data_entry_t data[SENSOR_BUFFER_SIZE];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    struct k_mutex mutex;
} sensor_buffer_t;

/* ========== GLOBAL VARIABLES ========== */

/* IMU read statistics */
uint32_t g_imu_read_attempts = 0;
uint32_t g_imu_read_successes = 0;

/* Client-side variables */
static sensor_buffer_t g_sensor_buffer;
char g_sensor_server_addr[OT_IP6_ADDRESS_STRING_SIZE] = "";
bool g_registered_with_server = false;
bool g_registration_pending = false;  // Flag for thread-safe deferred registration
bool s_light_on = false;
// Motor control simplified - removed complex state tracking variables
static uint32_t s_buffer_processed_count = 0;
lua_State *lua_state = NULL;
imu_sensor_data_entry_t s_last_sensor_entry = {0};
bool s_last_sensor_entry_valid = false;

/* Motor control configuration - runtime adjustable */
uint32_t g_lidar_threshold_mm = 150;  // Motor activates if LiDAR distance < this
// Simplified motor control - removed auto-control and manual override variables

/* Server-side variables */
imu_sensor_data_entry_t g_local_sensor_data = {0};
char g_client_addresses[MAX_CLIENTS][OT_IP6_ADDRESS_STRING_SIZE];
int g_client_count = 0;

/* IMU sensor variables */
static float prev_r = 0.0f, prev_i = 0.0f, prev_j = 0.0f, prev_k = 0.0f;

/* Function prototypes */
void motor_turn_on(void);
void motor_turn_off(void);
bool get_local_sensor_data_copy(imu_sensor_data_entry_t *dest);

/* ========== IMU SENSOR FUNCTIONS ========== */

/* ========== LOCAL SENSOR DATA ACCESS ========== */
bool get_local_sensor_data_copy(imu_sensor_data_entry_t *dest)
{
    if (!dest) {
        return false;
    }
    
    // Copy the current local sensor data
    *dest = g_local_sensor_data;
    
    // Return true if the data is valid
    return g_local_sensor_data.valid;
}

/* ========== MOTOR CONTROL ========== */
// CRITICAL FIX: Motor is ACTIVE LOW - runs when pin is 0, stops when pin is 1
// The logs show pin reads as 0 at startup and motor IS running
// Therefore: 0 = motor ON, 1 = motor OFF (opposite of what comments said)
void motor_turn_off(void)
{
    gpio_pin_set_dt(&motor_dir1, 1);  // FIXED: Set pin HIGH to turn motor OFF
    int verify_state = gpio_pin_get_dt(&motor_dir1);
    LOG_INF("Motor turned OFF - pin state: %d (should be 1)", verify_state);
}

void motor_turn_on(void)
{
    gpio_pin_set_dt(&motor_dir1, 0);  // FIXED: Set pin LOW to turn motor ON
    int verify_state = gpio_pin_get_dt(&motor_dir1);
    LOG_INF("Motor turned ON - pin state: %d (should be 0)", verify_state);
}


/* ========== CIRCULAR BUFFER OPERATIONS ========== */
static void sensor_buffer_init(void)
{
    k_mutex_init(&g_sensor_buffer.mutex);
    g_sensor_buffer.head = 0;
    g_sensor_buffer.tail = 0;
    g_sensor_buffer.count = 0;
}

bool sensor_buffer_push(const imu_sensor_data_entry_t *entry)
{
    k_mutex_lock(&g_sensor_buffer.mutex, K_FOREVER);
    
    g_sensor_buffer.data[g_sensor_buffer.head] = *entry;
    g_sensor_buffer.head = (g_sensor_buffer.head + 1) % SENSOR_BUFFER_SIZE;
    
    if (g_sensor_buffer.count >= SENSOR_BUFFER_SIZE) {
        g_sensor_buffer.tail = (g_sensor_buffer.tail + 1) % SENSOR_BUFFER_SIZE;
    } else {
        g_sensor_buffer.count++;
    }
    
    k_mutex_unlock(&g_sensor_buffer.mutex);
    
    LOG_DBG("Buffer: Added IMU entry (yaw: %.2f°, count: %u)", 
            entry->euler_yaw, g_sensor_buffer.count);
    return true;
}

static bool sensor_buffer_pop(imu_sensor_data_entry_t *entry)
{
    k_mutex_lock(&g_sensor_buffer.mutex, K_FOREVER);
    
    if (g_sensor_buffer.count == 0) {
        k_mutex_unlock(&g_sensor_buffer.mutex);
        return false;
    }
    
    *entry = g_sensor_buffer.data[g_sensor_buffer.tail];
    g_sensor_buffer.tail = (g_sensor_buffer.tail + 1) % SENSOR_BUFFER_SIZE;
    g_sensor_buffer.count--;
    
    k_mutex_unlock(&g_sensor_buffer.mutex);
    return true;
}

uint8_t sensor_buffer_get_count(void)
{
    k_mutex_lock(&g_sensor_buffer.mutex, K_FOREVER);
    uint8_t count = g_sensor_buffer.count;
    k_mutex_unlock(&g_sensor_buffer.mutex);
    return count;
}
#include "lua_bindings.h"
#include "openthread_handler.h"
#include "filesystem_handler.h"
#include "imu_handler.h"
#include "peer_data_store.h"
#include "udp_lua_receiver.h"
#include "udp_test.h"
#include "shell_commands.h"

/* ========== SENSOR DATA PROCESSING ========== */
bool parse_imu_response(const char *payload, imu_sensor_data_entry_t *data)
{
    // Parse JSON-like payload for IMU data
    char *quat_r_ptr = strstr(payload, "\"quat_r\":");
    char *quat_i_ptr = strstr(payload, "\"quat_i\":");
    char *quat_j_ptr = strstr(payload, "\"quat_j\":");
    char *quat_k_ptr = strstr(payload, "\"quat_k\":");
    char *yaw_ptr = strstr(payload, "\"yaw\":");
    char *pitch_ptr = strstr(payload, "\"pitch\":");
    char *roll_ptr = strstr(payload, "\"roll\":");
    char *timestamp_ptr = strstr(payload, "\"timestamp\":");
    char *status_ptr = strstr(payload, "\"status\":");
    char *valid_ptr = strstr(payload, "\"valid\":");

    if (!quat_r_ptr || !quat_i_ptr || !quat_j_ptr || !quat_k_ptr || 
        !timestamp_ptr || !status_ptr || !valid_ptr) {
        LOG_ERR("Invalid IMU sensor response format");
        return false;
    }

    data->quaternion_r = strtof(quat_r_ptr + 9, NULL);
    data->quaternion_i = strtof(quat_i_ptr + 9, NULL);
    data->quaternion_j = strtof(quat_j_ptr + 9, NULL);
    data->quaternion_k = strtof(quat_k_ptr + 9, NULL);
    
    if (yaw_ptr) data->euler_yaw = strtof(yaw_ptr + 6, NULL);
    if (pitch_ptr) data->euler_pitch = strtof(pitch_ptr + 8, NULL);
    if (roll_ptr) data->euler_roll = strtof(roll_ptr + 7, NULL);

    data->timestamp = strtoul(timestamp_ptr + 12, NULL, 10);
    data->status = (uint8_t)strtoul(status_ptr + 9, NULL, 10);
    data->valid = (strncmp(valid_ptr + 8, "true", 4) == 0);

    return true;
}

static void process_latest_sensor_data(void)
{
    imu_sensor_data_entry_t latest_data;
    bool found_valid_data = false;
    uint32_t entries_processed = 0;
    
    uint32_t buffer_count = g_sensor_buffer.count;
    if (buffer_count > 0) {
        // LOG_DBG("Processing %u entries from sensor buffer", buffer_count);
    }
    
    while (sensor_buffer_pop(&latest_data)) {
        entries_processed++;
        if (latest_data.valid) {
            found_valid_data = true;
            
            s_last_sensor_entry = latest_data;
            s_last_sensor_entry_valid = true;
            
            // Calculate angular change from previous reading
            float angular_change = imu_delta_quaternion(
                latest_data.quaternion_r, latest_data.quaternion_i, 
                latest_data.quaternion_j, latest_data.quaternion_k,
                prev_r, prev_i, prev_j, prev_k);
            
            // LOG_DBG("Angular change: %.4f rad (threshold: %.2f rad)", 
            //         angular_change, IMU_THRESHOLD_RADIANS);
            
            // Simple motor control: activate if angular change exceeds threshold
            // Motor auto-trigger disabled for manual control only
            LOG_DBG("IMU auto-trigger disabled - angular change: %.3f rad", angular_change);
            
            // Update LED based on IMU data (e.g., based on yaw angle)
            // DISABLED: LED control not needed - motor uses LED pins
            /*
            bool should_light = (fabsf(latest_data.euler_yaw) > 45.0f); // Activate if tilted >45°
            if (should_light != s_light_on) {
                light_set(should_light);
                LOG_INF("LED %s (yaw: %.2f°)", 
                       should_light ? "ON" : "OFF", latest_data.euler_yaw);
            }
            */
            
            // Filesystem logging disabled by default to prevent storage overflow
            // Data is kept in circular buffer for client transmission
            // Use 'fslog on' command to enable filesystem logging if needed
            if (s_filesystem_mounted) {
                filesystem_save_sensor_data(&latest_data);
            }
            
            // Update previous quaternion for next comparison
            prev_r = latest_data.quaternion_r;
            prev_i = latest_data.quaternion_i;
            prev_j = latest_data.quaternion_j;
            prev_k = latest_data.quaternion_k;
        }
    }
    
    s_buffer_processed_count += entries_processed;
    
    if (found_valid_data) {
        // LOG_INF("Processed %u buffer entries, latest yaw: %.2f°", 
        //         entries_processed, s_last_sensor_entry.euler_yaw);
    }
}

/* ========== PEER SENSOR DATA PROCESSING ========== */

/* Configuration for cross-device control */
// These are now runtime variables (see g_lidar_threshold_mm - simplified control)
#define IMU_YAW_THRESHOLD_DEG 30.0f      // Can be used for peer LED control

static void process_peer_sensor_data(void)
{
    // Process peer LiDAR data (received from LiDAR devices)
    // This controls our motor based on their distance readings
    lidar_sensor_data_entry_t lidar_data;
    uint32_t lidar_entries_processed = 0;
    bool found_valid_lidar = false;
    
    while (peer_data_store_pop_lidar(&lidar_data)) {
        lidar_entries_processed++;
        if (lidar_data.valid) {
            found_valid_lidar = true;
            
            // Simple LiDAR-based motor control - disabled for manual control only
            LOG_DBG("LiDAR auto-trigger disabled - distance: %u mm", lidar_data.distance_mm);
        }
    }
    
    // Process peer IMU data (received from other IMU devices) 
    // This could be used for coordination between multiple IMU devices
    imu_sensor_data_entry_t peer_imu_data;
    uint32_t peer_imu_entries_processed = 0;
    bool found_valid_peer_imu = false;
    
    while (peer_data_store_pop_imu(&peer_imu_data)) {
        peer_imu_entries_processed++;
        if (peer_imu_data.valid) {
            found_valid_peer_imu = true;
            
            // Example: Could sync behavior with peer IMU devices
            // For now, just log the received data
            LOG_DBG("Peer IMU sync: yaw=%.2f°, pitch=%.2f°, roll=%.2f°", 
                   peer_imu_data.euler_yaw, peer_imu_data.euler_pitch, peer_imu_data.euler_roll);
        }
    }
    
    // Log processing summary
    if (found_valid_lidar) {
        LOG_INF("Processed %u peer LiDAR entries for motor control", lidar_entries_processed);
    }
    if (found_valid_peer_imu) {
        LOG_DBG("Processed %u peer IMU entries", peer_imu_entries_processed);
    }
}

/* ========== LOCAL SENSOR READING ========== */
static void sensor_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(sensor_work, sensor_work_handler);

static void sensor_work_handler(struct k_work *work)
{
    sh2_SensorValue_t sensorValue;
    static uint32_t read_attempts = 0;
    static uint32_t read_successes = 0;
    
    // Make these global so shell command can access them
    extern uint32_t g_imu_read_attempts;
    extern uint32_t g_imu_read_successes;
    g_imu_read_attempts = read_attempts;
    g_imu_read_successes = read_successes;
    
    read_attempts++;

    if (imu_get_sensor_event(&sensorValue)) {
        read_successes++;
        
        // Handle different sensor types (ID 5 = rotationVector, ID 40 = arvrStabilizedRV, ID 42 = gyroIntegratedRV)
        // All provide quaternion data, just in different union members
        if (sensorValue.sensorId == 5) {
            // Basic rotation vector (sensor ID 5)
            g_local_sensor_data.quaternion_r = sensorValue.un.rotationVector.real;
            g_local_sensor_data.quaternion_i = sensorValue.un.rotationVector.i;
            g_local_sensor_data.quaternion_j = sensorValue.un.rotationVector.j;
            g_local_sensor_data.quaternion_k = sensorValue.un.rotationVector.k;
        } else if (sensorValue.sensorId == 40) {
            // ARVR Stabilized rotation vector (sensor ID 40)
            g_local_sensor_data.quaternion_r = sensorValue.un.arvrStabilizedRV.real;
            g_local_sensor_data.quaternion_i = sensorValue.un.arvrStabilizedRV.i;
            g_local_sensor_data.quaternion_j = sensorValue.un.arvrStabilizedRV.j;
            g_local_sensor_data.quaternion_k = sensorValue.un.arvrStabilizedRV.k;
        } else if (sensorValue.sensorId == 42) {
            // Gyro Integrated rotation vector (sensor ID 42 = 0x2A)
            g_local_sensor_data.quaternion_r = sensorValue.un.gyroIntegratedRV.real;
            g_local_sensor_data.quaternion_i = sensorValue.un.gyroIntegratedRV.i;
            g_local_sensor_data.quaternion_j = sensorValue.un.gyroIntegratedRV.j;
            g_local_sensor_data.quaternion_k = sensorValue.un.gyroIntegratedRV.k;
        } else {
            // Unknown sensor type - log and skip
            LOG_WRN("Unexpected sensor ID: %u", sensorValue.sensorId);
            goto reschedule_work;
        }
        
        // Convert to Euler angles
        g_local_sensor_data.euler_yaw = imu_quaternion_to_yaw(
            g_local_sensor_data.quaternion_r, g_local_sensor_data.quaternion_i,
            g_local_sensor_data.quaternion_j, g_local_sensor_data.quaternion_k) * 180.0f / M_PI;
        g_local_sensor_data.euler_pitch = imu_quaternion_to_pitch(
            g_local_sensor_data.quaternion_r, g_local_sensor_data.quaternion_i,
            g_local_sensor_data.quaternion_j, g_local_sensor_data.quaternion_k) * 180.0f / M_PI;
        g_local_sensor_data.euler_roll = imu_quaternion_to_roll(
            g_local_sensor_data.quaternion_r, g_local_sensor_data.quaternion_i,
            g_local_sensor_data.quaternion_j, g_local_sensor_data.quaternion_k) * 180.0f / M_PI;
        
        g_local_sensor_data.timestamp = k_uptime_get_32();
        g_local_sensor_data.status = 0;
        g_local_sensor_data.valid = true;

        // Log every 10th successful read (once per second at 10Hz)
        if (read_successes % 10 == 0) {
            // LOG_INF("IMU OK %u/%u: yaw=%.2f° pitch=%.2f° roll=%.2f° qr=%.4f", 
                    // read_successes, read_attempts,
                    // (double)g_local_sensor_data.euler_yaw, 
                    // (double)g_local_sensor_data.euler_pitch, 
                    // (double)g_local_sensor_data.euler_roll,
                    // (double)g_local_sensor_data.quaternion_r);
        }

        // Push local IMU data to buffer for local processing (motor control, LED, etc.)
        sensor_buffer_push(&g_local_sensor_data);

        openthread_push_sensor_data_to_clients();

        // STATUS LED removed - LED pins are used by motor control
        // If you need status indication, add separate GPIO pins
    } else {
        g_local_sensor_data.valid = false;
        // Log every 10th failure at 10Hz = once per second
        if (read_attempts % 10 == 0) {
            // LOG_WRN("IMU read failing: %u/%u successful (%.1f%%)", 
            //         read_successes, read_attempts, 
            //         (read_attempts > 0) ? (100.0 * read_successes / read_attempts) : 0.0);
        }
    }

reschedule_work:
    k_work_reschedule(&sensor_work, K_MSEC(SENSOR_UPDATE_INTERVAL_MS));
}

/* ========== BUFFER PROCESSING ========== */
static void buffer_process_work_handler(struct k_work *work);
static void registration_work_handler(struct k_work *work);
// Removed motor monitoring - simplified like working code

static K_WORK_DELAYABLE_DEFINE(buffer_process_work, buffer_process_work_handler);
static K_WORK_DELAYABLE_DEFINE(registration_work, registration_work_handler);

static void buffer_process_work_handler(struct k_work *work)
{
    uint32_t buffer_count = g_sensor_buffer.count;
    if (buffer_count > 0) {
        // LOG_INF("Processing buffer: %u entries", buffer_count);
    }
    
    // Process our local IMU sensor data (for internal control and client transmission)
    process_latest_sensor_data();
    
    // Process peer sensor data (for cross-device control: LiDAR->motor, IMU->coordination)
    process_peer_sensor_data();
    
    k_work_reschedule(&buffer_process_work, K_MSEC(BUFFER_PROCESSING_INTERVAL_MS));
}

static void registration_work_handler(struct k_work *work)
{
    // Handle deferred registration triggered by Lua set_server() call
    if (g_registration_pending && strlen(g_sensor_server_addr) > 0 && !g_registered_with_server) {
        openthread_register_with_server();
        g_registration_pending = false;
    }
    
    // Reschedule to check again in 1 second
    k_work_reschedule(&registration_work, K_MSEC(1000));
}

/* ========== LUA INITIALIZATION ========== */

#include "lua_bindings.h"

/* ========== SHELL COMMANDS ========== */
#if IS_ENABLED(CONFIG_SHELL)

/* Shell command implementations are in shell_commands.c */
/* Command registrations below */

SHELL_CMD_REGISTER(setserver, NULL, "Set peer server address", sh_set_server);
SHELL_CMD_REGISTER(status, NULL, "Show device status", sh_status);
SHELL_CMD_REGISTER(clients, NULL, "List registered clients", sh_list_clients);
SHELL_CMD_REGISTER(clearclients, NULL, "Clear all clients", sh_clear_clients);
SHELL_CMD_REGISTER(imu, NULL, "Show local IMU status", sh_imu_status);
SHELL_CMD_REGISTER(motor, NULL, "Control motor (on/off/threshold/auto)", sh_motor_control);
SHELL_CMD_REGISTER(peer, NULL, "Show peer sensor data status", sh_peer_status);
SHELL_CMD_REGISTER(lua_exec, NULL, "Execute Lua code", sh_lua_exec);
SHELL_CMD_REGISTER(lua_file, NULL, "Execute Lua script from file", sh_lua_file);
SHELL_CMD_REGISTER(fslog, NULL, "Control filesystem logging (on/off)", sh_filesystem_control);
SHELL_CMD_REGISTER(udptest, NULL, "UDP test commands (stats/send)", sh_udp_test);

#endif /* CONFIG_SHELL */

/* ========== GPIO INITIALIZATION ========== */
static int init_gpio_pins(void)
{
    int ret;
    
    // Initialize motor control pins - Using motor_dir1 as main control (like original)
    // motor_dir1 controls on/off (HIGH=ON, LOW=OFF) matching original working code
    if (!gpio_is_ready_dt(&motor_enable) || !gpio_is_ready_dt(&motor_dir0) ||
        !gpio_is_ready_dt(&motor_dir1) || !gpio_is_ready_dt(&motor_mode)) {
        LOG_ERR("Motor control GPIO pins not ready");
        return -1;
    }

    // CRITICAL FIX: Motor is ACTIVE LOW hardware
    // Pin LOW (0) = motor runs, Pin HIGH (1) = motor stops
    // Configure pins for motor control
    ret = gpio_pin_configure_dt(&motor_enable, GPIO_OUTPUT_ACTIVE);     // Enable pin - keep active
    ret |= gpio_pin_configure_dt(&motor_dir0, GPIO_OUTPUT_ACTIVE);      // Direction control - keep active
    ret |= gpio_pin_configure_dt(&motor_dir1, GPIO_OUTPUT_INACTIVE);    // FIXED: Start INACTIVE (HIGH/1) = motor OFF
    ret |= gpio_pin_configure_dt(&motor_mode, GPIO_OUTPUT_INACTIVE);    // Mode control - power save mode
    
    if (ret < 0) {
        LOG_ERR("Failed to configure motor control pins");
        return ret;
    }

    // FIXED: Motor starts OFF by default with motor_dir1 HIGH (pin = 1)
    LOG_INF("Motor pins initialized: motor_dir1=HIGH (MOTOR OFF due to active-low hardware)");
    
    // Verify the pin state after initialization
    int startup_pin_state = gpio_pin_get_dt(&motor_dir1);
    LOG_INF("Motor pin verification: motor_dir1 state = %d (1=OFF, 0=ON for active-low motor)", startup_pin_state);

    // Initialize IMU control pins
    if (!gpio_is_ready_dt(&clksel0) || !gpio_is_ready_dt(&cs) || !gpio_is_ready_dt(&intn)) {
        LOG_ERR("IMU control GPIO pins not ready");
        return -1;
    }

    ret = gpio_pin_configure_dt(&clksel0, GPIO_OUTPUT_INACTIVE);
    ret |= gpio_pin_configure_dt(&cs, GPIO_OUTPUT_INACTIVE);
    ret |= gpio_pin_configure_dt(&intn, GPIO_INPUT);
    
    if (ret < 0) {
        LOG_ERR("Failed to configure IMU control pins");
        return ret;
    }

    LOG_INF("GPIO pins initialized successfully");
    return 0;
}

/* ========== MAIN FUNCTION ========== */
int main(void)
{
        int rc;
        LOG_INF("RTT test: startup message");
        LOG_INF("=== Merged CoAP Client+Server IMU Device Starting ===");
    
    /* Initialize GPIO pins */
    rc = init_gpio_pins();
    if (rc != 0) {
        LOG_ERR("GPIO initialization failed: %d", rc);
        return rc;
    }

    // FIXED: Motor initialized in OFF state (active-low hardware: pin=1 means OFF)
    LOG_INF("Motor ready - initialized in OFF state (use 'motor on' to enable)");
    
    /* Check the actual pin state after startup */
    int startup_pin_state = gpio_pin_get_dt(&motor_dir1);
    LOG_INF("Startup verification: motor_dir1 actual pin state = %d (1=OFF, 0=ON)", startup_pin_state);
    
    /* Mount filesystem */
    #ifdef CONFIG_FILE_SYSTEM_LITTLEFS
    rc = filesystem_mount();
    if (rc == 0) {
        LOG_INF("Filesystem mounted successfully - ready for Lua script storage");
    } else {
        LOG_ERR("Filesystem mount failed: %d", rc);
    }
    #endif

    /* Initialize Lua */
    rc = lua_init();
    if (rc != 0) {
        LOG_ERR("Lua initialization failed: %d", rc);
    }

    /* Initialize hardware - DK library removed, using direct GPIO only */
    // LED control disabled - all LED pins used by motor
    // light_set(false);

    /* Initialize buffer */
    sensor_buffer_init();
    
    /* Initialize peer data store */
    peer_data_store_init();

    /* Initialize IMU sensor hardware (but don't enable reports yet) */
    sh2_ProductIds_t prodIds;
    if (imu_init(&prodIds)) {
        LOG_INF("BNO08x IMU initialized successfully");
        /* Don't enable sensor yet - wait until after OpenThread init */
    } else {
        LOG_ERR("BNO08x IMU initialization failed");
    }

    /* CRITICAL: Start servicing the sensor immediately in the main loop!
     * OpenThread initialization below can take time, so we need to continuously
     * service the IMU sensor to prevent it from stopping or losing data.
     * The sensor work handler will be started later.
     */

    /* Initialize OpenThread */
    otInstance *inst = openthread_get_default_instance();
    if (!inst) {
        LOG_ERR("Failed to get OpenThread instance");
        return -1;
    }
    
    /* Service sensor during OpenThread init (call every few operations) */
    sh2_SensorValue_t temp_sensor_value;
    imu_get_sensor_event(&temp_sensor_value);
    
    /* TODO: Re-enable callback registration when structure issue is resolved */
    /* openthread_state_changed_callback_register(&g_ot_cb); */
    openthread_network_init(inst);
    
    /* Service sensor */
    imu_get_sensor_event(&temp_sensor_value);
    
    otError err = otThreadSetEnabled(inst, true);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Thread enable failed: %d", err);
    }

    /* Service sensor */
    imu_get_sensor_event(&temp_sensor_value);
    
    /* Add static IPv6 address for stable addressing */
    openthread_add_static_address(inst, IMU_DEVICE_ID);
    LOG_INF("Device accessible at: fd58:b20:91f2:d94a::%x", IMU_DEVICE_ID);

    /* Service sensor */
    imu_get_sensor_event(&temp_sensor_value);

    /* Start CoAP server (handles both client and server roles) */
    openthread_coap_server_start(inst);

    /* Service sensor */
    imu_get_sensor_event(&temp_sensor_value);

    /* UDP test receiver disabled - conflicts with UDP Lua receiver on port 12345 */
    /* Use udp_lua_receiver for both testing and script execution */
    // rc = udp_test_init(inst);
    
    /* Initialize UDP Lua receiver for remote script execution */
    rc = udp_lua_init(inst);
    if (rc == 0) {
        LOG_INF("UDP Lua receiver started on port %d", UDP_LUA_PORT);
        LOG_WRN("*** Remote code execution enabled! Use on trusted networks only ***");
    } else {
        LOG_ERR("UDP Lua receiver initialization failed: %d", rc);
    }

    /* Service sensor */
    imu_get_sensor_event(&temp_sensor_value);

    /* Print IP addresses */
    {
        const otNetifAddress *addr = otIp6GetUnicastAddresses(inst);
        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        LOG_INF("=== IPv6 Addresses ===");
        for (; addr; addr = addr->mNext) {
            otIp6AddressToString(&addr->mAddress, addr_str, sizeof(addr_str));
            LOG_INF("  %s", addr_str);
            /* Service sensor even during address printing */
            imu_get_sensor_event(&temp_sensor_value);
        }
    }

    /* NOW enable the sensor - after all initialization is complete
     * This ensures we can service it continuously from this point forward
     */
    LOG_INF("Enabling IMU sensor (after OpenThread init)...");
    
    /* CRITICAL: Start the sensor work handler BEFORE enabling sensor
     * This ensures continuous servicing starts immediately when sensor begins reporting
     */
    k_work_reschedule(&sensor_work, K_NO_WAIT);
    
    /* Small delay to let work queue system initialize */
    k_sleep(K_MSEC(20));
    
    bool sensor_enabled = false;
    // Try sensor ID 5 (basic rotation vector) first
    if (imu_enable_report(5, 40*1000)) {
        LOG_INF("Enabled rotation vector report (sensor 5)");
        sensor_enabled = true;
    } else {
        LOG_WRN("Failed to enable rotation vector (5), trying ARVR stabilized RV (40)...");
        // Fallback to ARVR stabilized RV (sensor ID 40)
        if (imu_enable_report(40, 40*1000)) {
            LOG_INF("Enabled ARVR stabilized rotation vector report (sensor 40)");
            sensor_enabled = true;
        } else {
            LOG_ERR("Failed to enable any rotation vector sensor!");
        }
    }
    
    if (!sensor_enabled) {
        LOG_ERR("Could not enable IMU sensor reports - continuing anyway");
    }
    
    /* Wait for initial IMU reading (with timeout) */
    sh2_SensorValue_t sensorValue;
    int retry_count = 0;
    const int max_retries = 200; // 2 seconds total (200 * 10ms)
    
    LOG_INF("Waiting for initial IMU reading...");
    while (!imu_get_sensor_event(&sensorValue) && retry_count < max_retries) {
        k_sleep(K_MSEC(10));
        retry_count++;
        
        // Log progress every 50 iterations (500ms)
        if (retry_count % 50 == 0) {
            LOG_INF("Still waiting for IMU data... (%d ms elapsed)", retry_count * 10);
        }
    }
    
    if (retry_count < max_retries) {
        // Handle different sensor types (ID 5 = rotationVector, ID 40 = arvrStabilizedRV)
        if (sensorValue.sensorId == 5) {
            prev_r = sensorValue.un.rotationVector.real;
            prev_i = sensorValue.un.rotationVector.i;
            prev_j = sensorValue.un.rotationVector.j;
            prev_k = sensorValue.un.rotationVector.k;
        } else if (sensorValue.sensorId == 40) {
            prev_r = sensorValue.un.arvrStabilizedRV.real;
            prev_i = sensorValue.un.arvrStabilizedRV.i;
            prev_j = sensorValue.un.arvrStabilizedRV.j;
            prev_k = sensorValue.un.arvrStabilizedRV.k;
        }
        LOG_INF("Initial IMU reading obtained (sensor ID %u)", sensorValue.sensorId);
    } else {
        LOG_WRN("Timeout waiting for initial IMU reading, using defaults");
        prev_r = 1.0f;
        prev_i = 0.0f;
        prev_j = 0.0f;
        prev_k = 0.0f;
    }

    /* Sensor work handler already started before re-enable above */
    /* Start buffer processing task (CLIENT role) */
    k_work_reschedule(&buffer_process_work, K_MSEC(BUFFER_PROCESSING_INTERVAL_MS));
    
    /* Start registration work handler (for deferred server registration) */
    k_work_reschedule(&registration_work, K_MSEC(1000));  // Check every second
    
    /* Start motor monitoring to detect unexpected pin changes */
    // Removed motor monitoring startup
    
    LOG_INF("=== System Ready ===");
    LOG_INF("SERVER Mode: Reading local BNO08x IMU, pushing to clients");
    LOG_INF("CLIENT Mode: Receiving peer sensor data, controlling motor/LED");
    LOG_INF("BIDIRECTIONAL: LiDAR data controls IMU motor, IMU data shared for coordination");
    LOG_INF("Use 'help' for shell commands");
    /* Get OpenThread instance for tasklet processing */
    otInstance *instance = openthread_get_default_instance();
    
    /* Run OpenThread processing loop - MUST service IMU continuously like original code!
     * CRITICAL: The BNO08x IMU requires sh2_service() to be called frequently
     * to properly process I2C transactions. However, we need to balance frequency
     * with I2C bus reliability. Reduced from 1ms to 5ms to reduce bus stress.
     */
    while (1) {
        otTaskletsProcess(instance);  // Process OpenThread stack
        
        // Continuously service IMU to feed data to circular buffer
        // Match the working implementation: service every 1ms for responsive motor control
        sh2_SensorValue_t tempValue;
        imu_get_sensor_event(&tempValue);
        
        k_sleep(K_MSEC(1));  // Service every 1ms like the working code
    }
    
    return 0;
}
