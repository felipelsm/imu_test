/* Peer Sensor Data Store
 * 
 * Thread-safe circular buffer storage for sensor data received from peer devices.
 * Follows the same pattern as the main sensor_buffer in main.c
 * 
 * IMU Device Usage:
 *   - Stores LiDAR data received from LiDAR peer via CoAP
 *   - Provides buffering and batch processing like main sensor buffer
 * 
 * LiDAR Device Usage:
 *   - Stores IMU data received from IMU peer via CoAP
 *   - Provides buffering and batch processing like main sensor buffer
 */

#ifndef PEER_DATA_STORE_H
#define PEER_DATA_STORE_H

#include "sensor_types.h"
#include <stdbool.h>
#include <stdint.h>

#ifndef PEER_LIDAR_BUFFER_SIZE
#define PEER_LIDAR_BUFFER_SIZE 32  // Match main sensor buffer size
#endif

#ifndef PEER_IMU_BUFFER_SIZE
#define PEER_IMU_BUFFER_SIZE 32    // Match main sensor buffer size
#endif

/* Initialize peer data store with circular buffers */
void peer_data_store_init(void);

/* Push received LiDAR data from peer into circular buffer (used by IMU device)
 * Returns: true if successful, false if buffer full (oldest data dropped)
 */
bool peer_data_store_push_lidar(const lidar_sensor_data_entry_t *data);

/* Pop oldest LiDAR data from circular buffer (used by IMU device)
 * Returns: true if data available, false if buffer empty
 */
bool peer_data_store_pop_lidar(lidar_sensor_data_entry_t *data);

/* Get count of buffered LiDAR entries */
uint8_t peer_data_store_get_lidar_count(void);

/* Push received IMU data from peer into circular buffer (used by LiDAR device)
 * Returns: true if successful, false if buffer full (oldest data dropped)
 */
bool peer_data_store_push_imu(const imu_sensor_data_entry_t *data);

/* Pop oldest IMU data from circular buffer (used by LiDAR device)
 * Returns: true if data available, false if buffer empty
 */
bool peer_data_store_pop_imu(imu_sensor_data_entry_t *data);

/* Get count of buffered IMU entries */
uint8_t peer_data_store_get_imu_count(void);

/* Get latest (most recent) LiDAR data without removing from buffer
 * Returns: true if valid data available, false otherwise
 */
bool peer_data_store_get_latest_lidar(lidar_sensor_data_entry_t *data);

/* Get latest (most recent) IMU data without removing from buffer
 * Returns: true if valid data available, false otherwise
 */
bool peer_data_store_get_latest_imu(imu_sensor_data_entry_t *data);

/* Check if peer LiDAR buffer has data */
bool peer_data_store_has_lidar_data(void);

/* Check if peer IMU buffer has data */
bool peer_data_store_has_imu_data(void);

/* Get age of last LiDAR update in milliseconds */
uint32_t peer_data_store_get_lidar_age_ms(void);

/* Get age of last IMU update in milliseconds */
uint32_t peer_data_store_get_imu_age_ms(void);

/* Clear all stored peer data */
void peer_data_store_clear(void);

#endif /* PEER_DATA_STORE_H */
