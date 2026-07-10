#include "openthread_handler.h"
#include <zephyr/logging/log.h>
#include <zephyr/net/openthread.h>
#include <openthread/thread.h>
#include <openthread/coap.h>
#include <openthread/dataset.h>
#include <openthread/instance.h>
#include <openthread/message.h>
#include <openthread/ip6.h>
#include <string.h>
#include "sensor_data.h"
#include "coap_endpoints.h"
#include "sensor_parser.h"
#include "peer_data_store.h"

LOG_MODULE_REGISTER(openthread_handler, LOG_LEVEL_DBG);

/* External variables from main.c */
extern char g_sensor_server_addr[];
extern bool g_registered_with_server;
extern bool s_light_on;
extern bool s_motor_enabled;
extern int g_client_count;
extern imu_sensor_data_entry_t g_local_sensor_data;
extern char g_client_addresses[][OT_IP6_ADDRESS_STRING_SIZE];
extern bool sensor_buffer_push(const imu_sensor_data_entry_t *entry);
extern bool parse_imu_response(const char *response, imu_sensor_data_entry_t *out_data);

/* Forward declarations for internal functions */
static void start_coap_server(otInstance *inst);
static void add_client(const char *addr);

/* ========== NETWORK CONFIGURATION ========== */
void openthread_network_init(otInstance *aInstance)
{
    static char aNetworkName[] = "OpenThread-2b5a";
    otOperationalDataset aDataset;
    
    memset(&aDataset, 0, sizeof(aDataset));

    aDataset.mActiveTimestamp.mSeconds = 1;
    aDataset.mComponents.mIsActiveTimestampPresent = true;

    aDataset.mChannel = 11;
    aDataset.mComponents.mIsChannelPresent = true;

    aDataset.mPanId = (otPanId)0x2b5a;
    aDataset.mComponents.mIsPanIdPresent = true;

    uint8_t extPanId[OT_EXT_PAN_ID_SIZE] = {0x24,0x6c,0x96,0x68,0x96,0xc7,0x1d,0xb9};
    memcpy(aDataset.mExtendedPanId.m8, extPanId, sizeof(aDataset.mExtendedPanId));
    aDataset.mComponents.mIsExtendedPanIdPresent = true;

    uint8_t key[OT_NETWORK_KEY_SIZE] = {
        0xb3,0xe8,0x2a,0x1e, 0x82,0x73,0xe0,0xf2,
        0xd9,0x6c,0xa5,0xb2, 0xe4,0xe2,0x25,0xa8
    };
    memcpy(aDataset.mNetworkKey.m8, key, sizeof(aDataset.mNetworkKey));
    aDataset.mComponents.mIsNetworkKeyPresent = true;

    size_t length = strlen(aNetworkName);
    memcpy(aDataset.mNetworkName.m8, aNetworkName, length);
    aDataset.mComponents.mIsNetworkNamePresent = true;

    otIp6Address mlp;
    otIp6AddressFromString("fd58:b20:91f2:d94a::", &mlp);
    memcpy(aDataset.mMeshLocalPrefix.m8, mlp.mFields.m8, OT_MESH_LOCAL_PREFIX_SIZE);
    aDataset.mComponents.mIsMeshLocalPrefixPresent = true;

    otError error = otDatasetSetActive(aInstance, &aDataset);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Set active dataset failed: %d", error);
    } else {
        LOG_INF("OpenThread network configured");
    }

    error = otIp6SetEnabled(aInstance, true);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("IPv6 enable failed: %d", error);
    }
}

/**
 * @brief Add a static mesh-local IPv6 address for stable addressing
 * 
 * This creates a predictable IPv6 address that doesn't change across reboots.
 * The address format is: fd58:b20:91f2:d94a::DEVICE_ID
 * 
 * @param aInstance OpenThread instance
 * @param device_id Unique device identifier (e.g., 0x1000 for IMU, 0x2000 for LiDAR)
 */
void openthread_add_static_address(otInstance *aInstance, uint16_t device_id)
{
    otNetifAddress netifAddr;
    otIp6Address addr;
    
    // Create static address: fd58:b20:91f2:d94a::device_id
    memset(&addr, 0, sizeof(addr));
    addr.mFields.m8[0] = 0xfd;
    addr.mFields.m8[1] = 0x58;
    addr.mFields.m8[2] = 0x0b;
    addr.mFields.m8[3] = 0x20;
    addr.mFields.m8[4] = 0x91;
    addr.mFields.m8[5] = 0xf2;
    addr.mFields.m8[6] = 0xd9;
    addr.mFields.m8[7] = 0x4a;
    // Last 8 bytes for interface ID (device_id in the last 2 bytes)
    addr.mFields.m8[14] = (device_id >> 8) & 0xFF;
    addr.mFields.m8[15] = device_id & 0xFF;
    
    memset(&netifAddr, 0, sizeof(netifAddr));
    memcpy(&netifAddr.mAddress, &addr, sizeof(addr));
    netifAddr.mPrefixLength = 64;
    netifAddr.mPreferred = true;
    netifAddr.mValid = true;
    
    otError error = otIp6AddUnicastAddress(aInstance, &netifAddr);
    if (error != OT_ERROR_NONE && error != OT_ERROR_ALREADY) {
        LOG_ERR("Failed to add static address: %d", error);
    } else {
        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&addr, addr_str, sizeof(addr_str));
        LOG_INF("Static address assigned: %s", addr_str);
    }
}

/* ========== COAP SERVER ========== */
static otCoapResource sSensorDataResource = {
    .mUriPath = COAP_URI_SENSOR_DATA,
    .mHandler = handle_sensor_data,
    .mContext = NULL,
    .mNext = NULL,
};

static otCoapResource sSensorResource = {
    .mUriPath = COAP_URI_SENSOR,
    .mHandler = handle_sensor,
    .mContext = NULL,
    .mNext = NULL,
};

static void start_coap_server(otInstance *inst)
{
    otError err = otCoapStart(inst, COAP_DEFAULT_PORT);
    if (err != OT_ERROR_NONE && err != OT_ERROR_ALREADY) {
        LOG_ERR("CoAP start failed: %d", err);
    } else {
        otCoapAddResource(inst, &sSensorDataResource);  // CLIENT: receive data
        otCoapAddResource(inst, &sSensorResource);      // SERVER: send data
        LOG_INF("CoAP server ready on port %d", COAP_DEFAULT_PORT);
    }
}

void openthread_coap_server_start(otInstance *inst)
{
    start_coap_server(inst);
}

/* ========== CLIENT MANAGEMENT ========== */
static void add_client(const char *addr)
{
    if (g_client_count >= MAX_CLIENTS) {
        LOG_WRN("Maximum clients reached, cannot add: %s", addr);
        return;
    }
    
    for (int i = 0; i < g_client_count; i++) {
        if (strcmp(g_client_addresses[i], addr) == 0) {
            LOG_INF("Client already registered: %s", addr);
            return;
        }
    }
    
    strncpy(g_client_addresses[g_client_count], addr, OT_IP6_ADDRESS_STRING_SIZE - 1);
    g_client_addresses[g_client_count][OT_IP6_ADDRESS_STRING_SIZE - 1] = '\0';
    g_client_count++;
    LOG_INF("Added client %d: %s", g_client_count, addr);
    LOG_INF("=== CLIENTS REGISTERED ===");
    for (int i = 0; i < g_client_count; i++) {
        LOG_INF("  Client %d: %s", i + 1, g_client_addresses[i]);
    }
    LOG_INF("=========================");
}

/* ========== DATA PUSH ========== */
void openthread_push_sensor_data_to_clients(void)
{
    LOG_DBG("Push called: g_client_count=%d", g_client_count);
    if (g_client_count == 0) {
        LOG_DBG("No clients registered, skipping push");
        return;
    }

    otInstance *inst = openthread_get_default_instance();
    
    // Debug: Log what we're about to send
    LOG_DBG("Preparing to send IMU: yaw=%.2f° pitch=%.2f° roll=%.2f° valid=%d qr=%.4f",
            (double)g_local_sensor_data.euler_yaw,
            (double)g_local_sensor_data.euler_pitch,
            (double)g_local_sensor_data.euler_roll,
            g_local_sensor_data.valid,
            (double)g_local_sensor_data.quaternion_r);
    
    // Format IMU data using sensor_parser for consistency
    char payload[256];
    int len = sensor_parser_format_imu(&g_local_sensor_data, payload, sizeof(payload));
    
    if (len < 0) {
        LOG_ERR("Failed to format IMU data");
        return;
    }
    
    // Debug: Show the actual payload being sent
    LOG_DBG("Formatted payload (%d bytes): %s", len, payload);

    LOG_INF("Pushing IMU data to %d registered client(s)", g_client_count);
    for (int i = 0; i < g_client_count; i++) {
        otIp6Address dst;
        otError err = otIp6AddressFromString(g_client_addresses[i], &dst);
        if (err != OT_ERROR_NONE) {
            LOG_ERR("Invalid client address: %s", g_client_addresses[i]);
            continue;
        }

        otMessage *msg = otCoapNewMessage(inst, NULL);
        if (!msg) {
            LOG_ERR("No buffers for push to client %d", i);
            continue;
        }

        otCoapMessageInit(msg, OT_COAP_TYPE_NON_CONFIRMABLE, OT_COAP_CODE_PUT);
        
        const uint8_t token = 0xDD;
        otCoapMessageSetToken(msg, &token, 1);

        if ((err = otCoapMessageAppendUriPathOptions(msg, COAP_URI_SENSOR_DATA)) != OT_ERROR_NONE ||
            (err = otCoapMessageSetPayloadMarker(msg)) != OT_ERROR_NONE ||
            (err = otMessageAppend(msg, payload, (uint16_t)len)) != OT_ERROR_NONE) {
            LOG_ERR("Payload prep failed: %d", err);
            otMessageFree(msg);
            continue;
        }

        otMessageInfo info;
        memset(&info, 0, sizeof(info));
        info.mPeerPort = COAP_DEFAULT_PORT;
        info.mPeerAddr = dst;
        info.mSockAddr = *otThreadGetMeshLocalEid(inst);

        err = otCoapSendRequest(inst, msg, &info, NULL, NULL);
        if (err != OT_ERROR_NONE) {
            LOG_ERR("Failed to push to client %d: %d", i, err);
            otMessageFree(msg);
        } else {
            LOG_DBG("Pushed IMU data to client %d: yaw=%.2f°", i, (double)g_local_sensor_data.euler_yaw);
        }
    }
}

/* ========== CLIENT REGISTRATION ========== */
void openthread_register_with_server(void)
{
    const char *server_addr = g_sensor_server_addr;
    
    if (strlen(server_addr) == 0) {
        LOG_ERR("Server address not set");
        return;
    }
    
    LOG_INF("Registering with server: %s", server_addr);
    
    otInstance *inst = openthread_get_default_instance();
    otError err;
    otIp6Address dst;
    
    if ((err = otIp6AddressFromString(server_addr, &dst)) != OT_ERROR_NONE) {
        LOG_ERR("Invalid server address: %s", server_addr);
        return;
    }

    otMessage *msg = otCoapNewMessage(inst, NULL);
    if (!msg) {
        LOG_ERR("No buffers for registration");
        return;
    }

    otCoapMessageInit(msg, OT_COAP_TYPE_CONFIRMABLE, OT_COAP_CODE_POST);
    
    const uint8_t token = 0xEE;
    otCoapMessageSetToken(msg, &token, 1);

    if ((err = otCoapMessageAppendUriPathOptions(msg, COAP_URI_SENSOR)) != OT_ERROR_NONE) {
        LOG_ERR("Failed to append URI path");
        otMessageFree(msg);
        return;
    }

    otMessageInfo info;
    memset(&info, 0, sizeof(info));
    info.mPeerPort = COAP_DEFAULT_PORT;
    info.mPeerAddr = dst;
    info.mSockAddr = *otThreadGetMeshLocalEid(inst);

    err = otCoapSendRequest(inst, msg, &info, NULL, NULL);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Registration request failed: %d", err);
        otMessageFree(msg);
    } else {
        g_registered_with_server = true;
        LOG_INF("Registration request sent successfully");
    }
}

/* ========== COAP HANDLERS ========== */

/* CLIENT: Receive sensor data from peer */
void handle_sensor_data(void *aContext, otMessage *aMessage, const otMessageInfo *aInfo)
{
    ARG_UNUSED(aContext);
    ARG_UNUSED(aInfo);
    
    otCoapCode reqCode = otCoapMessageGetCode(aMessage);
    
    if (reqCode != OT_COAP_CODE_PUT) {
        LOG_WRN("Unexpected CoAP method for /sensordata: %d", reqCode);
        return;
    }
    
    uint16_t offset = otMessageGetOffset(aMessage);
    uint16_t total = otMessageGetLength(aMessage);
    uint16_t plen = (total > offset) ? (total - offset) : 0;
    
    char payload[512] = {0};
    if (plen > 0) {
        if (plen >= sizeof(payload)) plen = sizeof(payload) - 1;
        otMessageRead(aMessage, offset, payload, plen);
    }

    // Detect sensor type and parse accordingly
    sensor_type_t sensor_type = sensor_parser_detect_type(payload);
    
    if (sensor_type == SENSOR_TYPE_IMU) {
        // Received IMU data from another IMU device (peer-to-peer IMU communication)
        imu_sensor_data_entry_t imu_data;
        if (sensor_parser_parse_imu(payload, &imu_data)) {
            peer_data_store_push_imu(&imu_data);  // Store peer IMU data separately
            LOG_INF("Received peer IMU data: yaw=%.2f° (peer buffer: %u)", 
                    (double)imu_data.euler_yaw, peer_data_store_get_imu_count());
        }
    } else if (sensor_type == SENSOR_TYPE_LIDAR) {
        // Received LiDAR data from LiDAR device (this is what we want for motor control)
        lidar_sensor_data_entry_t lidar_data;
        if (sensor_parser_parse_lidar(payload, &lidar_data)) {
            peer_data_store_push_lidar(&lidar_data);  // Store peer LiDAR data for motor control
            LOG_INF("Received peer LiDAR data: distance=%u mm (peer buffer: %u)", 
                    lidar_data.distance_mm, peer_data_store_get_lidar_count());
        }
    } else {
        LOG_WRN("Unknown sensor type in received data");
    }
}

/* SERVER: Handle client registration and data requests */
void handle_sensor(void *aContext, otMessage *aMessage, const otMessageInfo *aInfo)
{
    ARG_UNUSED(aContext);
    otInstance *inst = openthread_get_default_instance();

    char client_addr[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&aInfo->mPeerAddr, client_addr, sizeof(client_addr));

    otCoapCode reqCode = otCoapMessageGetCode(aMessage);
    
    LOG_INF("Received %s on /sensor from %s", 
           (reqCode == OT_COAP_CODE_POST) ? "registration" :
           (reqCode == OT_COAP_CODE_GET) ? "data request" : "request",
           client_addr);

    if (reqCode == OT_COAP_CODE_POST) {
        // Client registration
        add_client(client_addr);
        
        otCoapType rspType = (otCoapMessageGetType(aMessage) == OT_COAP_TYPE_CONFIRMABLE)
                             ? OT_COAP_TYPE_ACKNOWLEDGMENT : OT_COAP_TYPE_NON_CONFIRMABLE;
        
        otMessage *rsp = otCoapNewMessage(inst, NULL);
        if (rsp) {
            otError err = otCoapMessageInitResponse(rsp, aMessage, rspType, OT_COAP_CODE_CREATED);
            if (err == OT_ERROR_NONE) {
                const char *reply = "registered";
                otCoapMessageSetPayloadMarker(rsp);
                otMessageAppend(rsp, reply, (uint16_t)strlen(reply));
                
                otMessageInfo info = *aInfo;
                err = otCoapSendResponse(inst, rsp, &info);
                if (err != OT_ERROR_NONE) {
                    LOG_ERR("Failed to send registration response: %d", err);
                    otMessageFree(rsp);
                }
            } else {
                otMessageFree(rsp);
            }
        }
    } else if (reqCode == OT_COAP_CODE_GET) {
        // Return current local sensor data
        otCoapType rspType = (otCoapMessageGetType(aMessage) == OT_COAP_TYPE_CONFIRMABLE)
                             ? OT_COAP_TYPE_ACKNOWLEDGMENT : OT_COAP_TYPE_NON_CONFIRMABLE;

        otMessage *rsp = otCoapNewMessage(inst, NULL);
        if (rsp) {
            otError err = otCoapMessageInitResponse(rsp, aMessage, rspType, OT_COAP_CODE_CONTENT);
            if (err == OT_ERROR_NONE) {
                // Format IMU data using sensor_parser
                char payload[256];
                int len = sensor_parser_format_imu(&g_local_sensor_data, payload, sizeof(payload));
                
                if (len > 0) {
                    otCoapMessageSetPayloadMarker(rsp);
                    otMessageAppend(rsp, payload, (uint16_t)len);
                }
                
                otMessageInfo info = *aInfo;
                err = otCoapSendResponse(inst, rsp, &info);
                if (err != OT_ERROR_NONE) {
                    otMessageFree(rsp);
                }
            } else {
                otMessageFree(rsp);
            }
        }
    }
}
