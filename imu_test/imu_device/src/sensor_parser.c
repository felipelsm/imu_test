/* Sensor Data Parser Implementation
 * Parses JSON payloads for cross-device communication
 */

#include "sensor_parser.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(sensor_parser, LOG_LEVEL_DBG);

/* Helper: Find JSON field in payload */
static char* find_json_field(const char *payload, const char *field_name)
{
    char search_str[64];
    snprintf(search_str, sizeof(search_str), "\"%s\":", field_name);
    return strstr(payload, search_str);
}

/* Helper: Parse boolean value */
static bool parse_bool(const char *ptr)
{
    if (!ptr) return false;
    return (strncmp(ptr, "true", 4) == 0);
}

/* Detect sensor type from JSON */
sensor_type_t sensor_parser_detect_type(const char *payload)
{
    if (!payload) {
        return SENSOR_TYPE_UNKNOWN;
    }

    // Try to find explicit "type" field
    char *type_ptr = find_json_field(payload, "type");
    if (type_ptr) {
        type_ptr = strchr(type_ptr, ':');
        if (type_ptr) {
            type_ptr++;
            while (*type_ptr == ' ' || *type_ptr == '"') type_ptr++;
            
            if (strncmp(type_ptr, "imu", 3) == 0) {
                return SENSOR_TYPE_IMU;
            } else if (strncmp(type_ptr, "lidar", 5) == 0) {
                return SENSOR_TYPE_LIDAR;
            }
        }
    }

    // Fallback: detect by fields present
    if (strstr(payload, "quat_r") || strstr(payload, "quaternion_r")) {
        return SENSOR_TYPE_IMU;
    }
    if (strstr(payload, "distance")) {
        return SENSOR_TYPE_LIDAR;
    }

    return SENSOR_TYPE_UNKNOWN;
}

/* Parse IMU sensor data */
bool sensor_parser_parse_imu(const char *payload, imu_sensor_data_entry_t *data)
{
    if (!payload || !data) {
        LOG_ERR("Invalid parameters for IMU parsing");
        return false;
    }

    // Support both "quat_r" and "quaternion_r" field names
    char *quat_r_ptr = find_json_field(payload, "quat_r");
    if (!quat_r_ptr) {
        quat_r_ptr = find_json_field(payload, "quaternion_r");
    }
    
    char *quat_i_ptr = find_json_field(payload, "quat_i");
    if (!quat_i_ptr) {
        quat_i_ptr = find_json_field(payload, "quaternion_i");
    }
    
    char *quat_j_ptr = find_json_field(payload, "quat_j");
    if (!quat_j_ptr) {
        quat_j_ptr = find_json_field(payload, "quaternion_j");
    }
    
    char *quat_k_ptr = find_json_field(payload, "quat_k");
    if (!quat_k_ptr) {
        quat_k_ptr = find_json_field(payload, "quaternion_k");
    }

    // Quaternion values are required
    if (!quat_r_ptr || !quat_i_ptr || !quat_j_ptr || !quat_k_ptr) {
        LOG_ERR("Missing required quaternion fields in IMU data");
        return false;
    }

    // Parse quaternion values
    data->quaternion_r = strtof(strchr(quat_r_ptr, ':') + 1, NULL);
    data->quaternion_i = strtof(strchr(quat_i_ptr, ':') + 1, NULL);
    data->quaternion_j = strtof(strchr(quat_j_ptr, ':') + 1, NULL);
    data->quaternion_k = strtof(strchr(quat_k_ptr, ':') + 1, NULL);

    // Parse Euler angles (optional)
    char *yaw_ptr = find_json_field(payload, "yaw");
    char *pitch_ptr = find_json_field(payload, "pitch");
    char *roll_ptr = find_json_field(payload, "roll");
    
    data->euler_yaw = yaw_ptr ? strtof(strchr(yaw_ptr, ':') + 1, NULL) : 0.0f;
    data->euler_pitch = pitch_ptr ? strtof(strchr(pitch_ptr, ':') + 1, NULL) : 0.0f;
    data->euler_roll = roll_ptr ? strtof(strchr(roll_ptr, ':') + 1, NULL) : 0.0f;

    // Parse metadata
    char *timestamp_ptr = find_json_field(payload, "timestamp");
    char *status_ptr = find_json_field(payload, "status");
    char *valid_ptr = find_json_field(payload, "valid");

    data->timestamp = timestamp_ptr ? strtoul(strchr(timestamp_ptr, ':') + 1, NULL, 10) : 0;
    data->status = status_ptr ? (uint8_t)strtoul(strchr(status_ptr, ':') + 1, NULL, 10) : 0;
    
    if (valid_ptr) {
        char *value_start = strchr(valid_ptr, ':') + 1;
        while (*value_start == ' ') value_start++;
        data->valid = parse_bool(value_start);
    } else {
        data->valid = true; // Default to valid
    }

    LOG_DBG("Parsed IMU: quat(%.3f,%.3f,%.3f,%.3f) yaw=%.2f° valid=%d", 
            data->quaternion_r, data->quaternion_i, data->quaternion_j, data->quaternion_k,
            data->euler_yaw, data->valid);

    return true;
}

/* Parse LiDAR sensor data */
bool sensor_parser_parse_lidar(const char *payload, lidar_sensor_data_entry_t *data)
{
    if (!payload || !data) {
        LOG_ERR("Invalid parameters for LiDAR parsing");
        return false;
    }

    char *distance_ptr = find_json_field(payload, "distance");
    if (!distance_ptr) {
        LOG_ERR("Missing required distance field in LiDAR data");
        return false;
    }

    // Parse distance (required)
    data->distance_mm = strtoul(strchr(distance_ptr, ':') + 1, NULL, 10);

    // Parse metadata (optional)
    char *timestamp_ptr = find_json_field(payload, "timestamp");
    char *status_ptr = find_json_field(payload, "status");
    char *valid_ptr = find_json_field(payload, "valid");

    data->timestamp = timestamp_ptr ? strtoul(strchr(timestamp_ptr, ':') + 1, NULL, 10) : 0;
    data->status = status_ptr ? (uint8_t)strtoul(strchr(status_ptr, ':') + 1, NULL, 10) : 0;
    
    if (valid_ptr) {
        char *value_start = strchr(valid_ptr, ':') + 1;
        while (*value_start == ' ') value_start++;
        data->valid = parse_bool(value_start);
    } else {
        data->valid = true; // Default to valid
    }

    LOG_DBG("Parsed LiDAR: distance=%u mm, valid=%d", 
            data->distance_mm, data->valid);

    return true;
}

/* Format IMU data as JSON */
int sensor_parser_format_imu(const imu_sensor_data_entry_t *data, 
                            char *buffer, size_t buffer_size)
{
    if (!data || !buffer || buffer_size == 0) {
        return -1;
    }

    return snprintf(buffer, buffer_size,
        "{\"type\":\"imu\","
        "\"quat_r\":%.6f,\"quat_i\":%.6f,\"quat_j\":%.6f,\"quat_k\":%.6f,"
        "\"yaw\":%.2f,\"pitch\":%.2f,\"roll\":%.2f,"
        "\"timestamp\":%u,\"status\":%u,\"valid\":%s}",
        data->quaternion_r, data->quaternion_i, data->quaternion_j, data->quaternion_k,
        data->euler_yaw, data->euler_pitch, data->euler_roll,
        data->timestamp, data->status, data->valid ? "true" : "false");
}

/* Format LiDAR data as JSON */
int sensor_parser_format_lidar(const lidar_sensor_data_entry_t *data, 
                               char *buffer, size_t buffer_size)
{
    if (!data || !buffer || buffer_size == 0) {
        return -1;
    }

    return snprintf(buffer, buffer_size,
        "{\"type\":\"lidar\",\"distance\":%u,\"timestamp\":%u,\"status\":%u,\"valid\":%s}",
        data->distance_mm, data->timestamp, data->status, 
        data->valid ? "true" : "false");
}
