/**
 * @file filesystem.c
 * @brief LittleFS filesystem operations implementation
 */

#include "filesystem.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/storage/flash_map.h>

LOG_MODULE_REGISTER(filesystem, LOG_LEVEL_INF);

/* LittleFS configuration */
FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(storage);
static struct fs_mount_t lfs_storage_mnt = {
	.type = FS_LITTLEFS,
	.fs_data = &storage,
	.storage_dev = (void *)FIXED_PARTITION_ID(storage_partition),
	.mnt_point = "/lfs",
};

/* Filesystem state */
static bool fs_mounted = false;

int filesystem_init(void)
{
	int ret;

	if (fs_mounted) {
		LOG_WRN("Filesystem already mounted");
		return 0;
	}

	/* Mount the filesystem */
	ret = fs_mount(&lfs_storage_mnt);
	if (ret < 0) {
		LOG_ERR("Failed to mount filesystem: %d", ret);
		return ret;
	}

	fs_mounted = true;
	LOG_INF("LittleFS mounted at %s", lfs_storage_mnt.mnt_point);

	return 0;
}

int filesystem_deinit(void)
{
	int ret;

	if (!fs_mounted) {
		LOG_WRN("Filesystem not mounted");
		return 0;
	}

	ret = fs_unmount(&lfs_storage_mnt);
	if (ret < 0) {
		LOG_ERR("Failed to unmount filesystem: %d", ret);
		return ret;
	}

	fs_mounted = false;
	LOG_INF("Filesystem unmounted");

	return 0;
}

bool filesystem_is_mounted(void)
{
	return fs_mounted;
}

int filesystem_write(const char *filename, const void *data, size_t len)
{
	struct fs_file_t file;
	char path[64];
	int ret;

	if (!fs_mounted) {
		LOG_ERR("Filesystem not mounted");
		return -ENODEV;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Initialize file structure */
	fs_file_t_init(&file);

	/* Open file for writing (create if doesn't exist, truncate if exists) */
	ret = fs_open(&file, path, FS_O_CREATE | FS_O_WRITE);
	if (ret < 0) {
		LOG_ERR("Failed to open %s: %d", path, ret);
		return ret;
	}

	/* Write data */
	ret = fs_write(&file, data, len);
	if (ret < 0) {
		LOG_ERR("Failed to write to %s: %d", path, ret);
		fs_close(&file);
		return ret;
	}

	/* Close file */
	fs_close(&file);

	LOG_DBG("Wrote %d bytes to %s", ret, path);
	return ret;
}

int filesystem_append(const char *filename, const void *data, size_t len)
{
	struct fs_file_t file;
	char path[64];
	int ret;

	if (!fs_mounted) {
		LOG_ERR("Filesystem not mounted");
		return -ENODEV;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Initialize file structure */
	fs_file_t_init(&file);

	/* Open file for appending (create if doesn't exist) */
	ret = fs_open(&file, path, FS_O_CREATE | FS_O_WRITE | FS_O_APPEND);
	if (ret < 0) {
		LOG_ERR("Failed to open %s for append: %d", path, ret);
		return ret;
	}

	/* Write data */
	ret = fs_write(&file, data, len);
	if (ret < 0) {
		LOG_ERR("Failed to append to %s: %d", path, ret);
		fs_close(&file);
		return ret;
	}

	/* Close file */
	fs_close(&file);

	LOG_DBG("Appended %d bytes to %s", ret, path);
	return ret;
}

int filesystem_read(const char *filename, void *buffer, size_t len)
{
	struct fs_file_t file;
	char path[64];
	int ret;

	if (!fs_mounted) {
		LOG_ERR("Filesystem not mounted");
		return -ENODEV;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Initialize file structure */
	fs_file_t_init(&file);

	/* Open file for reading */
	ret = fs_open(&file, path, FS_O_READ);
	if (ret < 0) {
		LOG_ERR("Failed to open %s for read: %d", path, ret);
		return ret;
	}

	/* Read data */
	ret = fs_read(&file, buffer, len);
	if (ret < 0) {
		LOG_ERR("Failed to read from %s: %d", path, ret);
		fs_close(&file);
		return ret;
	}

	/* Close file */
	fs_close(&file);

	LOG_DBG("Read %d bytes from %s", ret, path);
	return ret;
}

int filesystem_delete(const char *filename)
{
	char path[64];
	int ret;

	if (!fs_mounted) {
		LOG_ERR("Filesystem not mounted");
		return -ENODEV;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Delete file */
	ret = fs_unlink(path);
	if (ret < 0) {
		LOG_ERR("Failed to delete %s: %d", path, ret);
		return ret;
	}

	LOG_INF("Deleted %s", path);
	return 0;
}

bool filesystem_exists(const char *filename)
{
	struct fs_dirent entry;
	char path[64];
	int ret;

	if (!fs_mounted) {
		return false;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Check if file exists */
	ret = fs_stat(path, &entry);
	return (ret == 0);
}

int filesystem_get_size(const char *filename)
{
	struct fs_dirent entry;
	char path[64];
	int ret;

	if (!fs_mounted) {
		LOG_ERR("Filesystem not mounted");
		return -ENODEV;
	}

	/* Build full path */
	snprintf(path, sizeof(path), "%s/%s", lfs_storage_mnt.mnt_point, filename);

	/* Get file stats */
	ret = fs_stat(path, &entry);
	if (ret < 0) {
		LOG_ERR("Failed to stat %s: %d", path, ret);
		return ret;
	}

	return entry.size;
}
