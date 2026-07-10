/* CoAP Server Logic
 *
 * Handles all CoAP server functionality:
 * - Resource registration (/distance)
 * - Observer management (add/remove clients)
 * - Sensor data reading (VL53L0X)
 * - Notification distribution to all observers
 * - LED status indication
 * 
 * LED ASSIGNMENT (Combined Client-Server):
 * - LED1: Server data transmission indicator (blinks when sending notifications)
 * - LED2: Client data reception indicator (managed by client logic)
 * - LED3: Server status / observer count
 * - LED4: Client status (managed by client logic)
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <dk_buttons_and_leds.h>
#include <string.h>
#include <stdio.h>

#include <openthread/instance.h>
#include <openthread/thread.h>
#include <openthread/ip6.h>
#include <openthread/coap.h>
#include <openthread/network_time.h>
#include <openthread.h>  /* zephyr OT module: openthread_mutex_lock/unlock */

#include "coap_server_logic.h"
#include "observer.h"
#include "distance_sensor.h"
#include "sensor_common.h"

LOG_MODULE_REGISTER(coap_server_logic, LOG_LEVEL_INF);

/* ========== CONFIGURATION ========== */
#define COAP_PORT 5683
#define SERVER_TX_LED DK_LED1      /* Server transmit indicator */
#define SERVER_STATUS_LED DK_LED3  /* Server status (observers) */
#define SENSOR_READ_INTERVAL_MS 1000

/* Content-Format for binary sensor data */
#define OT_COAP_FORMAT_APPLICATION_OCTET_STREAM 42

/* ========== STATE VARIABLES ========== */

/* Current sensor packet (binary format) */
static sensor_packet current_packet;
static sensor_packet previous_packet;  /* Track previous reading */

static const struct device *sensor_device = NULL;
static otCoapResource sensor_resource;
static otInstance *ot_instance = NULL;

/* Synchronization: sensor thread waits for initialization to complete */
K_SEM_DEFINE(init_sem, 0, 1);

/* ========== NOTIFICATION FUNCTIONS ========== */

/* Why: Send notification to all observers
 * What it does: Creates binary packet and sends it to all registered clients
 */
static void send_notification(void)
{
    int count = observer_get_count();
    
    if (count == 0) {
        return;  // No observers
    }
    
    /* Verify we have valid data to send */
    if (!sensor_packet_is_valid(&current_packet)) {
        LOG_WRN("Cannot send notification - invalid sensor packet");
        return;
    }
    
    LOG_INF("Notifying %d observer(s)...", count);

    /* Calculate packet size to send (header + actual data) */
    size_t packet_size = 8 + current_packet.data_len;  // magic(2) + id(1) + timestamp(4) + len(1) + data

    /* Send to each observer */
    for (int i = 0; i < count; i++) {
        observer *obs = observer_get(i);
        if (!obs || !obs->active) {
            LOG_WRN("Observer %d not active, skipping", i);
            continue;
        }
        
        /* Log observer address */
        char obs_addr[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&obs->client_info.mPeerAddr, obs_addr, sizeof(obs_addr));
        
        /* Create notification message */
        otMessage *notification = otCoapNewMessage(ot_instance, NULL);
        if (!notification) {
            LOG_ERR("Failed to allocate notification for observer %d", i);
            continue;
        }

        /* Initialize as NON-CONFIRMABLE notification with 2.05 Content */
        otCoapMessageInit(notification,
                          OT_COAP_TYPE_NON_CONFIRMABLE,
                          OT_COAP_CODE_CONTENT);

        /* Echo the original observe token so the client can match notifications */
        otError err_token = otCoapMessageSetToken(notification, obs->token, obs->token_len);
        if (err_token != OT_ERROR_NONE) {
            LOG_ERR("Failed to set token for observer %d (len=%u, err=%d)",
                    i, obs->token_len, err_token);
            otMessageFree(notification);
            continue;
        }

        if (obs->token_len > 0) {
            LOG_INF("Observer %d token len=%u first=0x%02x", i, obs->token_len, obs->token[0]);
        } else {
            LOG_WRN("Observer %d has zero-length token", i);
        }

        /* Add Observe option with incrementing sequence number */
        obs->observe_seq++;
        otError err_observe = otCoapMessageAppendObserveOption(notification, obs->observe_seq);
        if (err_observe != OT_ERROR_NONE) {
            LOG_ERR("Failed to append Observe option for observer %d (seq=%u, err=%d)",
                    i, obs->observe_seq, err_observe);
            otMessageFree(notification);
            /* Roll back seq so we do not skip values after a failure */
            obs->observe_seq--;
            continue;
        }

        /* Add Content-Format option for binary data */
        otError err_format = otCoapMessageAppendContentFormatOption(notification,
                                                                    OT_COAP_FORMAT_APPLICATION_OCTET_STREAM);
        if (err_format != OT_ERROR_NONE) {
            LOG_ERR("Failed to append content format for observer %d (err=%d)", i, err_format);
            otMessageFree(notification);
            obs->observe_seq--;
            continue;
        }
        
        /* Add payload marker */
        otError err_marker = otCoapMessageSetPayloadMarker(notification);
        if (err_marker != OT_ERROR_NONE) {
            LOG_ERR("Failed to set payload marker for observer %d (err=%d)", i, err_marker);
            otMessageFree(notification);
            obs->observe_seq--;
            continue;
        }

        /* Append binary sensor packet */
        otError err_append = otMessageAppend(notification, &current_packet, packet_size);
        if (err_append != OT_ERROR_NONE) {
            LOG_ERR("Failed to append payload for observer %d (size=%zu, err=%d)",
                    i, packet_size, err_append);
            otMessageFree(notification);
            obs->observe_seq--;
            continue;
        }
        
        /* Send notification */
        otError err = otCoapSendResponse(ot_instance, notification, &obs->client_info);

        if (err != OT_ERROR_NONE) {
            LOG_ERR("Failed to send to observer %d: %d", i, err);
            otMessageFree(notification);
            
            /* Remove observer after multiple failures */
            if (++obs->failure_count > MAX_FAILURES) {
                LOG_WRN("Removing unresponsive observer %d", i);
                observer_remove_by_index(i);
                i--;  /* Adjust index after removal */
                count--;
            }
        } else {
            obs->failure_count = 0;  /* Reset on success */
            LOG_DBG("Observer %d notified (seq=%u)", i, obs->observe_seq);
        }
        LOG_INF("Sending notification to %s:%d (%zu bytes)", 
                obs_addr, obs->client_info.mPeerPort, packet_size);
    }
    
    // Notification sent - blink LED
    dk_set_led_on(SERVER_TX_LED);
    k_sleep(K_MSEC(50));
    dk_set_led_off(SERVER_TX_LED);
}

/* ========== COAP REQUEST HANDLERS ========== */

/* Why: Client sends GET with Observe to /distance
 * What it does: Reply with current data and add client to observer list
 */
static void handle_sensor_request(void *context, otMessage *message,
                                   const otMessageInfo *info)
{
    (void)context;

    LOG_INF("RECEIVED REQUEST TO /distance");

    /* Log who's requesting */
    char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&info->mPeerAddr, addr_str, sizeof(addr_str));
    LOG_INF("Request from: %s", addr_str);
    
    uint32_t observe_val = 0;
    bool is_observe = false;
    
    /* Check if this is an observe request using option iterator */
    // Client should have added Observe option in the request if they want notifications
    otCoapOptionIterator iterator;
    otError err = otCoapOptionIteratorInit(&iterator, message);
    
    if (err == OT_ERROR_NONE) {
        const otCoapOption *option = otCoapOptionIteratorGetFirstOptionMatching(&iterator, 
                                                                                OT_COAP_OPTION_OBSERVE);
        if (option != NULL) {
            uint64_t value;
            if (otCoapOptionIteratorGetOptionUintValue(&iterator, &value) == OT_ERROR_NONE) {
                observe_val = (uint32_t)value;
                is_observe = true;
                
                LOG_INF("Observe option found: %u", observe_val);
                
                if (observe_val == 0) {
                    /* Register observer */
                    uint8_t token_len = otCoapMessageGetTokenLength(message);
                    const uint8_t *token = otCoapMessageGetToken(message);
                    
                    int idx = observer_add(info, token, token_len);
                    if (idx >= 0) {
                        LOG_INF("Observer %d registered from %s (total: %d)", 
                               idx, addr_str, observer_get_count());
                        
                        /* Update status LED based on observer count */
                        dk_set_led_on(SERVER_STATUS_LED);
                    }
                    
                } else if (observe_val == 1) {
                    /* Deregister observer - RFC 7641 Section 3.6
                     * "A client that is no longer interested in receiving notifications 
                     * for a resource can simply forget the observation."
                     * 
                     * The client sends GET with Observe=1 to explicitly deregister.
                     * We match by token primarily, since the source address may differ
                     * from registration (Thread mesh can use different address types).
                     */
                    uint8_t token_len = otCoapMessageGetTokenLength(message);
                    const uint8_t *token = otCoapMessageGetToken(message);
                    
                    int idx = observer_find(&info->mPeerAddr, token, token_len);
                    if (idx >= 0) {
                        observer_remove_by_index(idx);
                        LOG_INF("Observer %d deregistered (token match)", idx);
                    } else {
                        LOG_WRN("Deregister request but observer not found (token mismatch?)");
                    }
                    
                    /* Update status LED */
                    if (observer_get_count() == 0) {
                        dk_set_led_off(SERVER_STATUS_LED);
                    }
                }
            }
        } else {
            LOG_INF("No Observe option in request");
        }
    } else {
        LOG_ERR("Failed to initialize option iterator: %d", err);
    }
    
    /* Create response */
    otMessage *response = otCoapNewMessage(ot_instance, NULL);
    if (!response) {
        LOG_ERR("Failed to allocate response");
        return;
    }
    
    /* Initialize response based on request type */
    otCoapType responseType = (otCoapMessageGetType(message) == OT_COAP_TYPE_CONFIRMABLE)
                              ? OT_COAP_TYPE_ACKNOWLEDGMENT
                              : OT_COAP_TYPE_NON_CONFIRMABLE;
    
    err = otCoapMessageInitResponse(response, message,
                                    responseType, OT_COAP_CODE_CONTENT);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Init response failed");
        otMessageFree(response);
        return;
    }
    
    /* Add Observe option if this is an observe registration */
    if (is_observe && observe_val == 0) {
        err = otCoapMessageAppendObserveOption(response, 0);  /* Initial sequence */
        if (err != OT_ERROR_NONE) {
            LOG_WRN("Failed to add Observe option");
        }
    }
    
    /* Add Content-Format for binary data */
    otCoapMessageAppendContentFormatOption(response, OT_COAP_FORMAT_APPLICATION_OCTET_STREAM);
    
    /* Verify we have valid packet data */
    if (!sensor_packet_is_valid(&current_packet)) {
        LOG_WRN("No valid sensor data available yet");
        /* Send empty response */
        otCoapMessageSetPayloadMarker(response);
        err = otCoapSendResponse(ot_instance, response, info);
        if (err != OT_ERROR_NONE) {
            LOG_ERR("Failed to send response");
            otMessageFree(response);
        }
        return;
    }
    
    /* Calculate packet size */
    size_t packet_size = 8 + current_packet.data_len;
    
    /* Add payload marker */
    otCoapMessageSetPayloadMarker(response);
    
    /* Add binary packet to response */
    err = otMessageAppend(response, &current_packet, packet_size);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to append payload");
        otMessageFree(response);
        return;
    }
    
    /* Send response */
    LOG_INF("Sending response back to client...");
    err = otCoapSendResponse(ot_instance, response, info);
    if (err != OT_ERROR_NONE) {
        LOG_ERR("Failed to send response");
        otMessageFree(response);
        return;
    }
    
    LOG_INF("Response sent successfully!");
}

/* ========== SENSOR THREAD ========== */

/* Sensor reading loop */
static void sensor_thread(void)
{
    LOG_INF("Sensor thread started");
    
    /* Wait for coap_server_init() to complete and set sensor_device */
    LOG_INF("Waiting for server initialization...");
    k_sem_take(&init_sem, K_FOREVER);
    
    /* Initialize packets */
    memset(&current_packet, 0, sizeof(current_packet));
    memset(&previous_packet, 0, sizeof(previous_packet));
    
    /* Check if sensor is available */
    if (!sensor_device) {
        LOG_WRN("No sensor configured - sensor thread will not read data");
        LOG_INF("Server will still accept observer registrations");
        /* Keep thread alive but do nothing */
        while (1) {
            k_sleep(K_SECONDS(60));
        }
        return;
    }
    
    LOG_INF("Sensor available - starting data collection");
    
    uint32_t log_count = 0;
    
    while (1) {
        /* Read sensor using the driver - it handles all sensor-specific logic */
        int ret = read_distance_sensor(sensor_device, &current_packet);
        if (ret != 0) {
            /* Mark packet as invalid on error */
            current_packet.magic = 0;
            LOG_ERR("Failed to read sensor: %d", ret);
        }
        
        /* Only send notification if we have valid data */
        if (sensor_packet_is_valid(&current_packet)) {
            /* Compare packets to detect changes */
            bool data_changed = false;
            
            if (sensor_packet_is_valid(&previous_packet)) {
                /* Both packets valid - compare the data payload */
                if (current_packet.data_len == previous_packet.data_len) {
                    data_changed = (memcmp(current_packet.data, previous_packet.data, 
                                          current_packet.data_len) != 0);
                } else {
                    data_changed = true;  /* Different data lengths */
                }
            } else {
                data_changed = true;  /* First valid reading */
            }
            
            if (data_changed) {
                /* Log the actual data being sent */
                // LOG_INF("Sending notification: sensor=%s (%d), %u bytes", 
                //        sensor_type_to_string(current_packet.sensor_id),
                //        current_packet.sensor_id,
                //        current_packet.data_len);
                
                /* For distance sensor, log the distance value */
                if (current_packet.sensor_id == SENSOR_TYPE_DISTANCE && 
                    current_packet.data_len >= 2) {
                    uint16_t distance_mm;
                    memcpy(&distance_mm, current_packet.data, sizeof(uint16_t));
                    LOG_INF("Distance: %u mm", distance_mm);
                }
                
                send_notification();
                
                /* Update previous data */
                previous_packet = current_packet;
            }
            
            /* Log occasionally (every 30 seconds) */
            if (++log_count >= 30) {
                LOG_INF("Sensor active: type=%s, %u bytes (observers: %d)", 
                       sensor_type_to_string(current_packet.sensor_id),
                       current_packet.data_len, 
                       observer_get_count());
                log_count = 0;
            }
        }
        
        /* Wait before next reading */
        k_sleep(K_MSEC(SENSOR_READ_INTERVAL_MS));
    }
}

// Run a thread for sensor reading
// A thread can be declared at compile time by calling K_THREAD_DEFINE.
// Observe that the macro defines the stack area, control block, and thread id variables automatically.
// Priority 7 for application thread
K_THREAD_DEFINE(sensor_tid, 2048, sensor_thread, NULL, NULL, NULL, 7, 0, 0);

/* ========== PUBLIC API FUNCTIONS ========== */

int coap_server_init(otInstance *inst)
{
    if (!inst) {
        LOG_ERR("Invalid OpenThread instance");
        return -1;
    }
    
    ot_instance = inst;
    
    /* Initialize sensor - auto-detect if available */
    sensor_device = NULL;
#ifdef CONFIG_VL53L0X
    sensor_device = DEVICE_DT_GET_ANY(st_vl53l0x);
    if (sensor_device && device_is_ready(sensor_device)) {
        LOG_INF("VL53L0X sensor detected and ready");
    } else {
        LOG_WRN("VL53L0X sensor configured but not available");
        sensor_device = NULL;
    }
#else
    LOG_INF("No sensor configured - server will run without sensor data");
#endif
    
    /* Initialize LEDs (only server-specific LEDs) */
    /* Note: dk_leds_init() may already be called by client logic */
    static bool leds_initialized = false;
    if (!leds_initialized) {
        if (dk_leds_init() != 0) {
            LOG_ERR("LED init failed");
            return -1;
        }
        leds_initialized = true;
    }
    dk_set_led_off(SERVER_TX_LED);
    dk_set_led_off(SERVER_STATUS_LED);
    
    /* Start CoAP server */
    LOG_INF("Starting CoAP server...");
    otError err = otCoapStart(inst, COAP_PORT);
    if (err != OT_ERROR_NONE && err != OT_ERROR_ALREADY) {
        LOG_ERR("CoAP start failed: %d", err);
        return -1;
    }
    
    /* Register /distance resource */
    memset(&sensor_resource, 0, sizeof(sensor_resource));
    sensor_resource.mUriPath = "distance";
    sensor_resource.mHandler = handle_sensor_request;
    sensor_resource.mContext = NULL;
    
    otCoapAddResource(inst, &sensor_resource);
    LOG_INF("*** /distance resource registered - waiting for requests ***");
    
    /* Signal sensor thread that initialization is complete */
    k_sem_give(&init_sem);
    
    if (sensor_device) {
        LOG_INF("CoAP server initialization complete with sensor");
    } else {
        LOG_INF("CoAP server initialization complete without sensor");
    }
    
    return 0;
}

int coap_server_get_observer_count(void)
{
    return observer_get_count();
}

int coap_server_get_local_sensor(sensor_packet *packet)
{
    if (!packet) {
        return -1;
    }
    if (!sensor_packet_is_valid(&current_packet)) {
        return -1;
    }
    *packet = current_packet;
    return 0;
}

int coap_server_get_network_time(uint64_t *time_us, int *status)
{
    if (!ot_instance) {
        return -ENODEV;
    }
    uint64_t t = 0;
    openthread_mutex_lock();
    otNetworkTimeStatus s = otNetworkTimeGet(ot_instance, &t);
    openthread_mutex_unlock();
    *time_us = t;
    *status  = (int)s;
    return 0;
}
