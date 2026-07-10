/* Distance Sensor Driver
 * 
 * VL53L0X distance sensor implementation using the generic sensor packet format
 * This driver reads the VL53L0X hardware and packages data into sensor_packet
 */

#ifndef DISTANCE_SENSOR_H
#define DISTANCE_SENSOR_H

#include "sensor_common.h"
#include <zephyr/device.h>

/* Distance sensor's specific data format
 * This is what gets packed into sensor_packet.data[]
 */
typedef struct __attribute__((packed)) {
    uint16_t distance_mm;    // Distance in millimeters
    uint8_t  confidence;     // Confidence level 0-100%
} distance_data;

/* Read the distance sensor and pack into generic sensor packet
 * 
 * @param sensor_dev VL53L0X device (must be ready)
 * @param packet Output sensor packet to fill
 * @return 0 on success, negative error code on failure
 */
int read_distance_sensor(const struct device *sensor_dev, sensor_packet *packet);

/* Unpack distance data from a generic sensor packet
 * Use this on the client side to extract distance information
 * 
 * @param packet Input sensor packet
 * @param data Output distance data structure
 * @return 0 on success, -1 if packet is invalid or wrong sensor type
 */
int unpack_distance_data(const sensor_packet *packet, distance_data *data);

#endif /* DISTANCE_SENSOR_H */
