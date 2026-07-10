/*
 * UDP Lua Receiver Implementation
 * 
 * Receives Lua scripts via UDP and executes them using the embedded
 * Lua interpreter. Provides a way to remotely control the device without
 * needing a serial/RTT connection.
 * 
 * FAST CALLBACK + QUEUED PROCESSING: UDP callback immediately queues messages
 * and returns to avoid packet loss. Messages are processed asynchronously
 * with full file system operations and Lua execution.
 */

#include "udp_lua_receiver.h"
#include "filesystem_handler.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/fs/fs.h>
#include <openthread/udp.h>
#include <openthread/message.h>
#include <openthread/ip6.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"

LOG_MODULE_REGISTER(udp_lua_receiver, LOG_LEVEL_INF);

/* Temporary script file path */
#define TEMP_SCRIPT_PATH "/lfs/temp_script.lua"

/* Message queue for processing UDP messages */
#define MAX_QUEUED_MESSAGES 10
#define MAX_LUA_SCRIPT_SIZE 1024

struct udp_message {
    char lua_code[MAX_LUA_SCRIPT_SIZE + 1];
    uint16_t length;
    char sender_addr[OT_IP6_ADDRESS_STRING_SIZE];
    uint16_t sender_port;
};

K_MSGQ_DEFINE(udp_msgq, sizeof(struct udp_message), MAX_QUEUED_MESSAGES, 4);

/* Work queue for processing messages */
static struct k_work udp_process_work;

/* External Lua state (from main.c) */
extern lua_State *lua_state;

/* External filesystem state */
extern bool s_filesystem_mounted;

/* Module state */
static otUdpSocket s_udp_socket;
static otInstance *s_ot_instance = NULL;
static bool s_initialized = false;

/* Statistics */
static uint32_t s_scripts_received = 0;
static uint32_t s_scripts_successful = 0;
static uint32_t s_scripts_failed = 0;

/* Mutex for thread-safe Lua execution */
K_MUTEX_DEFINE(udp_lua_mutex);

/**
 * Work handler for processing queued UDP messages
 * This runs in a separate thread/context to avoid blocking the UDP callback
 */
static void udp_process_messages(struct k_work *work)
{
    struct udp_message msg;
    int lua_result;
    
    while (k_msgq_get(&udp_msgq, &msg, K_NO_WAIT) == 0) {
        LOG_INF("=== PROCESSING UDP LUA MESSAGE ===");
        LOG_INF("From: %s:%u", msg.sender_addr, msg.sender_port);
        LOG_INF("Length: %u bytes", msg.length);
        LOG_INF("Content: %s", msg.lua_code);
        LOG_INF("===================================");
        
        /* Check if filesystem is mounted */
        if (!s_filesystem_mounted) {
            LOG_ERR("Filesystem not mounted - cannot save script");
            s_scripts_failed++;
            continue;
        }
        
        /* Save script to temporary file */
        LOG_DBG("Saving script to %s", TEMP_SCRIPT_PATH);
        
        struct fs_file_t file;
        fs_file_t_init(&file);
        
        int rc = fs_open(&file, TEMP_SCRIPT_PATH, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
        if (rc < 0) {
            LOG_ERR("Failed to open temp script file: %d", rc);
            s_scripts_failed++;
            continue;
        }
        
        /* Write script to file */
        ssize_t written = fs_write(&file, msg.lua_code, msg.length);
        fs_close(&file);
        
        if (written != msg.length) {
            LOG_ERR("Failed to write script: wrote %d of %d bytes", written, msg.length);
            s_scripts_failed++;
            continue;
        }
        
        /* Read the script back into a buffer for Lua execution */
        fs_file_t_init(&file);
        rc = fs_open(&file, TEMP_SCRIPT_PATH, FS_O_READ);
        if (rc < 0) {
            LOG_ERR("Failed to reopen temp script file: %d", rc);
            s_scripts_failed++;
            continue;
        }
        
        ssize_t script_bytes = fs_read(&file, msg.lua_code, MAX_LUA_SCRIPT_SIZE);
        fs_close(&file);
        
        if (script_bytes <= 0) {
            LOG_ERR("Failed to read script back: %d", script_bytes);
            s_scripts_failed++;
            continue;
        }
        
        msg.lua_code[script_bytes] = '\0';
        
        /* Execute the Lua code */
        if (lua_state == NULL) {
            LOG_ERR("Lua state not initialized - cannot execute script");
            s_scripts_failed++;
            continue;
        }
        
        /* Lock mutex for Lua execution */
        k_mutex_lock(&udp_lua_mutex, K_FOREVER);
        
        /* Execute directly from memory */
        lua_result = luaL_dostring(lua_state, msg.lua_code);
        
        k_mutex_unlock(&udp_lua_mutex);
        
        /* Clean up temp file */
        fs_unlink(TEMP_SCRIPT_PATH);
        
        /* Check result */
        if (lua_result != LUA_OK) {
            const char *error_msg = lua_tostring(lua_state, -1);
            LOG_ERR("Lua execution failed: %s", error_msg ? error_msg : "unknown error");
            lua_pop(lua_state, 1);  // Pop error message
            s_scripts_failed++;
        } else {
            LOG_INF("Lua script executed successfully");
            s_scripts_successful++;
        }
    }
}

/**
 * UDP receive callback
 * 
 * Called when a UDP packet is received on the Lua execution port.
 * Queues the message for later processing to avoid blocking.
 */
static void udp_receive_callback(void *aContext, otMessage *aMessage,
                                 const otMessageInfo *aMessageInfo)
{
    ARG_UNUSED(aContext);
    
    struct udp_message msg;
    uint16_t length;
    
    /* Get sender address for logging */
    otIp6AddressToString(&aMessageInfo->mPeerAddr, msg.sender_addr, sizeof(msg.sender_addr));
    msg.sender_port = aMessageInfo->mPeerPort;
    
    /* Get payload length */
    length = otMessageGetLength(aMessage) - otMessageGetOffset(aMessage);
    
    /* Check size */
    if (length > MAX_LUA_SCRIPT_SIZE) {
        LOG_ERR("Script too large: %u bytes (max %u)", length, MAX_LUA_SCRIPT_SIZE);
        return;
    }
    
    /* Read the Lua code from the message */
    uint16_t bytes_read = otMessageRead(aMessage, otMessageGetOffset(aMessage),
                                        msg.lua_code, length);
    if (bytes_read != length) {
        LOG_ERR("Failed to read message payload");
        return;
    }
    
    /* Null-terminate the Lua code */
    msg.lua_code[length] = '\0';
    msg.length = length;
    
    /* Update statistics */
    s_scripts_received++;
    
    /* Try to queue the message for processing */
    if (k_msgq_put(&udp_msgq, &msg, K_NO_WAIT) != 0) {
        LOG_ERR("Message queue full - dropping UDP message");
        s_scripts_failed++;
        return;
    }
    
    /* Schedule work to process the queued message */
    k_work_submit(&udp_process_work);
    
    LOG_INF("UDP message queued for processing (queue size: %d/%d)", 
             k_msgq_num_used_get(&udp_msgq), MAX_QUEUED_MESSAGES);
}

int udp_lua_init(otInstance *instance)
{
    otError error;
    otSockAddr bind_addr;
    
    if (s_initialized) {
        LOG_WRN("UDP Lua receiver already initialized");
        return 0;
    }
    
    if (instance == NULL) {
        LOG_ERR("Invalid OpenThread instance");
        return -EINVAL;
    }
    
    s_ot_instance = instance;
    
    /* Initialize UDP socket */
    memset(&bind_addr, 0, sizeof(bind_addr));
    bind_addr.mPort = UDP_LUA_PORT;
    
    error = otUdpOpen(instance, &s_udp_socket, udp_receive_callback, NULL);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to open UDP socket: %d", error);
        return -EIO;
    }
    
    error = otUdpBind(instance, &s_udp_socket, &bind_addr, OT_NETIF_THREAD);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to bind UDP socket to port %u: %d", UDP_LUA_PORT, error);
        otUdpClose(instance, &s_udp_socket);
        return -EIO;
    }
    
    s_initialized = true;
    
    /* Initialize work queue for message processing */
    k_work_init(&udp_process_work, udp_process_messages);
    
    LOG_INF("UDP Lua receiver initialized on port %u", UDP_LUA_PORT);
    LOG_WRN("*** Remote code execution enabled! Use on trusted networks only ***");
    
    return 0;
}

int udp_lua_close(void)
{
    if (!s_initialized) {
        LOG_WRN("UDP Lua receiver not initialized");
        return -EINVAL;
    }
    
    if (s_ot_instance != NULL) {
        otUdpClose(s_ot_instance, &s_udp_socket);
    }
    
    s_initialized = false;
    s_ot_instance = NULL;
    
    LOG_INF("UDP Lua receiver closed");
    
    return 0;
}

void udp_lua_get_stats(uint32_t *total_received, uint32_t *successful, uint32_t *failed)
{
    if (total_received) {
        *total_received = s_scripts_received;
    }
    if (successful) {
        *successful = s_scripts_successful;
    }
    if (failed) {
        *failed = s_scripts_failed;
    }
}
