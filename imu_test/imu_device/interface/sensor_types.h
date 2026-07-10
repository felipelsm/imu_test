/* Unified Sensor Types Interface
 * Shared data structures for IMU and LiDAR sensors
 * Used by both IMU and LiDAR devices for cross-device communication
 */

#ifndef SENSOR_TYPES_H
#define SENSOR_TYPES_H

#include <stdint.h>
#include <stdbool.h>

/* Sensor type enumeration */
typedef enum {
    SENSOR_TYPE_UNKNOWN = 0,
    SENSOR_TYPE_IMU = 1,        // Inertial Measurement Unit (BNO08x)
    SENSOR_TYPE_LIDAR = 2,      // LiDAR distance sensor (VL53L0X)
} sensor_type_t;

/* IMU sensor data structure */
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
} imu_sensor_data_entry_t;

/* LiDAR sensor data structure */
typedef struct {
    uint32_t distance_mm;     // Distance in millimeters
    uint32_t timestamp;       // Timestamp in milliseconds
    uint8_t status;           // LiDAR status code
    bool valid;               // Whether the reading is valid
} lidar_sensor_data_entry_t;

/* Motor control data */
typedef struct {
    bool motor_enable;        // Motor enable state
    bool motor_dir0;          // Motor direction pin 0
    bool motor_dir1;          // Motor direction pin 1
    bool motor_mode;          // Motor mode (PFM/PWM)
} motor_control_data_t;

#endif /* SENSOR_TYPES_H */
