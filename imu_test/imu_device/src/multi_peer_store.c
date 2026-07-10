/* Multi-Peer Data Store Implementation
 * Supports simultaneous connections to multiple peer devices
 */

#include "multi_peer_store.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(multi_peer_store, LOG_LEVEL_DBG);

/* Per-peer circular buffer structure */
typedef struct {
    // LiDAR data buffer
    lidar_sensor_data_entry_t lidar_data[PEER_BUFFER_SIZE];
    uint8_t lidar_head;
    uint8_t lidar_tail;
    uint8_t lidar_count;
    uint32_t lidar_last_update;
    
    // IMU data buffer
    imu_sensor_data_entry_t imu_data[PEER_BUFFER_SIZE];
    uint8_t imu_head;
    uint8_t imu_tail;
    uint8_t imu_count;
    uint32_t imu_last_update;
    
    // Peer information
    peer_info_t info;
    peer_stats_t stats;
    
    // Thread safety
    struct k_mutex mutex;
    
} peer_slot_t;

/* Global peer storage */
static peer_slot_t peers[MAX_PEERS];
static struct k_mutex global_mutex;
static bool initialized = false;

/* ========== INITIALIZATION ========== */

void multi_peer_store_init(void)
{
    if (initialized) {
        LOG_WRN("Multi-peer store already initialized");
        return;
    }
    
    k_mutex_init(&global_mutex);
    
    for (int i = 0; i < MAX_PEERS; i++) {
        k_mutex_init(&peers[i].mutex);
        peers[i].info.active = false;
        peers[i].info.address[0] = '\0';
        peers[i].lidar_count = 0;
        peers[i].imu_count = 0;
        memset(&peers[i].stats, 0, sizeof(peer_stats_t));
    }
    
    initialized = true;
    LOG_INF("Multi-peer store initialized (max %d peers, %d entries/peer/type)",
            MAX_PEERS, PEER_BUFFER_SIZE);
}

/* ========== PEER MANAGEMENT ========== */

int multi_peer_register(const char *ipv6_address)
{
    if (!ipv6_address || strlen(ipv6_address) == 0) {
        LOG_ERR("Invalid IPv6 address");
        return -1;
    }
    
    if (strlen(ipv6_address) >= PEER_ADDRESS_SIZE) {
        LOG_ERR("IPv6 address too long: %zu bytes", strlen(ipv6_address));
        return -1;
    }
    
    k_mutex_lock(&global_mutex, K_FOREVER);
    
    // Check if already registered
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].info.active && 
            strcmp(peers[i].info.address, ipv6_address) == 0) {
            k_mutex_unlock(&global_mutex);
            LOG_DBG("Peer already registered: %s (ID %d)", ipv6_address, i);
            return i;
        }
    }
    
    // Find empty slot
    int peer_id = -1;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!peers[i].info.active) {
            peer_id = i;
            break;
        }
    }
    
    if (peer_id < 0) {
        k_mutex_unlock(&global_mutex);
        LOG_ERR("No free peer slots (max %d)", MAX_PEERS);
        return -1;
    }
    
    // Initialize peer slot
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    strncpy(peers[peer_id].info.address, ipv6_address, PEER_ADDRESS_SIZE - 1);
    peers[peer_id].info.address[PEER_ADDRESS_SIZE - 1] = '\0';
    peers[peer_id].info.active = true;
    peers[peer_id].info.registration_time = k_uptime_get_32();
    peers[peer_id].info.last_update_time = 0;
    
    peers[peer_id].lidar_head = 0;
    peers[peer_id].lidar_tail = 0;
    peers[peer_id].lidar_count = 0;
    peers[peer_id].imu_head = 0;
    peers[peer_id].imu_tail = 0;
    peers[peer_id].imu_count = 0;
    
    memset(&peers[peer_id].stats, 0, sizeof(peer_stats_t));
    
    k_mutex_unlock(&peers[peer_id].mutex);
    k_mutex_unlock(&global_mutex);
    
    LOG_INF("Registered peer %d: %s", peer_id, ipv6_address);
    
    return peer_id;
}

bool multi_peer_unregister(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    LOG_INF("Unregistering peer %d: %s", peer_id, peers[peer_id].info.address);
    
    peers[peer_id].info.active = false;
    peers[peer_id].info.address[0] = '\0';
    peers[peer_id].lidar_count = 0;
    peers[peer_id].imu_count = 0;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

int multi_peer_find(const char *ipv6_address)
{
    if (!ipv6_address) {
        return -1;
    }
    
    k_mutex_lock(&global_mutex, K_FOREVER);
    
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].info.active && 
            strcmp(peers[i].info.address, ipv6_address) == 0) {
            k_mutex_unlock(&global_mutex);
            return i;
        }
    }
    
    k_mutex_unlock(&global_mutex);
    return -1;
}

/* ========== LIDAR DATA OPERATIONS ========== */

bool multi_peer_push_lidar(int peer_id, const lidar_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active) {
        k_mutex_unlock(&peers[peer_id].mutex);
        LOG_ERR("Peer %d not active", peer_id);
        return false;
    }
    
    // Store data in circular buffer
    peers[peer_id].lidar_data[peers[peer_id].lidar_head] = *data;
    peers[peer_id].lidar_head = (peers[peer_id].lidar_head + 1) % PEER_BUFFER_SIZE;
    
    if (peers[peer_id].lidar_count >= PEER_BUFFER_SIZE) {
        // Buffer full, drop oldest
        peers[peer_id].lidar_tail = (peers[peer_id].lidar_tail + 1) % PEER_BUFFER_SIZE;
        peers[peer_id].stats.dropped_messages++;
    } else {
        peers[peer_id].lidar_count++;
    }
    
    peers[peer_id].lidar_last_update = k_uptime_get_32();
    peers[peer_id].info.last_update_time = peers[peer_id].lidar_last_update;
    
    // Update statistics
    peers[peer_id].stats.total_messages++;
    peers[peer_id].stats.lidar_messages++;
    peers[peer_id].stats.last_message_time = peers[peer_id].lidar_last_update;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    LOG_DBG("Peer %d LiDAR: distance=%u mm, count=%u/%d",
            peer_id, data->distance_mm, peers[peer_id].lidar_count, PEER_BUFFER_SIZE);
    
    return true;
}

bool multi_peer_push_lidar_by_addr(const char *ipv6_address, 
                                    const lidar_sensor_data_entry_t *data)
{
    if (!ipv6_address || !data) {
        return false;
    }
    
    // Find or register peer
    int peer_id = multi_peer_find(ipv6_address);
    if (peer_id < 0) {
        peer_id = multi_peer_register(ipv6_address);
        if (peer_id < 0) {
            return false;
        }
    }
    
    return multi_peer_push_lidar(peer_id, data);
}

bool multi_peer_get_latest_lidar(int peer_id, lidar_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].lidar_count == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    // Get most recent entry (head - 1)
    int latest_index = (peers[peer_id].lidar_head - 1 + PEER_BUFFER_SIZE) % PEER_BUFFER_SIZE;
    *data = peers[peer_id].lidar_data[latest_index];
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

bool multi_peer_pop_lidar(int peer_id, lidar_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].lidar_count == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    *data = peers[peer_id].lidar_data[peers[peer_id].lidar_tail];
    peers[peer_id].lidar_tail = (peers[peer_id].lidar_tail + 1) % PEER_BUFFER_SIZE;
    peers[peer_id].lidar_count--;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

/* ========== IMU DATA OPERATIONS ========== */

bool multi_peer_push_imu(int peer_id, const imu_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active) {
        k_mutex_unlock(&peers[peer_id].mutex);
        LOG_ERR("Peer %d not active", peer_id);
        return false;
    }
    
    // Store data in circular buffer
    peers[peer_id].imu_data[peers[peer_id].imu_head] = *data;
    peers[peer_id].imu_head = (peers[peer_id].imu_head + 1) % PEER_BUFFER_SIZE;
    
    if (peers[peer_id].imu_count >= PEER_BUFFER_SIZE) {
        // Buffer full, drop oldest
        peers[peer_id].imu_tail = (peers[peer_id].imu_tail + 1) % PEER_BUFFER_SIZE;
        peers[peer_id].stats.dropped_messages++;
    } else {
        peers[peer_id].imu_count++;
    }
    
    peers[peer_id].imu_last_update = k_uptime_get_32();
    peers[peer_id].info.last_update_time = peers[peer_id].imu_last_update;
    
    // Update statistics
    peers[peer_id].stats.total_messages++;
    peers[peer_id].stats.imu_messages++;
    peers[peer_id].stats.last_message_time = peers[peer_id].imu_last_update;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    LOG_DBG("Peer %d IMU: yaw=%.2f°, count=%u/%d",
            peer_id, data->euler_yaw, peers[peer_id].imu_count, PEER_BUFFER_SIZE);
    
    return true;
}

bool multi_peer_push_imu_by_addr(const char *ipv6_address,
                                  const imu_sensor_data_entry_t *data)
{
    if (!ipv6_address || !data) {
        return false;
    }
    
    // Find or register peer
    int peer_id = multi_peer_find(ipv6_address);
    if (peer_id < 0) {
        peer_id = multi_peer_register(ipv6_address);
        if (peer_id < 0) {
            return false;
        }
    }
    
    return multi_peer_push_imu(peer_id, data);
}

bool multi_peer_get_latest_imu(int peer_id, imu_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].imu_count == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    // Get most recent entry (head - 1)
    int latest_index = (peers[peer_id].imu_head - 1 + PEER_BUFFER_SIZE) % PEER_BUFFER_SIZE;
    *data = peers[peer_id].imu_data[latest_index];
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

bool multi_peer_pop_imu(int peer_id, imu_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].imu_count == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    *data = peers[peer_id].imu_data[peers[peer_id].imu_tail];
    peers[peer_id].imu_tail = (peers[peer_id].imu_tail + 1) % PEER_BUFFER_SIZE;
    peers[peer_id].imu_count--;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

/* ========== QUERY FUNCTIONS ========== */

uint8_t multi_peer_get_lidar_count(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return 0;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    uint8_t count = peers[peer_id].lidar_count;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return count;
}

uint8_t multi_peer_get_imu_count(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return 0;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    uint8_t count = peers[peer_id].imu_count;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return count;
}

bool multi_peer_has_lidar_data(int peer_id)
{
    return multi_peer_get_lidar_count(peer_id) > 0;
}

bool multi_peer_has_imu_data(int peer_id)
{
    return multi_peer_get_imu_count(peer_id) > 0;
}

uint32_t multi_peer_get_age_ms(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return UINT32_MAX;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].info.last_update_time == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return UINT32_MAX;
    }
    
    uint32_t age = k_uptime_get_32() - peers[peer_id].info.last_update_time;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return age;
}

uint32_t multi_peer_get_lidar_age_ms(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return UINT32_MAX;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].lidar_last_update == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return UINT32_MAX;
    }
    
    uint32_t age = k_uptime_get_32() - peers[peer_id].lidar_last_update;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return age;
}

uint32_t multi_peer_get_imu_age_ms(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return UINT32_MAX;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || peers[peer_id].imu_last_update == 0) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return UINT32_MAX;
    }
    
    uint32_t age = k_uptime_get_32() - peers[peer_id].imu_last_update;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return age;
}

bool multi_peer_get_info(int peer_id, peer_info_t *info)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !info) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    *info = peers[peer_id].info;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

bool multi_peer_get_stats(int peer_id, peer_stats_t *stats)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !stats) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    *stats = peers[peer_id].stats;
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

int multi_peer_get_active_list(int *peer_ids, int max_peers)
{
    if (!peer_ids || max_peers <= 0) {
        return 0;
    }
    
    int count = 0;
    k_mutex_lock(&global_mutex, K_FOREVER);
    
    for (int i = 0; i < MAX_PEERS && count < max_peers; i++) {
        if (peers[i].info.active) {
            peer_ids[count++] = i;
        }
    }
    
    k_mutex_unlock(&global_mutex);
    
    return count;
}

int multi_peer_get_count(void)
{
    int count = 0;
    k_mutex_lock(&global_mutex, K_FOREVER);
    
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].info.active) {
            count++;
        }
    }
    
    k_mutex_unlock(&global_mutex);
    
    return count;
}

/* ========== UTILITY FUNCTIONS ========== */

void multi_peer_clear_peer(int peer_id)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS) {
        return;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    peers[peer_id].lidar_head = 0;
    peers[peer_id].lidar_tail = 0;
    peers[peer_id].lidar_count = 0;
    peers[peer_id].imu_head = 0;
    peers[peer_id].imu_tail = 0;
    peers[peer_id].imu_count = 0;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    LOG_INF("Cleared data for peer %d", peer_id);
}

void multi_peer_clear_all(void)
{
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].info.active) {
            multi_peer_clear_peer(i);
        }
    }
    
    LOG_INF("Cleared data for all peers");
}

bool multi_peer_iterate_lidar(int peer_id, int *index, lidar_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !index || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || *index >= peers[peer_id].lidar_count) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    int buffer_index = (peers[peer_id].lidar_tail + *index) % PEER_BUFFER_SIZE;
    *data = peers[peer_id].lidar_data[buffer_index];
    (*index)++;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

bool multi_peer_iterate_imu(int peer_id, int *index, imu_sensor_data_entry_t *data)
{
    if (peer_id < 0 || peer_id >= MAX_PEERS || !index || !data) {
        return false;
    }
    
    k_mutex_lock(&peers[peer_id].mutex, K_FOREVER);
    
    if (!peers[peer_id].info.active || *index >= peers[peer_id].imu_count) {
        k_mutex_unlock(&peers[peer_id].mutex);
        return false;
    }
    
    int buffer_index = (peers[peer_id].imu_tail + *index) % PEER_BUFFER_SIZE;
    *data = peers[peer_id].imu_data[buffer_index];
    (*index)++;
    
    k_mutex_unlock(&peers[peer_id].mutex);
    
    return true;
}

void multi_peer_print_status(void)
{
    LOG_INF("=== Multi-Peer Store Status ===");
    LOG_INF("Max peers: %d, Active peers: %d", MAX_PEERS, multi_peer_get_count());
    
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!peers[i].info.active) {
            continue;
        }
        
        k_mutex_lock(&peers[i].mutex, K_FOREVER);
        
        LOG_INF("Peer %d: %s", i, peers[i].info.address);
        LOG_INF("  LiDAR: %u/%d entries, last update: %u ms ago",
                peers[i].lidar_count, PEER_BUFFER_SIZE,
                k_uptime_get_32() - peers[i].lidar_last_update);
        LOG_INF("  IMU: %u/%d entries, last update: %u ms ago",
                peers[i].imu_count, PEER_BUFFER_SIZE,
                k_uptime_get_32() - peers[i].imu_last_update);
        LOG_INF("  Stats: total=%u, lidar=%u, imu=%u, dropped=%u",
                peers[i].stats.total_messages,
                peers[i].stats.lidar_messages,
                peers[i].stats.imu_messages,
                peers[i].stats.dropped_messages);
        
        k_mutex_unlock(&peers[i].mutex);
    }
}
