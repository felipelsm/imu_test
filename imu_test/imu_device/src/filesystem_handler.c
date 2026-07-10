/*
 * Filesystem Handler Module
 * Handles LittleFS mounting and file operations for sensor data storage
 */

#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include "filesystem_handler.h"
#include "sensor_data.h"

LOG_MODULE_REGISTER(filesystem_handler, LOG_LEVEL_INF);

#define MAX_PATH_LEN 128

/* Global filesystem state */
bool s_filesystem_mounted = false;

/* ========== LITTLEFS SETUP ========== */
#ifdef CONFIG_FILE_SYSTEM_LITTLEFS

#define STORAGE_PARTITION storage_partition
#define STORAGE_PARTITION_ID FIXED_PARTITION_ID(STORAGE_PARTITION)

FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(storage);
static struct fs_mount_t lfs_storage_mnt = {
    .type = FS_LITTLEFS,
    .fs_data = &storage,
    .storage_dev = (void *)STORAGE_PARTITION_ID,
    .mnt_point = "/lfs",
};

struct fs_mount_t *mountpoint = &lfs_storage_mnt;

int filesystem_mount(void)
{
    int rc;
    struct fs_statvfs stats;
    rc = fs_statvfs(mountpoint->mnt_point, &stats);
    if (rc == 0) {
        LOG_INF("Filesystem already mounted");
        s_filesystem_mounted = true;
        return 0;
    }

    #ifdef CONFIG_APP_WIPE_STORAGE
    const struct flash_area *pfa;
    rc = flash_area_open(STORAGE_PARTITION_ID, &pfa);
    if (rc == 0) {
        LOG_INF("Wiping storage area...");
        flash_area_erase(pfa, 0, pfa->fa_size);
        flash_area_close(pfa);
    }
    #endif

    rc = fs_mount(mountpoint);
    if (rc < 0) {
        LOG_ERR("Failed to mount filesystem: %d", rc);
        s_filesystem_mounted = false;
    } else {
        LOG_INF("Filesystem mounted at %s", mountpoint->mnt_point);
        s_filesystem_mounted = true;
    }
    
    return rc;
}

#else
/* CONFIG_FILE_SYSTEM_LITTLEFS not defined */
int filesystem_mount(void) 
{ 
    s_filesystem_mounted = false;
    return -ENOTSUP; 
}
struct fs_mount_t *mountpoint = NULL;
#endif

/* ========== FILE SYSTEM FUNCTIONS ========== */

/* Filesystem logging control - DISABLED to prevent storage overflow */
static bool s_filesystem_logging_enabled = false;
static uint32_t s_log_skip_count = 0;

int filesystem_save_sensor_data(const imu_sensor_data_entry_t *data)
{
    /* Skip filesystem logging to prevent storage overflow - data is kept in circular buffer for clients */
    if (!s_filesystem_logging_enabled) {
        s_log_skip_count++;
        if (s_log_skip_count % 1000 == 0) {
            LOG_INF("Filesystem logging disabled - skipped %u writes (data in buffer for clients)", s_log_skip_count);
        }
        return 0;  // Return success but don't actually write
    }

    if (!s_filesystem_mounted) {
        return -ENODEV;
    }

    struct fs_file_t file;
    char filepath[MAX_PATH_LEN];
    char buffer[256];
    int rc;

    fs_file_t_init(&file);
    snprintf(filepath, sizeof(filepath), "%s/imu_log.csv", mountpoint->mnt_point);
    
    rc = fs_open(&file, filepath, FS_O_CREATE | FS_O_APPEND | FS_O_WRITE);
    if (rc < 0) {
        LOG_ERR("Failed to open IMU log: %d", rc);
        return rc;
    }

    snprintf(buffer, sizeof(buffer), "%u,%.6f,%.6f,%.6f,%.6f,%.2f,%.2f,%.2f,%u,%d\n", 
             data->timestamp, 
             data->quaternion_r, data->quaternion_i, data->quaternion_j, data->quaternion_k,
             data->euler_yaw, data->euler_pitch, data->euler_roll,
             data->status, data->valid);
    
    rc = fs_write(&file, buffer, strlen(buffer));
    if (rc > 0) {
        LOG_DBG("Saved IMU data to file: yaw=%.2f°", data->euler_yaw);
    }
    
    fs_close(&file);
    return rc;
}

/* Enable/disable filesystem logging */
void filesystem_set_logging_enabled(bool enabled)
{
    s_filesystem_logging_enabled = enabled;
    LOG_INF("Filesystem logging %s", enabled ? "ENABLED" : "DISABLED");
}
