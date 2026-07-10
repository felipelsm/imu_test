/* CoAP Endpoints Interface
 * Defines the CoAP endpoints used for IMU sensor communication
 */

#ifndef COAP_ENDPOINTS_H
#define COAP_ENDPOINTS_H

/* CoAP resource URIs */
#define COAP_URI_SENSOR         "sensor"      // IMU sensor registration and data requests
#define COAP_URI_SENSOR_DATA    "sensordata"  // IMU sensor data push endpoint
#define COAP_URI_MOTOR_CONTROL  "motor"       // Motor control endpoint

/* CoAP port */
#ifndef COAP_DEFAULT_PORT
#define COAP_DEFAULT_PORT 5683
#endif

#endif /* COAP_ENDPOINTS_H */