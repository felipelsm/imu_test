/* Observer for CoAP Observe
 *
 * This file is for managing the registration and notification of observers
 * for CoAP resources. This is a work around implementation since OpenThread
 * doesnt have built-in observer resource support.
 */

#ifndef OBSERVER
#define OBSERVER

#include <openthread/coap.h>
#include <openthread/ip6.h>

/* Maximum number of simultaneous observers */
#define MAX_OBSERVERS 5
#define MAX_FAILURES 3

/* Structure to track observers
 * peer_info is the peer ip address and port of the client
 * token for matching the observe request as server must echo this for every notification
 * observe_seq is the sequence number for notifications so client can track data freshness
 * The value of the Observe Option is a variable-length unsigned integer...
 * When included in a notification, the Observe Option identifies the notification
 * message within the sequence of notifications and serves to establish an ordering among them */
typedef struct {
    otMessageInfo client_info;
    uint8_t token[OT_COAP_MAX_TOKEN_LENGTH];
    uint8_t token_len;
    uint32_t observe_seq;
    uint8_t failure_count;
    bool active;
} observer;

/* Observer management functions */
int observer_add(const otMessageInfo *client_info, const uint8_t *token, uint8_t token_len);
int observer_find(const otIp6Address *addr, const uint8_t *token, uint8_t token_len);
void observer_remove(const otMessageInfo *client_info);
void observer_remove_by_index(int index);
int observer_get_count(void);
observer* observer_get(int index);
void observer_handle_reset(const otMessageInfo *client_info, const uint8_t *token, uint8_t token_len);

#endif 
