/* Distance Sensor Driver Implementation
 * 
 * Reads VL53L0X hardware and converts to generic sensor packet format
 */

#include "distance_sensor.h"
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(distance_sensor, LOG_LEVEL_INF);

/* Read the sensor and pack into our generic format */
int read_distance_sensor(const struct device *sensor_dev, sensor_packet *packet)
{
    if (!sensor_dev || !packet) {
        return -EINVAL;
    }
    
    /* Trigger sensor read */
    int ret = sensor_sample_fetch(sensor_dev);
    if (ret) {
        LOG_ERR("Sensor fetch failed: %d", ret);
        return ret;
    }
    
    /* Get distance value */
    struct sensor_value val;
    ret = sensor_channel_get(sensor_dev, SENSOR_CHAN_DISTANCE, &val);
    if (ret) {
        LOG_ERR("Sensor get failed: %d", ret);
        return ret;
    }
    
    /* Prepare our specific distance data */
    distance_data dist_data;
    dist_data.distance_mm = (uint16_t)(val.val1 * 1000 + val.val2 / 1000);
    dist_data.confidence = 95;  // VL53L0X doesn't provide confidence, assume high
    
    /* Pack into generic packet */
    packet->magic = SENSOR_MAGIC;
    packet->sensor_id = SENSOR_TYPE_DISTANCE;
    packet->timestamp = k_uptime_get_32();
    packet->data_len = sizeof(distance_data);
    
    /* Copy distance data into the generic data field */
    memcpy(packet->data, &dist_data, sizeof(distance_data));
    
    LOG_DBG("Distance sensor read: %u mm (confidence: %u%%)",
            dist_data.distance_mm, dist_data.confidence);
    
    return 0;
}

/* Unpack distance data from generic packet */
int unpack_distance_data(const sensor_packet *packet, distance_data *data)
{
    if (!packet || !data) {
        return -1;
    }
    
    /* Verify packet validity */
    if (!sensor_packet_is_valid(packet)) {
        LOG_ERR("Invalid sensor packet (magic: 0x%04X)", packet->magic);
        return -1;
    }
    
    /* Verify sensor type */
    if (packet->sensor_id != SENSOR_TYPE_DISTANCE) {
        LOG_ERR("Wrong sensor type: %d (expected %d)",
                packet->sensor_id, SENSOR_TYPE_DISTANCE);
        return -1;
    }
    
    /* Verify data size */
    if (packet->data_len != sizeof(distance_data)) {
        LOG_ERR("Wrong data size: %u (expected %u)",
                packet->data_len, sizeof(distance_data));
        return -1;
    }
    
    /* Extract the distance data */
    memcpy(data, packet->data, sizeof(distance_data));
    
    return 0;
}
