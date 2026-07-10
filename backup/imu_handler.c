/*
 * IMU Handler Module
 * Handles BNO08x IMU sensor initialization, I2C communication, and data processing
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/devicetree.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include <sh2.h>
#include <sh2_err.h>
#include <sh2_hal.h>
#include <sh2_SensorValue.h>
#include <sh2_util.h>
#include <shtp.h>

#include "imu_handler.h"

LOG_MODULE_REGISTER(imu_handler, LOG_LEVEL_INF);

/* ========== I2C CONFIGURATION ========== */
#define I2C_MAX_BUFFER_SIZE 256

static const struct i2c_dt_spec i2c_spec = I2C_DT_SPEC_GET(DT_NODELABEL(bno086));

/* ========== IMU STATE VARIABLES ========== */
static sh2_SensorValue_t *_sensor_value = NULL;
static bool _reset_occurred = false;

/* ========== I2C HAL FUNCTIONS ========== */

static int i2chal_open(sh2_Hal_t *self)
{
    static uint8_t softreset_pkt[] = {5, 0, 1, 0, 1};
    bool success = false;
    
    if (!i2c_is_ready_dt(&i2c_spec)) {
        return -1;
    }

    for (uint8_t attempts = 0; attempts < 5; attempts++) {
        int ret = i2c_write_dt(&i2c_spec, softreset_pkt, 5);
        if (!ret) {
            success = true;
            break;
        }
    }

    if (!success) {
        return -1;
    }
    
    k_sleep(K_MSEC(300));
    return 0;
}

static void i2chal_close(sh2_Hal_t *self) 
{
    // Nothing to do, as Zephyr handles I2C cleanup automatically
    LOG_DBG("IMU I2C HAL closed");
}

static int i2chal_read(sh2_Hal_t *self, uint8_t *pBuffer, unsigned len, uint32_t *t_us) 
{
    uint8_t header[4];
    if (i2c_read_dt(&i2c_spec, header, 4)) {
        return 0;
    }

    // Determine amount to read
    uint16_t packet_size = (uint16_t)header[0] | (uint16_t)header[1] << 8;
    // Unset the "continue" bit
    packet_size &= ~0x8000;

    if (packet_size > len) {
        // packet wouldn't fit in our buffer
        return 0;
    }
    
    // the number of non-header bytes to read
    uint16_t cargo_remaining = packet_size;
    static uint8_t i2c_buffer[I2C_MAX_BUFFER_SIZE];
    uint16_t read_size;
    uint16_t cargo_read_amount = 0;
    bool first_read = true;

    while (cargo_remaining > 0) {
        if (first_read) {
            read_size = MIN(I2C_MAX_BUFFER_SIZE, (size_t)cargo_remaining);
        } else {
            read_size = MIN(I2C_MAX_BUFFER_SIZE, (size_t)cargo_remaining + 4);
        }

        if (i2c_read_dt(&i2c_spec, i2c_buffer, read_size)) {
            return 0;
        }

        if (first_read) {
            // The first time we're saving the "original" header, so include it in the
            // cargo count
            cargo_read_amount = read_size;
            memcpy(pBuffer, i2c_buffer, cargo_read_amount);
            first_read = false;
        } else {
            cargo_read_amount = read_size - 4;
            memcpy(pBuffer, i2c_buffer + 4, cargo_read_amount);
        }
        // advance our pointer by the amount of cargo read
        pBuffer += cargo_read_amount;
        // mark the cargo as received
        cargo_remaining -= cargo_read_amount;
    }
    return packet_size;
}

static int i2chal_write(sh2_Hal_t *self, uint8_t *pBuffer, unsigned len) 
{
    uint16_t write_size = MIN(I2C_MAX_BUFFER_SIZE, len);
    if (i2c_write_dt(&i2c_spec, pBuffer, write_size)) {
        return 0;
    }
    return write_size;
}

static uint32_t hal_getTimeUs(sh2_Hal_t *self) 
{
    int64_t t = k_uptime_get() * 1000;
    return (uint32_t)t;
}

/* HAL structure for SH2 library */
static sh2_Hal_t _HAL = {
    .open = i2chal_open,
    .close = i2chal_close,
    .read = i2chal_read,
    .write = i2chal_write,
    .getTimeUs = hal_getTimeUs
};

/* ========== SH2 CALLBACKS ========== */

static void hal_callback(void *cookie, sh2_AsyncEvent_t *pEvent) 
{
    if (pEvent->eventId == SH2_RESET) {
        _reset_occurred = true;
        LOG_INF("IMU reset detected");
    }
}

static void sensorHandler(void *cookie, sh2_SensorEvent_t *event) 
{
    int rc = sh2_decodeSensorEvent(_sensor_value, event);
    if (rc != SH2_OK) {
        _sensor_value->timestamp = 0;
        return;
    }
}

/* ========== QUATERNION UTILITY FUNCTIONS ========== */

float imu_quaternion_to_yaw(float r, float i, float j, float k) 
{
    return atan2f(2.0f * (r * k + i * j), 1.0f - 2.0f * (j * j + k * k));
}

float imu_quaternion_to_pitch(float r, float i, float j, float k) 
{
    float sinp = 2.0f * (r * j - k * i);
    if (fabsf(sinp) >= 1.0f) {
        return copysignf(M_PI / 2.0f, sinp);
    }
    return asinf(sinp);
}

float imu_quaternion_to_roll(float r, float i, float j, float k) 
{
    return atan2f(2.0f * (r * i + j * k), 1.0f - 2.0f * (i * i + j * j));
}

void imu_quaternion_to_ypr(float r, float i, float j, float k, 
                           float *pYaw, float *pPitch, float *pRoll)
{
    if (pYaw) *pYaw = imu_quaternion_to_yaw(r, i, j, k);
    if (pPitch) *pPitch = imu_quaternion_to_pitch(r, i, j, k);
    if (pRoll) *pRoll = imu_quaternion_to_roll(r, i, j, k);
}

float imu_delta_quaternion(float r1, float i1, float j1, float k1,
                           float r2, float i2, float j2, float k2)
{
    float dot = r1*r2 + i1*i2 + j1*j2 + k1*k2;
    if (dot > 1.0f) dot = 1.0f;
    if (dot < -1.0f) dot = -1.0f;
    return 2.0f * acosf(fabsf(dot));
}

/* ========== PUBLIC API FUNCTIONS ========== */

bool imu_init(sh2_ProductIds_t *prodIds) 
{
    LOG_INF("Initializing BNO08x IMU...");
    
    int status = sh2_open(&_HAL, hal_callback, NULL);
    if (status != SH2_OK) {
        LOG_ERR("sh2_open failed: %d", status);
        return false;
    }

    if (prodIds != NULL) {
        memset(prodIds, 0, sizeof(sh2_ProductIds_t));
        status = sh2_getProdIds(prodIds);
        if (status != SH2_OK) {
            LOG_ERR("sh2_getProdIds failed: %d", status);
            return false;
        }
        
        // Log product information for diagnostics
        if (prodIds->numEntries > 0) {
            LOG_INF("BNO08x Product Info:");
            LOG_INF("  Reset Cause: 0x%02x", prodIds->entry[0].resetCause);
            LOG_INF("  SW Version: %u.%u.%u", 
                    prodIds->entry[0].swVersionMajor,
                    prodIds->entry[0].swVersionMinor,
                    prodIds->entry[0].swVersionPatch);
            LOG_INF("  SW Part Number: 0x%08x", prodIds->entry[0].swPartNumber);
            LOG_INF("  SW Build: %u", prodIds->entry[0].swBuildNumber);
        }
    }
    
    sh2_setSensorCallback(sensorHandler, NULL);
    LOG_INF("BNO08x IMU initialized successfully");
    LOG_INF("Sensor callback registered at address: %p", (void*)sensorHandler);
    return true;
}

bool imu_enable_report(sh2_SensorId_t sensorId, uint32_t interval_us) 
{
    static sh2_SensorConfig_t config;
    
    LOG_INF("Configuring sensor %d with interval %u us", sensorId, interval_us);
    
    config.changeSensitivityEnabled = false;
    config.wakeupEnabled = false;
    config.changeSensitivityRelative = false;
    config.alwaysOnEnabled = false;
    config.changeSensitivity = 0;
    config.batchInterval_us = 0;
    config.sensorSpecific = 0;
    config.reportInterval_us = interval_us;
    
    int status = sh2_setSensorConfig(sensorId, &config);
    LOG_INF("sh2_setSensorConfig returned: %d (SH2_OK=%d)", status, SH2_OK);
    
    if (status == SH2_OK) {
        LOG_INF("Enabled sensor %d with interval %u us", sensorId, interval_us);
        
        // Service the sensor aggressively to ensure config takes effect
        // The sensor needs time to process the command and start generating reports
        LOG_INF("Servicing sensor to process configuration...");
        sh2_SensorValue_t tempValue;
        int events_received = 0;
        
        // Service for up to 1 second (100 iterations * 10ms)
        for (int i = 0; i < 100; i++) {
            _sensor_value = &tempValue;
            tempValue.timestamp = 0;
            sh2_service();
            
            // Check if we got an event
            if (tempValue.timestamp != 0) {
                events_received++;
                LOG_INF("Received event %d during config (timestamp=%llu, sensorId=%u)", 
                        events_received, tempValue.timestamp, tempValue.sensorId);
            }
            
            k_sleep(K_MSEC(10));
            
            // If we've received a few events, configuration is working
            if (events_received >= 3) {
                LOG_INF("Configuration successful - received %d events", events_received);
                break;
            }
        }
        
        if (events_received == 0) {
            LOG_WRN("No events received after configuration - sensor may not be working properly");
        } else {
            LOG_INF("Configuration servicing complete - received %d events", events_received);
        }
        
        return true;
    } else {
        LOG_ERR("Failed to enable sensor %d: %d", sensorId, status);
        return false;
    }
}

bool imu_get_sensor_event(sh2_SensorValue_t *value) 
{
    if (!value) {
        return false;
    }
    
    _sensor_value = value;
    value->timestamp = 0;
    
    // Service the sensor multiple times to ensure FIFO is drained
    // BNO08x may need several service calls to process all pending data
    for (int i = 0; i < 5; i++) {
        sh2_service();
        if (value->timestamp != 0) {
            // Got valid data, stop servicing
            break;
        }
    }
    
    if (value->timestamp == 0 && value->sensorId != SH2_GYRO_INTEGRATED_RV) {
        // no new events
        return false;
    }
    
    return true;
}
