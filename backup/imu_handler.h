#ifndef IMU_HANDLER_H
#define IMU_HANDLER_H

#include <sh2.h>
#include <sh2_SensorValue.h>
#include <stdbool.h>
#include <stdint.h>

/* Initialize BNO08x IMU sensor */
bool imu_init(sh2_ProductIds_t *prodIds);

/* Enable a specific sensor report with given interval */
bool imu_enable_report(sh2_SensorId_t sensorId, uint32_t interval_us);

/* Get sensor event (non-blocking, returns false if no new data) */
bool imu_get_sensor_event(sh2_SensorValue_t *value);

/* Quaternion to Euler angle conversions */
float imu_quaternion_to_yaw(float r, float i, float j, float k);
float imu_quaternion_to_pitch(float r, float i, float j, float k);
float imu_quaternion_to_roll(float r, float i, float j, float k);
void imu_quaternion_to_ypr(float r, float i, float j, float k, 
                           float *pYaw, float *pPitch, float *pRoll);

/* Calculate angular difference between two quaternions (returns radians) */
float imu_delta_quaternion(float r1, float i1, float j1, float k1,
                           float r2, float i2, float j2, float k2);

#endif /* IMU_HANDLER_H */
