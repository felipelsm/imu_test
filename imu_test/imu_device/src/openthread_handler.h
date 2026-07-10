#ifndef OPENTHREAD_HANDLER_H
#define OPENTHREAD_HANDLER_H

#include <openthread/thread.h>
#include <openthread/coap.h>
#include <openthread/instance.h>
#include "sensor_data.h"

/* Constants */
#define MAX_CLIENTS 4

/* External functions from main.c */
extern bool parse_imu_response(const char *payload, imu_sensor_data_entry_t *data);
extern bool sensor_buffer_push(const imu_sensor_data_entry_t *entry);

/* External variables from main.c */
extern imu_sensor_data_entry_t g_local_sensor_data;
extern char g_client_addresses[MAX_CLIENTS][OT_IP6_ADDRESS_STRING_SIZE];

/* Initialize OpenThread network with predefined configuration */
void openthread_network_init(otInstance *aInstance);

/* Add a static mesh-local IPv6 address for stable addressing */
void openthread_add_static_address(otInstance *aInstance, uint16_t device_id);

/* Start CoAP server and register resources */
void openthread_coap_server_start(otInstance *inst);

/* Register client with sensor server */
void openthread_register_with_server(void);

/* Push sensor data to all registered clients */
void openthread_push_sensor_data_to_clients(void);

/* CoAP message handlers */
void handle_sensor_data(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo);
void handle_sensor(void *aContext, otMessage *aMessage, const otMessageInfo *aMessageInfo);

#endif /* OPENTHREAD_HANDLER_H */
