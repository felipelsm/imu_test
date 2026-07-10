/* Multi-Peer Data Store
 * 
 * Extended peer data storage supporting SIMULTANEOUS connections to multiple devices.
 * Unlike peer_data_store.c (single peer, 2 buffers), this supports multiple peers
 * with separate buffers for each.
 * 
 * Architecture:
 *   - Up to MAX_PEERS simultaneous peer devices
 *   - Each peer has its own circular buffers for LiDAR and/or IMU data
 *   - Thread-safe with per-peer mutexes
 *   - Automatic peer registration based on IPv6 address
 * 
 * Use Cases:
 *   - Hub device collecting from multiple sensors
 *   - Multi-zone monitoring (multiple IMUs in different locations)
 *   - Coordinated distance monitoring (multiple LiDARs)
 *   - Sensor fusion from multiple sources
 */

#ifndef MULTI_PEER_STORE_H
#define MULTI_PEER_STORE_H

#include "sensor_types.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Configuration */
#define MAX_PEERS 8                    // Maximum number of simultaneous peer devices
#define PEER_BUFFER_SIZE 16            // Circular buffer size per peer per sensor type
#define PEER_ADDRESS_SIZE 46           // IPv6 address string size (45 + null)

/* Peer device identifier */
typedef struct {
    char address[PEER_ADDRESS_SIZE];   // IPv6 address string
    bool active;                        // Is this slot in use?
    uint32_t last_update_time;         // Last data received timestamp
    uint32_t registration_time;        // When peer was registered
} peer_info_t;

/* Peer data statistics */
typedef struct {
    uint32_t total_messages;           // Total messages received from this peer
    uint32_t lidar_messages;           // LiDAR messages received
    uint32_t imu_messages;             // IMU messages received
    uint32_t dropped_messages;         // Messages dropped (buffer full)
    uint32_t last_message_time;        // Timestamp of last message
} peer_stats_t;

/* Initialize multi-peer data store */
void multi_peer_store_init(void);

/* Register a new peer device by IPv6 address
 * Returns: peer_id (0 to MAX_PEERS-1) on success, -1 if full
 */
int multi_peer_register(const char *ipv6_address);

/* Unregister a peer device
 * Returns: true on success, false if peer_id invalid
 */
bool multi_peer_unregister(int peer_id);

/* Find peer ID by IPv6 address
 * Returns: peer_id if found, -1 if not found
 */
int multi_peer_find(const char *ipv6_address);

/* Push LiDAR data for a specific peer
 * Returns: true on success, false on error
 */
bool multi_peer_push_lidar(int peer_id, const lidar_sensor_data_entry_t *data);

/* Push LiDAR data by IPv6 address (auto-registers if new)
 * Returns: true on success, false on error
 */
bool multi_peer_push_lidar_by_addr(const char *ipv6_address, 
                                    const lidar_sensor_data_entry_t *data);

/* Push IMU data for a specific peer
 * Returns: true on success, false on error
 */
bool multi_peer_push_imu(int peer_id, const imu_sensor_data_entry_t *data);

/* Push IMU data by IPv6 address (auto-registers if new)
 * Returns: true on success, false on error
 */
bool multi_peer_push_imu_by_addr(const char *ipv6_address,
                                  const imu_sensor_data_entry_t *data);

/* Get latest LiDAR data from a specific peer
 * Returns: true if data available, false otherwise
 */
bool multi_peer_get_latest_lidar(int peer_id, lidar_sensor_data_entry_t *data);

/* Get latest IMU data from a specific peer
 * Returns: true if data available, false otherwise
 */
bool multi_peer_get_latest_imu(int peer_id, imu_sensor_data_entry_t *data);

/* Pop oldest LiDAR data from a specific peer
 * Returns: true if data available, false otherwise
 */
bool multi_peer_pop_lidar(int peer_id, lidar_sensor_data_entry_t *data);

/* Pop oldest IMU data from a specific peer
 * Returns: true if data available, false otherwise
 */
bool multi_peer_pop_imu(int peer_id, imu_sensor_data_entry_t *data);

/* Get buffer counts for a peer */
uint8_t multi_peer_get_lidar_count(int peer_id);
uint8_t multi_peer_get_imu_count(int peer_id);

/* Check if peer has data */
bool multi_peer_has_lidar_data(int peer_id);
bool multi_peer_has_imu_data(int peer_id);

/* Get age of last update from peer (milliseconds) */
uint32_t multi_peer_get_age_ms(int peer_id);
uint32_t multi_peer_get_lidar_age_ms(int peer_id);
uint32_t multi_peer_get_imu_age_ms(int peer_id);

/* Get peer information */
bool multi_peer_get_info(int peer_id, peer_info_t *info);
bool multi_peer_get_stats(int peer_id, peer_stats_t *stats);

/* Get list of all active peers
 * Returns: number of active peers, fills peer_ids array
 */
int multi_peer_get_active_list(int *peer_ids, int max_peers);

/* Get total number of registered peers */
int multi_peer_get_count(void);

/* Clear all data for a specific peer */
void multi_peer_clear_peer(int peer_id);

/* Clear all data for all peers */
void multi_peer_clear_all(void);

/* Iterate through all buffered LiDAR data from a peer
 * Call with index=0 initially, increments internally
 * Returns: true if data retrieved, false if no more data
 * Example:
 *   int idx = 0;
 *   lidar_sensor_data_entry_t data;
 *   while (multi_peer_iterate_lidar(peer_id, &idx, &data)) {
 *       // process data
 *   }
 */
bool multi_peer_iterate_lidar(int peer_id, int *index, lidar_sensor_data_entry_t *data);
bool multi_peer_iterate_imu(int peer_id, int *index, imu_sensor_data_entry_t *data);

/* Debug: Print status of all peers */
void multi_peer_print_status(void);

#endif /* MULTI_PEER_STORE_H */
