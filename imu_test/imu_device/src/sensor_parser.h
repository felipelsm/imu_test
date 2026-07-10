/* Sensor Data Parser
 * Parses JSON payloads from CoAP messages for both IMU and LiDAR sensors
 */

#ifndef SENSOR_PARSER_H
#define SENSOR_PARSER_H

#include "sensor_types.h"
#include <stdbool.h>
#include <stddef.h>  /* for size_t */

/* Parse IMU sensor data from JSON payload
 * 
 * Expected format:
 * {"type":"imu","quat_r":0.123,"quat_i":0.456,"quat_j":0.789,"quat_k":0.012,
 *  "yaw":45.2,"pitch":10.5,"roll":-5.3,"timestamp":12345,"status":0,"valid":true}
 * 
 * Returns: true if parsing successful, false otherwise
 */
bool sensor_parser_parse_imu(const char *payload, imu_sensor_data_entry_t *data);

/* Parse LiDAR sensor data from JSON payload
 * 
 * Expected format:
 * {"type":"lidar","distance":1234,"timestamp":56789,"status":0,"valid":true}
 * 
 * Returns: true if parsing successful, false otherwise
 */
bool sensor_parser_parse_lidar(const char *payload, lidar_sensor_data_entry_t *data);

/* Detect sensor type from JSON payload
 * Returns: SENSOR_TYPE_IMU, SENSOR_TYPE_LIDAR, or SENSOR_TYPE_UNKNOWN
 */
sensor_type_t sensor_parser_detect_type(const char *payload);

/* Format IMU data as JSON for CoAP transmission
 * Returns: number of characters written, or -1 on error
 */
int sensor_parser_format_imu(const imu_sensor_data_entry_t *data, 
                             char *buffer, size_t buffer_size);

/* Format LiDAR data as JSON for CoAP transmission
 * Returns: number of characters written, or -1 on error
 */
int sensor_parser_format_lidar(const lidar_sensor_data_entry_t *data, 
                               char *buffer, size_t buffer_size);

#endif /* SENSOR_PARSER_H */
