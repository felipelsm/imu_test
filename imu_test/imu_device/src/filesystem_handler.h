#ifndef FILESYSTEM_HANDLER_H
#define FILESYSTEM_HANDLER_H

#include <zephyr/fs/fs.h>
#include "sensor_data.h"

/* External variables */
extern struct fs_mount_t *mountpoint;
extern bool s_filesystem_mounted;

/* Initialize and mount LittleFS filesystem */
int filesystem_mount(void);

/* Save IMU sensor data to file (logging can be disabled) */
int filesystem_save_sensor_data(const imu_sensor_data_entry_t *data);

/* Enable/disable filesystem logging (disabled by default to prevent storage overflow) */
void filesystem_set_logging_enabled(bool enabled);

#endif /* FILESYSTEM_HANDLER_H */
