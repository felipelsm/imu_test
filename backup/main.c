/* CoAP Client-Server Combined Device
 *
 * What this does:
 * 1. Acts as BOTH client AND server simultaneously
 * 2. As SERVER: Reads VL53L0X sensor and sends notifications to registered observers
 * 3. As CLIENT: Observes another server and receives sensor data
 * 4. Both roles operate independently on the same Thread network
 * 5. LED indicators for both client and server activity
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/openthread.h>
#include <openthread/instance.h>
#include <openthread/thread.h>
#include <openthread/ip6.h>

#include "network_config.h"
#include "coap_server_logic.h"
#include "coap_client_logic.h"
#include "lua_bindings.h"
#include "filesystem.h"
#include "udp_lua_receiver.h"
#include "lua_script.h"
#include "imu_handler.h"
#include <sh2.h>

LOG_MODULE_REGISTER(coap_client_server, LOG_LEVEL_INF);

#define COAP_PORT 5683

int main(void)
{
    LOG_INF("=== CoAP Client-Server Combined Device Starting ===");
    
    /* Get OpenThread instance */
    otInstance *inst = openthread_get_default_instance();
    if (!inst) {
        LOG_ERR("Failed to get OpenThread instance");
        return -1;
    }
    
    /* Configure OpenThread network */
    LOG_INF("Configuring OpenThread network...");
    setNetworkConfiguration(inst);
    LOG_INF("Network configured: %s (CH:%d, PAN:0x%04x)", 
            OT_NETWORK_NAME, OT_CHANNEL, OT_PAN_ID);
    
    /* Enable IPv6 and Thread */
    otIp6SetEnabled(inst, true);
    otThreadSetEnabled(inst, true);
    
    /* Initialize SERVER logic first (registers CoAP resources) */
    LOG_INF("--- Initializing SERVER role ---");
    if (coap_server_init(inst) != 0) {
        LOG_ERR("Failed to initialize CoAP server");
        return -1;
    }
    
    /* Initialize CLIENT logic (uses same CoAP instance) */
    LOG_INF("--- Initializing CLIENT role ---");
    if (coap_client_init(inst) != 0) {
        LOG_ERR("Failed to initialize CoAP client");
        return -1;
    }
    
    /* Initialize Lua scripting engine */
    LOG_INF("--- Initializing Lua engine ---");
    if (lua_init() != 0) {
        LOG_ERR("Failed to initialize Lua");
        return -1;
    }
    LOG_INF("Lua initialized successfully");
    
    /* Initialize IMU sensor */
    LOG_INF("--- Initializing IMU sensor ---");
    sh2_ProductIds_t prodIds;
    if (!imu_init(&prodIds)) {
        LOG_WRN("Failed to initialize IMU sensor");
    } else {
        LOG_INF("IMU sensor initialized successfully");
        /* Enable rotation vector report at 100ms interval */
        if (!imu_enable_report(SH2_ROTATION_VECTOR, 100000)) {
            LOG_WRN("Failed to enable IMU rotation vector report");
        } else {
            LOG_INF("IMU rotation vector reporting enabled (100ms interval)");
        }
    }
    
    /* Initialize UDP Lua receiver for remote script execution */
    LOG_INF("--- Initializing UDP Lua receiver ---");
    if (udp_lua_init(inst) != 0) {
        LOG_ERR("Failed to initialize UDP Lua receiver");
        return -1;
    }
    LOG_INF("UDP Lua receiver ready on port %d", UDP_LUA_PORT);
    
    /* Initialize filesystem */
    LOG_INF("--- Initializing LittleFS ---");
    if (filesystem_init() != 0) {
        LOG_WRN("Failed to initialize filesystem (may not be configured)");
    } else {
        LOG_INF("Filesystem mounted successfully");
    }
    
    /* Wait for Thread network to form */
    LOG_INF("Waiting for Thread network...");
    k_sleep(K_SECONDS(5));
    
    /* Print device role */
    otDeviceRole role = otThreadGetDeviceRole(inst);
    const char *role_str = 
        (role == OT_DEVICE_ROLE_DISABLED) ? "Disabled" :
        (role == OT_DEVICE_ROLE_DETACHED) ? "Detached" :
        (role == OT_DEVICE_ROLE_CHILD)    ? "Child" :
        (role == OT_DEVICE_ROLE_ROUTER)   ? "Router" :
        (role == OT_DEVICE_ROLE_LEADER)   ? "Leader" : "Unknown";
    LOG_INF("Thread Role: %s", role_str);
    
    /* Assign static IP address */
    LOG_INF("Assigning static IP address (Device ID: %d)...", DEVICE_ID);
    setStaticIpAddress(inst);
    
    /* Print out IP addresses */
    LOG_INF("Device IP Addresses:");
    const otNetifAddress *addr = otIp6GetUnicastAddresses(inst);
    const otIp6Address *ml_eid = NULL;
    
    for (; addr; addr = addr->mNext) {
        char s[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&addr->mAddress, s, sizeof(s));
        
        /* Identify the mesh-local EID */
        if (otIp6IsAddressEqual(&addr->mAddress, otThreadGetMeshLocalEid(inst))) {
            LOG_INF("  %s (Mesh-Local EID - USE THIS)", s);
            ml_eid = &addr->mAddress;
        } else {
            LOG_INF("  %s", s);
        }
    }
    
    /* Print server configuration info */
    if (ml_eid) {
        char ml_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(ml_eid, ml_str, sizeof(ml_str));
        LOG_INF("");
        LOG_INF("=== SERVER ROLE READY ===");
        LOG_INF("  Resource: coap://[%s]:%d/distance", ml_str, COAP_PORT);
        LOG_INF("  Clients can observe this device using the address above");
        LOG_INF("");
    }
    
    /*
     * This is done on the shell now
     */
    /*
    LOG_INF("=== CLIENT ROLE - Connecting to remote server ===");
    k_sleep(K_SECONDS(2));
    const char *server_addr = coap_get_server_address();
    if (server_addr && strlen(server_addr) > 0) {
        coap_observe_server_by_address(server_addr, "distance");
        LOG_INF("OBSERVE request sent to remote server");
    }
    */
    
    LOG_INF("");
    LOG_INF("=== DEVICE FULLY OPERATIONAL ===");
    LOG_INF("  - SERVER: Listening for observe requests on /distance");
    LOG_INF("  - CLIENT: Ready to observe remote servers (currently disabled)");
    LOG_INF("  - Lua scripts: Send via UDP to execute periodically");
    LOG_INF("  - Status LEDs indicate activity");
    LOG_INF("");
    
    /* Start Lua execution thread */
    start_lua_execution_thread();
  
    /* Run OpenThread main loop (never returns) */
    openthread_run();
    
    return 0;
}
