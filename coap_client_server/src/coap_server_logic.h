/* CoAP Server Logic Header
 * 
 * Interface for CoAP server functionality and sensor data distribution
 */

#ifndef COAP_SERVER_LOGIC_H
#define COAP_SERVER_LOGIC_H

#include <stdint.h>
#include <openthread/instance.h>
#include "sensor_common.h"

/* Initialize the CoAP server logic
 * Sets up CoAP resources, sensor reading, and observer management
 * The server will automatically detect and initialize available sensors
 * 
 * @param inst OpenThread instance
 * @return 0 on success, negative error code otherwise
 */
int coap_server_init(otInstance *inst);

/* Get the current number of active observers
 * @return Number of registered observers
 */
int coap_server_get_observer_count(void);

/* Get the current OpenThread network time
 * @param time_us Output: network time in microseconds
 * @param status  Output: otNetworkTimeStatus as int
 *                (-1=unsynced, 0=resync needed, 1=synchronized)
 * @return 0 on success, negative error code otherwise
 */
int coap_server_get_network_time(uint64_t *time_us, int *status);

/* Get this device's most recent local (on-board) sensor reading
 * @param packet Output: copy of the latest locally-read sensor packet
 * @return 0 on success, -1 if no valid reading is available yet
 */
int coap_server_get_local_sensor(sensor_packet *packet);

#endif /* COAP_SERVER_LOGIC_H */
