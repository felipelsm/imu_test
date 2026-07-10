/**
 * @file filesystem.h
 * @brief LittleFS filesystem operations for sensor data storage
 * 
 * Provides functions to mount/unmount LittleFS and store sensor data to files.
 */

#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/**
 * @brief Initialize and mount the LittleFS filesystem
 * 
 * @return 0 on success, negative error code on failure
 */
int filesystem_init(void);

/**
 * @brief Unmount the filesystem
 * 
 * @return 0 on success, negative error code on failure
 */
int filesystem_deinit(void);

/**
 * @brief Check if filesystem is mounted
 * 
 * @return true if mounted, false otherwise
 */
bool filesystem_is_mounted(void);

/**
 * @brief Write sensor data to a file
 * 
 * @param filename Path to file (relative to mount point)
 * @param data Data to write
 * @param len Length of data
 * @return Number of bytes written, or negative error code
 */
int filesystem_write(const char *filename, const void *data, size_t len);

/**
 * @brief Append sensor data to a file
 * 
 * @param filename Path to file (relative to mount point)
 * @param data Data to append
 * @param len Length of data
 * @return Number of bytes written, or negative error code
 */
int filesystem_append(const char *filename, const void *data, size_t len);

/**
 * @brief Read data from a file
 * 
 * @param filename Path to file (relative to mount point)
 * @param buffer Buffer to store read data
 * @param len Maximum bytes to read
 * @return Number of bytes read, or negative error code
 */
int filesystem_read(const char *filename, void *buffer, size_t len);

/**
 * @brief Delete a file
 * 
 * @param filename Path to file (relative to mount point)
 * @return 0 on success, negative error code on failure
 */
int filesystem_delete(const char *filename);

/**
 * @brief Check if a file exists
 * 
 * @param filename Path to file (relative to mount point)
 * @return true if file exists, false otherwise
 */
bool filesystem_exists(const char *filename);

/**
 * @brief Get file size
 * 
 * @param filename Path to file (relative to mount point)
 * @return File size in bytes, or negative error code
 */
int filesystem_get_size(const char *filename);

#endif /* FILESYSTEM_H */
