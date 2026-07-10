/* Sensor Common Definitions
 * 
 * Generic sensor packet format for extensible multi-sensor support.
 * This allows adding new sensor types without major refactoring.
 * 
 * Architecture:
 * - All sensors use the same packet structure (sensor_packet_t)
 * - Each sensor has a unique ID (sensor_id)
 * - Sensor-specific data is stored in flexible data[] array
 * - Magic number helps validate packet integrity
 */

#ifndef SENSOR_COMMON_H
#define SENSOR_COMMON_H

#include <stdint.h>
#include <stdbool.h>

/* verify valid sensor packets */
#define SENSOR_MAGIC 0x5E55  // "SENS" in hex-ish

/* Maximum sensor data payload size */
#define SENSOR_MAX_DATA_SIZE 64

/* Sensor type identifiers 
 * Add new sensor types here 
 */
typedef enum {
    SENSOR_TYPE_DISTANCE = 0,    // VL53L0X distance sensor
    SENSOR_TYPE_IMU = 1,         // IMU/accelerometer (future)
    SENSOR_TYPE_TEMPERATURE = 2, // Temperature sensor (future)
    SENSOR_TYPE_PRESSURE = 3,    // Pressure sensor (future)
} sensor_type;

/* Generic sensor packet structure
 * 
 * This packet format works for ANY sensor type.
 * Different sensors have different data formats, which are
 * stored in the flexible data[] array.
 * 
 * Usage:
 *   sensor_packet_t packet;
 *   packet.magic = SENSOR_MAGIC;
 *   packet.sensor_id = SENSOR_TYPE_DISTANCE;
 *   packet.timestamp = k_uptime_get_32();
 *   // ... fill data[] with sensor-specific structure
 */
typedef struct __attribute__((packed)) {
    uint16_t magic;              // Always SENSOR_MAGIC (0x5E55)
    uint8_t  sensor_id;          // Which sensor (sensor_type)
    uint32_t timestamp;          // When was this reading taken (ms)
    uint8_t  data_len;           // How many bytes of data
    // maybe dynamic allocation later?
    uint8_t  data[SENSOR_MAX_DATA_SIZE];  // Sensor-specific data 
} sensor_packet;

/* Sensor packet validation */
static inline bool sensor_packet_is_valid(const sensor_packet *packet)
{
    if (!packet) return false;
    if (packet->magic != SENSOR_MAGIC) return false;
    if (packet->data_len > SENSOR_MAX_DATA_SIZE) return false;
    return true;
}

/* Get sensor type name for logging */
static inline const char *sensor_type_to_string(sensor_type type)
{
    switch (type) {
        case SENSOR_TYPE_DISTANCE:    return "Distance";
        case SENSOR_TYPE_IMU:         return "IMU";
        case SENSOR_TYPE_TEMPERATURE: return "Temperature";
        case SENSOR_TYPE_PRESSURE:    return "Pressure";
        default:                      return "Unknown";
    }
}

#endif /* SENSOR_COMMON_H */
