/* CoAP Client Logic Header
 * 
 * Interface for CoAP observe functionality and data processing
 * 
 * LED ASSIGNMENT (Combined Client-Server):
 * - LED1: Server data transmission (managed by server logic)
 * - LED2: Client data reception indicator (on when distance < threshold)
 * - LED3: Server status (managed by server logic)
 * - LED4: Client observation status (on when actively observing)
 */

#ifndef COAP_CLIENT_LOGIC_H
#define COAP_CLIENT_LOGIC_H

#include <openthread/instance.h>
#include <stdint.h>
#include <stdbool.h>
#include "sensor_common.h"

/* Initialize the CoAP client and observation logic
 * Must be called after OpenThread network is ready
 * 
 * @param inst OpenThread instance
 * @return 0 on success, negative error code otherwise
 */
int coap_client_init(otInstance *inst);

/* Observe a server by address and resource type
 * Supports up to 4 simultaneous servers
 * Each server gets a unique token for identification
 * 
 * @param address_str IPv6 address string (e.g., "fd00::1234")
 * @param resource Resource path (e.g., "sensor", "imu", "temp")
 * @return 0 on success, negative error code on failure
 * 
 * Example usage:
 *   coap_observe_server_by_address("fd46:85df:88c3:2f3a::2", "sensor");
 *   coap_observe_server_by_address("fd46:85df:88c3:2f3a::3", "imu");
 *   coap_observe_server_by_address("fd46:85df:88c3:2f3a::4", "temp");
 */
int coap_observe_server_by_address(const char *address_str, const char *resource);

/* Server observation info structure */
typedef struct {
    char address[64];
    char resource[32];
    uint8_t token;
    uint32_t packet_count;
    bool active;
} server_observation_info;

/* Get information about all active observations
 * @param info_array Array to fill with server info (must have space for MAX_SERVERS=4)
 * @param max_count Maximum number of entries in info_array
 * @return Number of active observations (0-4)
 * 
 * Example usage:
 *   server_observation_info servers[4];
 *   int count = coap_get_active_observations(servers, 4);
 *   for (int i = 0; i < count; i++) {
 *       LOG_INF("Server %d: %s/%s (token 0x%02X, %u packets)",
 *               i, servers[i].address, servers[i].resource, 
 *               servers[i].token, servers[i].packet_count);
 *   }
 */
int coap_get_active_observations(server_observation_info *info_array, int max_count);

/* Get the current sensor data statistics
 * @return Number of notifications received so far
 */
uint32_t coap_get_notification_count(void);

/* Get a thread-safe snapshot of current sensor packet
 * Safe to call from any thread - data is copied under mutex protection
 * 
 * @param packet Pointer to sensor_packet structure to fill
 * @return 0 on success, -1 if packet pointer is NULL
 * 
 * Example usage:
 *   sensor_packet current;
 *   if (coap_get_sensor_data(&current) == 0) {
 *       LOG_INF("Sensor: %s, timestamp: %u", 
 *               sensor_type_to_string(current.sensor_id), current.timestamp);
 *   }
 */
int coap_get_sensor_data(sensor_packet *packet);

/* Get sensor data from a specific server by IPv6 address
 * Safe to call from any thread - data is copied under mutex protection
 * 
 * @param address_str IPv6 address string (e.g., "fdfe:3250:ba48:eeff::1")
 * @param packet Pointer to sensor_packet structure to fill
 * @return 0 on success, -1 if not found or invalid parameters
 * 
 * Example usage:
 *   sensor_packet data;
 *   if (coap_get_sensor_data_by_address("fdfe:3250:ba48:eeff::1", &data) == 0) {
 *       LOG_INF("Sensor from server 1: %d mm", data.distance);
 *   }
 */
int coap_get_sensor_data_by_address(const char *address_str, sensor_packet *packet);

/* Get sensor data from a specific server by address AND resource
 * Use this when you have multiple sensors on the same device (same IP, different resources)
 * 
 * @param address_str IPv6 address string
 * @param resource Resource path (e.g., "sensor", "imu", "temp")
 * @param packet Pointer to sensor_packet structure to fill
 * @return 0 on success, -1 if not found
 * 
 * Example usage:
 *   // Same device, different sensors
 *   coap_get_sensor_data_by_resource("fd00::1", "sensor", &distance_data);
 *   coap_get_sensor_data_by_resource("fd00::1", "imu", &imu_data);
 */
int coap_get_sensor_data_by_resource(const char *address_str, const char *resource, sensor_packet *packet);

/* Reset observer notification state
 * Deregisters from the server and clears all local observation state
 * - Sends OBSERVE deregister request (OBSERVE=1) to server
 * - Clears sensor data buffer and statistics
 * - Resets observation flags
 * - Turns off client LEDs
 * 
 * Safe to call at any time, even if not currently observing
 */
void coap_reset_observer(void);

#endif /* COAP_CLIENT_LOGIC_H */
