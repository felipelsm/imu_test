/* CoAP Client Logic
 *
 * Handles all CoAP observe functionality and data processing:
 * - Sending OBSERVE requests to server
 * - Receiving and parsing JSON notifications
 * - LED control based on distance threshold
 * - UDP-based CoAP message handling (workaround for OpenThread routing)
 * 
 * LED ASSIGNMENT (Combined Client-Server):
 * - LED1: Server data transmission (managed by server logic)
 * - LED2: Client data reception indicator (on when distance < threshold)
 * - LED3: Server status (managed by server logic)  
 * - LED4: Client observation status (on when actively observing)
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <dk_buttons_and_leds.h>
#include <string.h>
#include <stdio.h>
#include <openthread/instance.h>
#include <openthread/thread.h>
#include <openthread/ip6.h>
#include <openthread/coap.h>
#include <openthread/udp.h>

#include "coap_client_logic.h"
#include "sensor_common.h"

LOG_MODULE_REGISTER(coap_client_logic, LOG_LEVEL_INF);

/* ========== CONFIGURATION ========== */
#define COAP_PORT 5683
#define CLIENT_RX_LED DK_LED2      /* Client data reception indicator */
#define CLIENT_STATUS_LED DK_LED4  /* Client observation status */
#define DISTANCE_THRESHOLD_MM 100
#define MAX_SERVERS 4              /* Support multiple simultaneous servers */

/* ========== STATE VARIABLES ========== */

/* Multi-server tracking */
static struct {
    char address[OT_IP6_ADDRESS_STRING_SIZE];
    char resource[32];        /* Resource path like "sensor", "imu", "temp" */
    uint8_t token;
    bool active;
    sensor_packet last_packet;
    uint32_t packet_count;
} servers[MAX_SERVERS];

static uint8_t next_token = 0xB0; // start token for the observations and then increment
K_MUTEX_DEFINE(servers_mutex);

/* Legacy globals for backwards compatibility */
static bool observing = false;
static sensor_packet last_packet = {0};
static uint32_t packet_count = 0;

/* Mutex for protecting sensor packet access
 * Required because data is accessed from multiple contexts:
 * 1. notification receive handler
 * 2. Application polling thread
 */
K_MUTEX_DEFINE(packet_mutex);

static bool observe_registered = false;
static bool resetting = false;  /* Flag to prevent handler execution during reset */

/* Cached OpenThread instance */
static otInstance *ot_instance = NULL;

/* ========== SENSOR-SPECIFIC HANDLERS ========== */

/* Handle sensor-specific actions based on received data
 * This is where sensor-type-specific logic lives (LED control, etc.)
 * Keeping this separate from the generic notification handler
 */
static void handle_sensor_specific_actions(const sensor_packet *packet)
{
    if (!packet) return;
    
    switch (packet->sensor_id) {
        case SENSOR_TYPE_DISTANCE:
            /* For distance sensor, control LED based on threshold */
            if (packet->data_len >= 2) {
                uint16_t distance_mm;
                memcpy(&distance_mm, packet->data, sizeof(uint16_t));
                
                LOG_INF("Distance: %u mm", distance_mm);
                
                /* Control LED based on distance threshold */
                if (distance_mm < DISTANCE_THRESHOLD_MM) {
                    dk_set_led_on(CLIENT_RX_LED);
                    k_sleep(K_MSEC(50));
                    dk_set_led_off(CLIENT_RX_LED);
                    LOG_INF("CLIENT LED ON (distance < %d mm)", DISTANCE_THRESHOLD_MM);
                } else {
                    dk_set_led_off(CLIENT_RX_LED);
                }
            }
            break;
            
        /* Add other sensor type handlers here */
        case SENSOR_TYPE_IMU:
            /* Future: Handle IMU data */
            LOG_DBG("IMU data received (not yet implemented)");
            break;
            
        case SENSOR_TYPE_TEMPERATURE:
            /* Future: Handle temperature data */
            LOG_DBG("Temperature data received (not yet implemented)");
            break;
            
        default:
            LOG_WRN("Unknown sensor type: %d", packet->sensor_id);
            break;
    }
}

/* ========== COAP MESSAGE HANDLERS ========== */

/* Why: This callback is called whenever the server sends a new sensor data from the corresponding
resource that client is observing (NON-CONFIRMABLE notifications)
What it does: It parses the binary sensor packet and updates the sensor data structure
 */
static void notification_handler(void *context, otMessage *message,
                                 const otMessageInfo *info, otError error)
{
    /* Get token from message to identify which server */
    uint8_t token = 0;
    uint8_t token_len = otCoapMessageGetTokenLength(message);
    
    if (token_len > 0 && token_len <= 8) {
        const uint8_t *token_ptr = otCoapMessageGetToken(message);
        if (token_ptr) {
            token = token_ptr[0];
        }
    }

    LOG_INF("CLIENT: NOTIFICATION_HANDLER CALLED (token=0x%02X)", token);
    
    /* Ignore notifications during reset */
    if (resetting) {
        LOG_INF("CLIENT: Ignoring notification during reset");
        return;
    }

    /* Log source info */
    if (info) {
        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&info->mPeerAddr, addr_str, sizeof(addr_str));
        LOG_INF("From: %s:%d", addr_str, info->mPeerPort);
    }

    /* Check if request was successful */
    if (error != OT_ERROR_NONE) {
        LOG_ERR("CoAP request failed: %d", error);
        observing = false;
        observe_registered = false;
        dk_set_led_off(CLIENT_STATUS_LED);
        return;
    }
    
    /* Check message code */
    otCoapCode code = otCoapMessageGetCode(message);
    if (code == OT_COAP_CODE_NOT_FOUND) { // 4.04: Resource deleted
        LOG_ERR("Observation ended: Resource not found (4.04)");
        observing = false;
        observe_registered = false;
        dk_set_led_off(CLIENT_STATUS_LED);
        return;
    } else if (code == OT_COAP_CODE_NOT_ACCEPTABLE) { // 4.06: Format not acceptable
        LOG_ERR("Observation ended: Format not acceptable (4.06)");
        observing = false;
        observe_registered = false;
        dk_set_led_off(CLIENT_STATUS_LED);
        return;
    } else if (code >= OT_COAP_CODE_INTERNAL_ERROR) { // 5.xx: Server error
        LOG_ERR("Observation ended: Server error (%d)", code);
        observing = false;
        observe_registered = false;
        dk_set_led_off(CLIENT_STATUS_LED);
        return;
    }
    
    // Log incoming message types
    otCoapType t = otCoapMessageGetType(message);
    LOG_INF("Incoming CoAP type: %s",
            (t == OT_COAP_TYPE_CONFIRMABLE)   ? "CON"  :
            (t == OT_COAP_TYPE_NON_CONFIRMABLE) ? "NON"  :
            (t == OT_COAP_TYPE_ACKNOWLEDGMENT) ? "ACK"  :
            (t == OT_COAP_TYPE_RESET)          ? "RST"  : "UNKNOWN");

    /* Read binary payload from message */
    uint16_t offset = otMessageGetOffset(message);
    uint16_t length = otMessageGetLength(message) - offset;
    
    if (length == 0) {
        LOG_WRN("Empty message from server");
        return;
    }
    
    /* Read the generic sensor packet */
    sensor_packet packet;
    if (length > sizeof(sensor_packet)) {
        LOG_ERR("Packet too large: %u bytes", length);
        return;
    }
    
    otMessageRead(message, offset, &packet, length);
    
    /* Verify packet validity */
    if (!sensor_packet_is_valid(&packet)) {
        LOG_ERR("Invalid packet! Magic: 0x%04X (expected 0x%04X)", 
                packet.magic, SENSOR_MAGIC);
        return;
    }
    
    LOG_INF("Got data from sensor %d (%s)", 
            packet.sensor_id, 
            sensor_type_to_string(packet.sensor_id));
    
    /* Find which server this is from and store data */
    k_mutex_lock(&servers_mutex, K_FOREVER);
    int server_idx = -1;
    for (int i = 0; i < MAX_SERVERS; i++) {
        if (servers[i].active && servers[i].token == token) {
            server_idx = i;
            servers[i].last_packet = packet;
            servers[i].packet_count++;
            break;
        }
    }
    k_mutex_unlock(&servers_mutex);
    
    if (server_idx < 0) {
        LOG_WRN("Unknown server token 0x%02X", token);
        return;
    }
    
    /* Also update legacy globals for backwards compatibility */
    k_mutex_lock(&packet_mutex, K_FOREVER);
    last_packet = packet;
    packet_count++;
    uint32_t count = packet_count;
    k_mutex_unlock(&packet_mutex);
    
    LOG_INF("CLIENT: Notification #%u from sensor %s (%u bytes)", 
            count, sensor_type_to_string(packet.sensor_id), packet.data_len);
    
    /* SENSOR-SPECIFIC ACTIONS: Handle any sensor-specific behavior */
    handle_sensor_specific_actions(&packet);
}

// Send OBSERVE request to a server by address and resource
// The response to this request will be handled by notification_handler

int coap_observe_server_by_address(const char *address, const char *resource)
{
    if (!address || !resource) {
        LOG_ERR("Invalid address or resource");
        return -1;
    }
    
    LOG_INF("CLIENT: Connecting to server: %s, resource: %s", address, resource);
    
    if (!ot_instance) {
        LOG_ERR("OpenThread instance not initialized");
        return -1;
    }
    
    /* Find or allocate server slot */
    k_mutex_lock(&servers_mutex, K_FOREVER);
    int slot = -1; // variable to know if we have a free slot
    for (int i = 0; i < MAX_SERVERS; i++) {
        if (!servers[i].active) {
            slot = i;
            break;
        }
    }
    
    if (slot < 0) {
        k_mutex_unlock(&servers_mutex);
        LOG_ERR("No free server slots");
        return -1;
    }
    
    /* Initialize server slot */
    strncpy(servers[slot].address, address, sizeof(servers[slot].address) - 1);
    servers[slot].address[sizeof(servers[slot].address) - 1] = '\0';  /* Ensure null termination */
    
    strncpy(servers[slot].resource, resource, sizeof(servers[slot].resource) - 1);
    servers[slot].resource[sizeof(servers[slot].resource) - 1] = '\0';  /* Ensure null termination */
    
    servers[slot].token = next_token++;
    servers[slot].active = true;
    servers[slot].packet_count = 0;
    uint8_t token = servers[slot].token;
    k_mutex_unlock(&servers_mutex);
    
    LOG_INF("Using server slot %d with token 0x%02X for resource /%s", slot, token, resource);
    
    /* Step 1: Convert IP string to address structure */
    otIp6Address server_addr;
    otError err = otIp6AddressFromString(address, &server_addr);
    // on error the server slot is freed and function returns -1
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Invalid server address!");
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    
    /* Step 2: Allocate CoAP message */
    otMessage *request = otCoapNewMessage(ot_instance, NULL);
    // on error the server slot is freed and function returns -1
    if (!request) {
        LOG_ERR("Failed to allocate CoAP message");
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    
    /* Step 3: Initialize as GET request (CONFIRMABLE for initial OBSERVE) */
    /* RFC 7641: The initial OBSERVE request MUST be confirmable to ensure reliable registration */
    otCoapMessageInit(request, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_GET);

    // Use unique token for this server
    err = otCoapMessageSetToken(request, &token, 1);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to set token");
        otMessageFree(request);
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    LOG_INF("Using observe token: 0x%02X", token);
    
    /* Step 4: Add OBSERVE option (0 = register for notifications) */
    err = otCoapMessageAppendObserveOption(request, 0);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to add Observe option");
        otMessageFree(request);
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    
    /* Step 5: Add URI path (strip leading slash if present) */
    const char *path = (resource[0] == '/') ? resource + 1 : resource;
    err = otCoapMessageAppendUriPathOptions(request, path);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to add URI path");
        otMessageFree(request);
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    
    /* Step 6: Set destination (server address and port) */
    otMessageInfo msg_info;
    memset(&msg_info, 0, sizeof(msg_info));
    msg_info.mPeerAddr = server_addr;
    msg_info.mPeerPort = COAP_PORT;
    
    /* Step 7: Send the request! */
    // Use notification_handler which will be called for:
    // 1. Initial ACK response
    // 2. All subsequent NON-CONFIRMABLE notifications (via UDP handler workaround)
    err = otCoapSendRequest(ot_instance, request, &msg_info,
                           notification_handler, NULL);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to send request: %d", err);
        otMessageFree(request);
        k_mutex_lock(&servers_mutex, K_FOREVER);
        servers[slot].active = false;
        k_mutex_unlock(&servers_mutex);
        return -1;
    }
    
    /* Turn on status LED to indicate active observation */
    dk_set_led_on(CLIENT_STATUS_LED);
    observing = true;
    observe_registered = true;
    
    LOG_INF("CLIENT: OBSERVE request sent");
    LOG_INF("Handler registered for server slot %d, token 0x%02X", slot, token);
    
    return 0;
}

int coap_client_init(otInstance *inst)
{
    if (!inst) {
        LOG_ERR("Invalid OpenThread instance");
        return -1;
    }
    
    ot_instance = inst;
    
    /* Initialize LEDs (may already be done by server logic) */
    static bool leds_initialized = false;
    if (!leds_initialized) {
        if (dk_leds_init() != 0) {
            LOG_ERR("LED init failed");
            return -1;
        }
        leds_initialized = true;
    }
    dk_set_led_off(CLIENT_RX_LED);
    dk_set_led_off(CLIENT_STATUS_LED);
    
    /* Start CoAP client (may already be started by server) */
    LOG_INF("Starting CoAP client...");
    otError err = otCoapStart(inst, COAP_PORT);
    if (err != OT_ERROR_NONE && err != OT_ERROR_ALREADY) {
        LOG_ERR("CoAP start failed: %d", err);
        return -1;
    }
    LOG_INF("CoAP client started on port %d", COAP_PORT);
    
    LOG_INF("CoAP client initialization complete");
    return 0;
}

uint32_t coap_get_notification_count(void)
{
    k_mutex_lock(&packet_mutex, K_FOREVER);
    uint32_t count = packet_count;
    k_mutex_unlock(&packet_mutex);
    return count;
}

/* Get a snapshot of the current sensor packet
 * Returns a copy of the sensor packet structure protected by mutex
 * Safe to call from any thread context
 */
int coap_get_sensor_data(sensor_packet *packet)
{
    if (!packet) {
        return -1;
    }
    
    k_mutex_lock(&packet_mutex, K_FOREVER);
    *packet = last_packet;  // Copy entire structure atomically
    k_mutex_unlock(&packet_mutex);
    
    return 0;
}

/* Get sensor data from a specific server by address
 * Returns data from the server matching the given IPv6 address
 */
int coap_get_sensor_data_by_address(const char *address_str, sensor_packet *packet)
{
    if (!address_str || !packet) {
        return -1;
    }
    
    k_mutex_lock(&servers_mutex, K_FOREVER);
    
    /* Find the server with matching address */
    for (int i = 0; i < MAX_SERVERS; i++) {
        if (servers[i].active && strcmp(servers[i].address, address_str) == 0) {
            *packet = servers[i].last_packet;
            k_mutex_unlock(&servers_mutex);
            return 0;
        }
    }
    
    k_mutex_unlock(&servers_mutex);
    return -1;  /* Server not found */
}

/* Get sensor data from a specific server by address AND resource
 * Use this when you have multiple sensors on the same device (same IP, different resources)
 * Example: coap_get_sensor_data_by_resource("fd00::1", "sensor", &packet)
 *          coap_get_sensor_data_by_resource("fd00::1", "imu", &packet)
 */
int coap_get_sensor_data_by_resource(const char *address_str, const char *resource, sensor_packet *packet)
{
    if (!address_str || !resource || !packet) {
        return -1;
    }
    
    k_mutex_lock(&servers_mutex, K_FOREVER);
    
    /* Find the server with matching address AND resource */
    for (int i = 0; i < MAX_SERVERS; i++) {
        if (servers[i].active && 
            strcmp(servers[i].address, address_str) == 0 &&
            strcmp(servers[i].resource, resource) == 0) {
            *packet = servers[i].last_packet;
            k_mutex_unlock(&servers_mutex);
            return 0;
        }
    }
    
    k_mutex_unlock(&servers_mutex);
    return -1;  /* Server/resource not found */
}

/* Get information about all active observations */
int coap_get_active_observations(server_observation_info *info_array, int max_count)
{
    if (!info_array || max_count <= 0) {
        return 0;
    }
    
    k_mutex_lock(&servers_mutex, K_FOREVER);
    
    int active_count = 0;
    for (int i = 0; i < MAX_SERVERS && active_count < max_count; i++) {
        if (servers[i].active) {
            strncpy(info_array[active_count].address, servers[i].address, 
                    sizeof(info_array[active_count].address) - 1);
            info_array[active_count].address[sizeof(info_array[active_count].address) - 1] = '\0';
            
            strncpy(info_array[active_count].resource, servers[i].resource,
                    sizeof(info_array[active_count].resource) - 1);
            info_array[active_count].resource[sizeof(info_array[active_count].resource) - 1] = '\0';
            
            info_array[active_count].token = servers[i].token;
            info_array[active_count].packet_count = servers[i].packet_count;
            info_array[active_count].active = true;
            active_count++;
        }
    }
    
    k_mutex_unlock(&servers_mutex);
    
    return active_count;
}

/* Reset observer notification state
 * Deregisters from ALL servers and clears all local observation state
 * Simplified version: just iterate through active servers and send deregister messages
 */
void coap_reset_observer(void)
{
    if (!ot_instance) {
        LOG_ERR("OpenThread instance not initialized");
        return;
    }
    
    /* Set reset flag to prevent notification handler from processing */
    resetting = true;
    
    LOG_INF("CLIENT: Starting observer reset...");
    
    /* Simple loop: send deregister to each active server */
    int sent_count = 0;
    k_mutex_lock(&servers_mutex, K_FOREVER);
    
    for (int i = 0; i < MAX_SERVERS; i++) {
        if (!servers[i].active) {
            continue;
        }
        
        LOG_INF("CLIENT: Deregistering server %d: %s/%s (token 0x%02X)", 
                i, servers[i].address, servers[i].resource, servers[i].token);
        
        /* Convert server address */
        otIp6Address server_addr;
        otError err = otIp6AddressFromString(servers[i].address, &server_addr);
        if (err != OT_ERROR_NONE) {
            LOG_ERR("Invalid address for server %d", i);
            continue;
        }
        
        /* Allocate CoAP message */
        otMessage *request = otCoapNewMessage(ot_instance, NULL);
        if (!request) {
            LOG_ERR("Failed to allocate message for server %d", i);
            continue;
        }
        
        /* Build deregister request: GET with Observe=1 */
        otCoapMessageInit(request, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_GET);
        
        /* Set token */
        if (otCoapMessageSetToken(request, &servers[i].token, 1) != OT_ERROR_NONE) {
            LOG_ERR("Failed to set token for server %d", i);
            otMessageFree(request);
            continue;
        }
        
        /* Add Observe=1 option */
        if (otCoapMessageAppendObserveOption(request, 1) != OT_ERROR_NONE) {
            LOG_ERR("Failed to add Observe option for server %d", i);
            otMessageFree(request);
            continue;
        }
        
        /* Add URI path */
        const char *path = (servers[i].resource[0] == '/') ? 
                          servers[i].resource + 1 : servers[i].resource;
        if (otCoapMessageAppendUriPathOptions(request, path) != OT_ERROR_NONE) {
            LOG_ERR("Failed to add URI path for server %d", i);
            otMessageFree(request);
            continue;
        }
        
        /* Set destination */
        otMessageInfo msg_info;
        memset(&msg_info, 0, sizeof(msg_info));
        msg_info.mPeerAddr = server_addr;
        msg_info.mPeerPort = COAP_PORT;
        
        /* Send it */
        err = otCoapSendRequest(ot_instance, request, &msg_info, NULL, NULL);
        if (err == OT_ERROR_NONE) {
            LOG_INF("CLIENT: Deregister sent for server %d", i);
            sent_count++;
            
            /* Mark as inactive immediately */
            servers[i].active = false;
            
            /* Small delay between sends */
            k_sleep(K_MSEC(100));
        } else {
            LOG_ERR("Failed to send deregister for server %d: %d", i, err);
            otMessageFree(request);
        }
    }
    
    k_mutex_unlock(&servers_mutex);
    
    LOG_INF("CLIENT: Sent %d deregister request(s)", sent_count);
    
    /* Wait for deregistrations to be processed */
    LOG_INF("CLIENT: Waiting for deregistration to complete...");
    k_sleep(K_MSEC(500));
    
    /* Now clear all server slots */
    k_mutex_lock(&servers_mutex, K_FOREVER);
    for (int i = 0; i < MAX_SERVERS; i++) {
        memset(&servers[i], 0, sizeof(servers[i]));
    }
    k_mutex_unlock(&servers_mutex);
    
    /* Clear local state regardless of network operation success */
    k_mutex_lock(&packet_mutex, K_FOREVER);
    memset(&last_packet, 0, sizeof(last_packet));
    packet_count = 0;
    k_mutex_unlock(&packet_mutex);
    
    /* Reset flags and LED */
    observing = false;
    observe_registered = false;
    dk_set_led_off(CLIENT_STATUS_LED);
    dk_set_led_off(CLIENT_RX_LED);
    
    /* Keep resetting flag true a bit longer to catch any late notifications */
    k_sleep(K_MSEC(200));
    resetting = false;  /* Clear reset flag */
    
    LOG_INF("CLIENT: Observer state reset complete - all servers deregistered");
}
