/* Peer Sensor Data Store Implementation
 * Thread-safe circular buffer storage for peer sensor data
 * Follows the same pattern as main sensor_buffer_t
 */

#include "peer_data_store.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(peer_data_store, LOG_LEVEL_DBG);

/* Circular buffer for peer LiDAR data (used by IMU device) */
typedef struct {
    lidar_sensor_data_entry_t data[PEER_LIDAR_BUFFER_SIZE];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    uint32_t last_update_time;
    struct k_mutex mutex;
} peer_lidar_buffer_t;

/* Circular buffer for peer IMU data (used by LiDAR device) */
typedef struct {
    imu_sensor_data_entry_t data[PEER_IMU_BUFFER_SIZE];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    uint32_t last_update_time;
    struct k_mutex mutex;
} peer_imu_buffer_t;

static peer_lidar_buffer_t peer_lidar_buffer;
static peer_imu_buffer_t peer_imu_buffer;

/* Initialize peer data store */
void peer_data_store_init(void)
{
    k_mutex_init(&peer_lidar_buffer.mutex);
    k_mutex_init(&peer_imu_buffer.mutex);
    
    peer_lidar_buffer.head = 0;
    peer_lidar_buffer.tail = 0;
    peer_lidar_buffer.count = 0;
    peer_lidar_buffer.last_update_time = 0;
    
    peer_imu_buffer.head = 0;
    peer_imu_buffer.tail = 0;
    peer_imu_buffer.count = 0;
    peer_imu_buffer.last_update_time = 0;
    
    LOG_INF("Peer data store initialized (LiDAR buffer: %d, IMU buffer: %d)",
            PEER_LIDAR_BUFFER_SIZE, PEER_IMU_BUFFER_SIZE);
}

/* Push LiDAR data into circular buffer */
bool peer_data_store_push_lidar(const lidar_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null LiDAR data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    
    peer_lidar_buffer.data[peer_lidar_buffer.head] = *data;
    peer_lidar_buffer.head = (peer_lidar_buffer.head + 1) % PEER_LIDAR_BUFFER_SIZE;
    
    if (peer_lidar_buffer.count >= PEER_LIDAR_BUFFER_SIZE) {
        // Buffer full, drop oldest
        peer_lidar_buffer.tail = (peer_lidar_buffer.tail + 1) % PEER_LIDAR_BUFFER_SIZE;
    } else {
        peer_lidar_buffer.count++;
    }
    
    peer_lidar_buffer.last_update_time = k_uptime_get_32();
    
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    LOG_DBG("Pushed peer LiDAR: distance=%u mm, count=%u/%d", 
            data->distance_mm, peer_lidar_buffer.count, PEER_LIDAR_BUFFER_SIZE);
    
    return true;
}

/* Pop oldest LiDAR data from buffer */
bool peer_data_store_pop_lidar(lidar_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null output data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    
    if (peer_lidar_buffer.count == 0) {
        k_mutex_unlock(&peer_lidar_buffer.mutex);
        return false;
    }
    
    *data = peer_lidar_buffer.data[peer_lidar_buffer.tail];
    peer_lidar_buffer.tail = (peer_lidar_buffer.tail + 1) % PEER_LIDAR_BUFFER_SIZE;
    peer_lidar_buffer.count--;
    
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    return true;
}

/* Get LiDAR buffer count */
uint8_t peer_data_store_get_lidar_count(void)
{
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    uint8_t count = peer_lidar_buffer.count;
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    return count;
}

/* Push IMU data into circular buffer */
bool peer_data_store_push_imu(const imu_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null IMU data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    
    peer_imu_buffer.data[peer_imu_buffer.head] = *data;
    peer_imu_buffer.head = (peer_imu_buffer.head + 1) % PEER_IMU_BUFFER_SIZE;
    
    if (peer_imu_buffer.count >= PEER_IMU_BUFFER_SIZE) {
        // Buffer full, drop oldest
        peer_imu_buffer.tail = (peer_imu_buffer.tail + 1) % PEER_IMU_BUFFER_SIZE;
    } else {
        peer_imu_buffer.count++;
    }
    
    peer_imu_buffer.last_update_time = k_uptime_get_32();
    
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    LOG_DBG("Pushed peer IMU: yaw=%.2f°, count=%u/%d", 
            data->euler_yaw, peer_imu_buffer.count, PEER_IMU_BUFFER_SIZE);
    
    return true;
}

/* Pop oldest IMU data from buffer */
bool peer_data_store_pop_imu(imu_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null output data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    
    if (peer_imu_buffer.count == 0) {
        k_mutex_unlock(&peer_imu_buffer.mutex);
        return false;
    }
    
    *data = peer_imu_buffer.data[peer_imu_buffer.tail];
    peer_imu_buffer.tail = (peer_imu_buffer.tail + 1) % PEER_IMU_BUFFER_SIZE;
    peer_imu_buffer.count--;
    
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    return true;
}

/* Get IMU buffer count */
uint8_t peer_data_store_get_imu_count(void)
{
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    uint8_t count = peer_imu_buffer.count;
    k_mutex_unlock(&peer_imu_buffer.mutex);
    return count;
}

/* Get latest LiDAR data without removing */
bool peer_data_store_get_latest_lidar(lidar_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null output data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    
    if (peer_lidar_buffer.count == 0) {
        k_mutex_unlock(&peer_lidar_buffer.mutex);
        return false;
    }
    
    // Get most recent entry (one before head)
    uint8_t latest_idx = (peer_lidar_buffer.head == 0) ? 
                         (PEER_LIDAR_BUFFER_SIZE - 1) : 
                         (peer_lidar_buffer.head - 1);
    *data = peer_lidar_buffer.data[latest_idx];
    
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    return true;
}

/* Get latest IMU data without removing */
bool peer_data_store_get_latest_imu(imu_sensor_data_entry_t *data)
{
    if (!data) {
        LOG_ERR("Null output data pointer");
        return false;
    }
    
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    
    if (peer_imu_buffer.count == 0) {
        k_mutex_unlock(&peer_imu_buffer.mutex);
        return false;
    }
    
    // Get most recent entry (one before head)
    uint8_t latest_idx = (peer_imu_buffer.head == 0) ? 
                         (PEER_IMU_BUFFER_SIZE - 1) : 
                         (peer_imu_buffer.head - 1);
    *data = peer_imu_buffer.data[latest_idx];
    
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    return true;
}

/* Check if LiDAR data is available */
bool peer_data_store_has_lidar_data(void)
{
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    bool has_data = (peer_lidar_buffer.count > 0);
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    return has_data;
}

/* Check if IMU data is available */
bool peer_data_store_has_imu_data(void)
{
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    bool has_data = (peer_imu_buffer.count > 0);
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    return has_data;
}

/* Get age of LiDAR data */
uint32_t peer_data_store_get_lidar_age_ms(void)
{
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    
    if (peer_lidar_buffer.count == 0 || peer_lidar_buffer.last_update_time == 0) {
        k_mutex_unlock(&peer_lidar_buffer.mutex);
        return UINT32_MAX;
    }
    
    uint32_t age = k_uptime_get_32() - peer_lidar_buffer.last_update_time;
    
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    return age;
}

/* Get age of IMU data */
uint32_t peer_data_store_get_imu_age_ms(void)
{
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    
    if (peer_imu_buffer.count == 0 || peer_imu_buffer.last_update_time == 0) {
        k_mutex_unlock(&peer_imu_buffer.mutex);
        return UINT32_MAX;
    }
    
    uint32_t age = k_uptime_get_32() - peer_imu_buffer.last_update_time;
    
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    return age;
}

/* Clear all peer data */
void peer_data_store_clear(void)
{
    k_mutex_lock(&peer_lidar_buffer.mutex, K_FOREVER);
    peer_lidar_buffer.head = 0;
    peer_lidar_buffer.tail = 0;
    peer_lidar_buffer.count = 0;
    k_mutex_unlock(&peer_lidar_buffer.mutex);
    
    k_mutex_lock(&peer_imu_buffer.mutex, K_FOREVER);
    peer_imu_buffer.head = 0;
    peer_imu_buffer.tail = 0;
    peer_imu_buffer.count = 0;
    k_mutex_unlock(&peer_imu_buffer.mutex);
    
    LOG_INF("Peer data buffers cleared");
}
