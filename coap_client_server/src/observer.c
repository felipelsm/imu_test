/* Observer Manager Implementation */

#include "observer.h"
#include <zephyr/logging/log.h>
#include <string.h>

LOG_MODULE_REGISTER(observer_mgr, LOG_LEVEL_INF);

// For now I ll just assume I could only have MAX_OBSERVERS observers
static observer observers[MAX_OBSERVERS];
static int observer_count = 0;

/* Add a new observer or update existing one */
/* RFC 7641: The entry is keyed by the client endpoint and token.
 * If an entry with matching endpoint/token pair exists, the server
 * MUST NOT add a new entry but MUST update the existing one */
int observer_add(const otMessageInfo *client_info, const uint8_t *token, uint8_t token_len)
{
    /* Validate inputs */
    if (!client_info || !token || token_len == 0 || token_len > OT_COAP_MAX_TOKEN_LENGTH) {
        LOG_ERR("Invalid observer parameters");
        return -1;
    }

    /* Check if already observing (same client and token) */
    int existing = observer_find(&client_info->mPeerAddr, token, token_len);
    if (existing >= 0) {
        LOG_INF("Updated existing observer %d", existing);
        observers[existing].failure_count = 0;  /* Reset failures only */
        return existing;
    }
    
    /* Add new observer if space available */
    if (observer_count < MAX_OBSERVERS) {
        int idx = observer_count;
        memcpy(&observers[idx].client_info, client_info, sizeof(otMessageInfo));
        memcpy(observers[idx].token, token, token_len);
        observers[idx].token_len = token_len;
        observers[idx].observe_seq = 0;  /* Start at 0 for new observer */
        observers[idx].active = true;
        observers[idx].failure_count = 0;
        
        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(&client_info->mPeerAddr, addr_str, sizeof(addr_str));
        LOG_INF("Added observer %d from %s", idx, addr_str);
        
        observer_count++;
        return idx;
    }
    
    LOG_WRN("Max observers reached (%d)", MAX_OBSERVERS);
    return -1;
}

/* Find observer by address and token */
int observer_find(const otIp6Address *addr, const uint8_t *token, uint8_t token_len)
{
    for (int i = 0; i < observer_count; i++) {
        if (observers[i].active &&
            otIp6IsAddressEqual(&observers[i].client_info.mPeerAddr, addr) &&
            observers[i].token_len == token_len &&
            memcmp(observers[i].token, token, token_len) == 0) {
            return i;
        }
    }
    return -1;
}

/* Remove observer by client info */
void observer_remove(const otMessageInfo *client_info)
{
    for (int i = 0; i < observer_count; i++) {
        if (observers[i].active &&
            otIp6IsAddressEqual(&observers[i].client_info.mPeerAddr, 
                               &client_info->mPeerAddr)) {
            observer_remove_by_index(i);
            break;
        }
    }
}

/* Remove observer by index */
void observer_remove_by_index(int index)
{
    if (index < 0 || index >= observer_count) {
        return;
    }
    
    LOG_INF("Removing observer %d", index);
    observers[index].active = false;
    
    /* Compact array */
    if (index < observer_count - 1) {
        memmove(&observers[index], &observers[index + 1], 
               (observer_count - index - 1) * sizeof(observer));
    }
    observer_count--;
}

/* Get number of active observers */
int observer_get_count(void)
{
    return observer_count;
}

/* Get observer by index */
observer* observer_get(int index)
{
    if (index < 0 || index >= observer_count) {
        return NULL;
    }
    return &observers[index];
}

/* Handle RST message from observer */
void observer_handle_reset(const otMessageInfo *client_info, 
                          const uint8_t *token, 
                          uint8_t token_len)
{
    int idx = observer_find(&client_info->mPeerAddr, token, token_len);
    if (idx >= 0) {
        LOG_INF("Observer sent RST, removing");
        observer_remove_by_index(idx);
    }
}
