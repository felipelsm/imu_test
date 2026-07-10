/*
 * UDP Lua Receiver Implementation
 * 
 * Receives Lua scripts via UDP and executes them using the embedded
 * Lua interpreter. Provides a way to remotely control the device without
 * needing a serial/RTT connection.
 * 
 * ARCHITECTURE:
 * 1. UDP callback receives message and queues it (fast return)
 * 2. Dedicated thread processes queue and executes Lua (large stack)
 * 3. Response sent back to sender with "OK" or error message
 */

#include "udp_lua_receiver.h"
#include "lua_bindings.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <openthread/udp.h>
#include <openthread/message.h>
#include <openthread/ip6.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"

LOG_MODULE_REGISTER(udp_lua_receiver, LOG_LEVEL_DBG);

/* ========== EXTERNAL DEPENDENCIES ========== */
/* Lua state is defined in lua_bindings.c */
extern lua_State *lua_state;

/* ========== MODULE STATE ========== */
static otUdpSocket udp_socket;
static otInstance *ot_instance = NULL;
static bool lua_ready = false;

/* Static buffer to avoid stack overflow (4KB is too large for stack allocation) */
static char lua_code_buffer[MAX_LUA_SCRIPT_SIZE + 1];

/* Mutex for thread-safe Lua execution */
K_MUTEX_DEFINE(udp_lua_mutex);

/* Atomic flag - set to 1 when new UDP message arrives with script */
static atomic_t new_script_arrived = ATOMIC_INIT(0);

/* Flag to control whether script should loop */
static bool loop_enabled = false;

/* Sender info for response */
static otIp6Address sender_addr_saved;
static uint16_t sender_port_saved;

/**
 * UDP receive callback - called when UDP packet arrives
 * 
 * Simplified version: just read the message and queue it for execution.
 * Response is sent after execution completes.
 * 
 * @param aContext - User context (OpenThread instance)
 * @param aMessage - Received OpenThread message
 * @param aMessageInfo - Sender information (IP, port)
 */
static void udp_receive_callback(void *aContext, otMessage *aMessage,
                                 const otMessageInfo *aMessageInfo)
{
    OT_UNUSED_VARIABLE(aContext);
    
    int length = otMessageGetLength(aMessage) - otMessageGetOffset(aMessage);
    
    /* Get sender address for logging */
    char sender_addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&aMessageInfo->mPeerAddr, sender_addr_str, sizeof(sender_addr_str));
    
    LOG_INF("====== UDP PACKET RECEIVED ======");
    LOG_INF("  From: [%s]:%u", sender_addr_str, aMessageInfo->mPeerPort);
    LOG_INF("  Length: %d bytes", length);
    LOG_INF("=================================");
    
    /* Check size limit */
    if (length >= MAX_LUA_SCRIPT_SIZE) {
        LOG_ERR("Script too large: %d bytes (max %d)", length, MAX_LUA_SCRIPT_SIZE);
        length = MAX_LUA_SCRIPT_SIZE - 1; // Truncate
    }
    
    /* Read the Lua code from the message into our static buffer */
    otMessageRead(aMessage, otMessageGetOffset(aMessage), lua_code_buffer, length);
    lua_code_buffer[length] = '\0'; // Null-terminate the string
    
    LOG_INF("UDP received: %s", lua_code_buffer);
    
    /* ===== CHECK FIRST LINE FOR LOOP_ENABLED FLAG ===== */
    loop_enabled = false;  // Default to false
    
    /* Find the first newline to get just the first line */
    char *first_line_end = strchr(lua_code_buffer, '\n');
    size_t first_line_len = first_line_end ? (size_t)(first_line_end - lua_code_buffer) : length;
    
    /* Check if first line contains "true" or "1" (indicating loop enabled) */
    if (first_line_len > 0) {
        char first_line[128];
        size_t copy_len = (first_line_len < sizeof(first_line) - 1) ? first_line_len : sizeof(first_line) - 1;
        memcpy(first_line, lua_code_buffer, copy_len);
        first_line[copy_len] = '\0';
        
        if (strstr(first_line, "true") != NULL || strstr(first_line, "= 1") != NULL) {
            loop_enabled = true;
            LOG_INF("LOOP_ENABLED detected - script will execute in loop (1 sec interval)");
        } else {
            LOG_INF("LOOP_ENABLED not set - script will execute once");
        }
    }
    
    /* Save sender info for response */
    memcpy(&sender_addr_saved, &aMessageInfo->mPeerAddr, sizeof(otIp6Address));
    sender_port_saved = aMessageInfo->mPeerPort;
    
    /* Reset the initialized flag for the new script */
    lua_reset_initialized_flag();
    
    /* Signal to background thread that new script arrived */
    atomic_set(&new_script_arrived, 1);
}

/**
 * Send UDP response back to sender
 * Similar to your sendUdp() pattern
 * 
 * @param response_msg - Message to send ("OK" or "ERROR: ...")
 */
static void send_udp_response(const char *response_msg)
{
    otError error;
    otMessage *message;
    otMessageInfo messageInfo;
    char sender_addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    
    if (ot_instance == NULL) {
        LOG_ERR("OT instance not initialized");
        return;
    }
    
    /* Allocate new message */
    message = otUdpNewMessage(ot_instance, NULL);
    if (message == NULL) {
        LOG_ERR("Failed to allocate UDP message");
        return;
    }
    
    /* Append response text to message */
    error = otMessageAppend(message, response_msg, strlen(response_msg));
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to append message");
        otMessageFree(message);
        return;
    }
    
    /* Set up destination (sender address we saved) */
    memset(&messageInfo, 0, sizeof(messageInfo));
    messageInfo.mPeerAddr = sender_addr_saved;
    messageInfo.mPeerPort = sender_port_saved;
    
    /* Send the response */
    error = otUdpSend(ot_instance, &udp_socket, message, &messageInfo);
    if (error != OT_ERROR_NONE) {
        otIp6AddressToString(&sender_addr_saved, sender_addr_str, sizeof(sender_addr_str));
        LOG_ERR("Failed to send response to %s:%u", sender_addr_str, sender_port_saved);
        otMessageFree(message);
        return;
    }
    
    otIp6AddressToString(&sender_addr_saved, sender_addr_str, sizeof(sender_addr_str));
    LOG_INF("Response sent to %s:%u: %s", sender_addr_str, sender_port_saved, response_msg);
}

/* ========== PUBLIC API ========== */

/**
 * Initialize UDP Lua receiver
 * 
 * Opens a UDP socket on port 12345 and registers callback.
 */
int udp_lua_init(otInstance *instance)
{
    otError error;
    otSockAddr listenSockAddr;
    
    if (lua_ready) {
        LOG_WRN("UDP Lua receiver already initialized");
        return 0;
    }
    
    if (instance == NULL) {
        LOG_ERR("Invalid OpenThread instance");
        return -EINVAL;
    }
    
    ot_instance = instance;
    
    /* Initialize socket and bind address */
    memset(&udp_socket, 0, sizeof(udp_socket));
    memset(&listenSockAddr, 0, sizeof(listenSockAddr));
    
    listenSockAddr.mPort = UDP_LUA_PORT;
    
    /* Open UDP socket and register callback */
    error = otUdpOpen(instance, &udp_socket, udp_receive_callback, instance);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to open UDP socket: %d", error);
        return -EIO;
    }
    
    /* Bind to Thread network interface */
    error = otUdpBind(instance, &udp_socket, &listenSockAddr, OT_NETIF_THREAD);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to bind UDP socket to port %u: %d", UDP_LUA_PORT, error);
        otUdpClose(instance, &udp_socket);
        return -EIO;
    }
    
    lua_ready = true;
    
    LOG_INF("UDP Lua receiver initialized on port %u - ready to receive scripts", UDP_LUA_PORT);
    
    /* Print all device addresses for reference */
    LOG_INF("Device listening on following addresses:");
    const otNetifAddress *addr = otIp6GetUnicastAddresses(instance);
    for (; addr; addr = addr->mNext) {
        char s[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&addr->mAddress, s, sizeof(s));
        LOG_INF("  - [%s]:%u", s, UDP_LUA_PORT);
    }
    
    return 0;
}

int udp_lua_close(void)
{
    if (!lua_ready) {
        LOG_WRN("UDP Lua receiver not initialized");
        return -EINVAL;
    }
    
    if (ot_instance != NULL) {
        otUdpClose(ot_instance, &udp_socket);
    }
    
    lua_ready = false;
    ot_instance = NULL;
    
    LOG_INF("UDP Lua receiver closed");
    
    return 0;
}

/**
 * Execute the Lua script if the atomic flag is set
 * Call this periodically (e.g., every 1 second) from your main loop
 * 
 * @return 0 if script executed or no script ready, negative on error
 */
int udp_lua_execute_if_ready(void)
{
    /* Check if we should execute (new script arrived OR looping is enabled) */
    bool should_execute = false;
    bool is_first_execution = false;
    
    if (atomic_get(&new_script_arrived) == 1) {
        /* New script just arrived - reset the flag and execute */
        atomic_set(&new_script_arrived, 0);
        should_execute = true;
        is_first_execution = true;
    } else if (loop_enabled) {
        /* Loop is enabled - continue executing */
        should_execute = true;
    }
    
    if (!should_execute) {
        return 0;  /* Nothing to execute */
    }
    
    if (lua_state == NULL) {
        LOG_ERR("Lua state not initialized");
        if (is_first_execution) {
            send_udp_response("ERROR: Lua state not initialized");
        }
        return -EINVAL;
    }
    
    /* Lock mutex for thread-safe execution */
    k_mutex_lock(&udp_lua_mutex, K_FOREVER);
    
    /* Execute the script from the buffer */
    int result = luaL_loadstring(lua_state, lua_code_buffer);
    if (result == LUA_OK) {
        result = lua_pcall(lua_state, 0, 0, 0);
    }
    
    if (result != LUA_OK) {
        const char *error_msg = lua_tostring(lua_state, -1);
        LOG_ERR("Lua execution error: %s", error_msg ? error_msg : "unknown");
        
        /* Send error response on first execution */
        if (is_first_execution) {
            char error_response[256];
            snprintf(error_response, sizeof(error_response), "ERROR: %s", 
                     error_msg ? error_msg : "unknown");
            send_udp_response(error_response);
        }
        
        lua_pop(lua_state, 1);
        
        /* Stop looping on error */
        loop_enabled = false;
        k_mutex_unlock(&udp_lua_mutex);
        return -1;
    }
    
    /* Send OK response on first successful execution */
    if (is_first_execution) {
        send_udp_response("OK");
    }
    
    k_mutex_unlock(&udp_lua_mutex);
    
    return 0;
}
