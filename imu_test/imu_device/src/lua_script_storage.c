/**
 * @file lua_script_storage.c
 * @brief Persistent Lua script storage implementation
 */

#include "lua_script_storage.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/fs/fs.h>
#include <string.h>
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"

LOG_MODULE_REGISTER(lua_storage, LOG_LEVEL_INF);

#define SCRIPT_DIR "/lfs/scripts"
#define STARTUP_SCRIPT "startup"

extern lua_State *lua_state;
extern bool s_filesystem_mounted;

/**
 * Ensure scripts directory exists
 */
static int ensure_script_dir(void)
{
    struct fs_dirent entry;
    int rc = fs_stat(SCRIPT_DIR, &entry);
    
    if (rc == -ENOENT) {
        // Directory doesn't exist, create it
        rc = fs_mkdir(SCRIPT_DIR);
        if (rc < 0) {
            LOG_ERR("Failed to create scripts directory: %d", rc);
            return rc;
        }
        LOG_INF("Created scripts directory");
    }
    
    return 0;
}

/**
 * Build full path for script file
 */
static void build_script_path(const char *name, char *path, size_t path_len)
{
    snprintf(path, path_len, "%s/%s.lua", SCRIPT_DIR, name);
}

int lua_script_save(const char *name, const char *script_content)
{
    if (!s_filesystem_mounted) {
        LOG_ERR("Filesystem not mounted");
        return -ENODEV;
    }
    
    if (!name || !script_content) {
        return -EINVAL;
    }
    
    // Ensure directory exists
    int rc = ensure_script_dir();
    if (rc < 0) {
        return rc;
    }
    
    // Build file path
    char filepath[128];
    build_script_path(name, filepath, sizeof(filepath));
    
    // Open file for writing
    struct fs_file_t file;
    fs_file_t_init(&file);
    
    rc = fs_open(&file, filepath, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
    if (rc < 0) {
        LOG_ERR("Failed to open script file for writing: %d", rc);
        return rc;
    }
    
    // Write script content
    size_t script_len = strlen(script_content);
    ssize_t written = fs_write(&file, script_content, script_len);
    fs_close(&file);
    
    if (written != script_len) {
        LOG_ERR("Failed to write complete script: wrote %d of %d bytes", written, script_len);
        return -EIO;
    }
    
    LOG_INF("Saved Lua script '%s' (%d bytes)", name, script_len);
    return 0;
}

int lua_script_execute(const char *name)
{
    if (!s_filesystem_mounted) {
        LOG_ERR("Filesystem not mounted");
        return -ENODEV;
    }
    
    if (!lua_state) {
        LOG_ERR("Lua not initialized");
        return -ENODEV;
    }
    
    if (!name) {
        return -EINVAL;
    }
    
    // Build file path
    char filepath[128];
    build_script_path(name, filepath, sizeof(filepath));
    
    // Check if file exists
    struct fs_dirent entry;
    int rc = fs_stat(filepath, &entry);
    if (rc < 0) {
        LOG_ERR("Script '%s' not found", name);
        return -ENOENT;
    }
    
    // Open and read script
    struct fs_file_t file;
    fs_file_t_init(&file);
    
    rc = fs_open(&file, filepath, FS_O_READ);
    if (rc < 0) {
        LOG_ERR("Failed to open script file: %d", rc);
        return rc;
    }
    
    // Read script content
    static char script_buffer[MAX_SCRIPT_SIZE];
    ssize_t bytes_read = fs_read(&file, script_buffer, sizeof(script_buffer) - 1);
    fs_close(&file);
    
    if (bytes_read < 0) {
        LOG_ERR("Failed to read script: %d", bytes_read);
        return bytes_read;
    }
    
    script_buffer[bytes_read] = '\0';
    
    LOG_INF("Executing Lua script '%s' (%d bytes)", name, bytes_read);
    
    // Execute script
    int result = luaL_dostring(lua_state, script_buffer);
    if (result != LUA_OK) {
        const char *error = lua_tostring(lua_state, -1);
        LOG_ERR("Lua script '%s' execution failed: %s", name, error ? error : "unknown");
        lua_pop(lua_state, 1);
        return -EIO;
    }
    
    LOG_INF("Script '%s' executed successfully", name);
    return 0;
}

int lua_script_list(char *buffer, size_t buffer_size)
{
    if (!s_filesystem_mounted) {
        return -ENODEV;
    }
    
    if (!buffer || buffer_size == 0) {
        return -EINVAL;
    }
    
    struct fs_dir_t dir;
    fs_dir_t_init(&dir);
    
    int rc = fs_opendir(&dir, SCRIPT_DIR);
    if (rc < 0) {
        // Directory doesn't exist yet
        if (rc == -ENOENT) {
            buffer[0] = '\0';
            return 0;
        }
        return rc;
    }
    
    int script_count = 0;
    size_t offset = 0;
    struct fs_dirent entry;
    
    while (fs_readdir(&dir, &entry) == 0 && entry.name[0] != '\0') {
        // Skip directories and non-.lua files
        if (entry.type != FS_DIR_ENTRY_FILE) {
            continue;
        }
        
        // Check for .lua extension
        size_t name_len = strlen(entry.name);
        if (name_len < 5 || strcmp(&entry.name[name_len - 4], ".lua") != 0) {
            continue;
        }
        
        // Add to buffer (remove .lua extension)
        int written = snprintf(buffer + offset, buffer_size - offset, 
                              "%.*s\n", (int)(name_len - 4), entry.name);
        if (written > 0 && offset + written < buffer_size) {
            offset += written;
            script_count++;
        }
    }
    
    fs_closedir(&dir);
    
    if (offset > 0) {
        buffer[offset - 1] = '\0'; // Remove trailing newline
    } else {
        buffer[0] = '\0';
    }
    
    return script_count;
}

int lua_script_delete(const char *name)
{
    if (!s_filesystem_mounted) {
        return -ENODEV;
    }
    
    if (!name) {
        return -EINVAL;
    }
    
    char filepath[128];
    build_script_path(name, filepath, sizeof(filepath));
    
    int rc = fs_unlink(filepath);
    if (rc < 0) {
        LOG_ERR("Failed to delete script '%s': %d", name, rc);
        return rc;
    }
    
    LOG_INF("Deleted script '%s'", name);
    return 0;
}

bool lua_script_exists(const char *name)
{
    if (!s_filesystem_mounted || !name) {
        return false;
    }
    
    char filepath[128];
    build_script_path(name, filepath, sizeof(filepath));
    
    struct fs_dirent entry;
    return (fs_stat(filepath, &entry) == 0);
}

int lua_script_execute_startup(void)
{
    if (!lua_script_exists(STARTUP_SCRIPT)) {
        LOG_INF("No startup script configured");
        return 0;
    }
    
    LOG_INF("Executing startup script...");
    return lua_script_execute(STARTUP_SCRIPT);
}
