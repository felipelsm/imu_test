/**
 * @file udp_test.c
 * @brief Simple UDP test module for debugging UDP connectivity
 * 
 * This module provides basic UDP send/receive functionality to verify
 * that OpenThread UDP is working correctly before testing Lua receiver.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <openthread/instance.h>
#include <openthread/udp.h>
#include <openthread/ip6.h>
#include <openthread/message.h>
#include <string.h>

LOG_MODULE_REGISTER(udp_test, LOG_LEVEL_INF);

#define UDP_TEST_PORT 12345

static otUdpSocket s_test_socket;
static otInstance *s_ot_instance = NULL;
static uint32_t s_packets_received = 0;
static uint32_t s_packets_sent = 0;

/**
 * UDP receive callback - just logs that we got something
 */
static void udp_test_receive_callback(void *aContext, otMessage *aMessage,
                                      const otMessageInfo *aMessageInfo)
{
    char buffer[128];
    uint16_t length = otMessageGetLength(aMessage) - otMessageGetOffset(aMessage);
    
    s_packets_received++;
    
    LOG_INF("=== UDP TEST: Packet #%u received! ===", s_packets_received);
    LOG_INF("  Length: %u bytes", length);
    LOG_INF("  From port: %u", aMessageInfo->mPeerPort);
    
    // Read the message content
    if (length > 0 && length < sizeof(buffer)) {
        otMessageRead(aMessage, otMessageGetOffset(aMessage), buffer, length);
        buffer[length] = '\0';
        LOG_INF("  Content: %s", buffer);
    }
    
    // Log the peer address
    char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&aMessageInfo->mPeerAddr, addr_str, sizeof(addr_str));
    LOG_INF("  From address: %s", addr_str);
    
    LOG_INF("=== End of packet ===");
}

/**
 * Initialize UDP test socket
 */
int udp_test_init(otInstance *instance)
{
    otError error;
    otSockAddr bind_addr;
    
    if (!instance) {
        LOG_ERR("Invalid OpenThread instance");
        return -EINVAL;
    }
    
    s_ot_instance = instance;
    
    // Initialize socket structure
    memset(&s_test_socket, 0, sizeof(s_test_socket));
    memset(&bind_addr, 0, sizeof(bind_addr));
    
    // Open UDP socket
    error = otUdpOpen(instance, &s_test_socket, udp_test_receive_callback, instance);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to open UDP socket: %d", error);
        return -EIO;
    }
    
    LOG_INF("UDP socket opened successfully");
    
    // Bind to port
    bind_addr.mPort = UDP_TEST_PORT;
    error = otUdpBind(instance, &s_test_socket, &bind_addr, OT_NETIF_THREAD);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to bind UDP socket to port %u: %d", UDP_TEST_PORT, error);
        otUdpClose(instance, &s_test_socket);
        return -EIO;
    }
    
    LOG_INF("UDP test socket bound to port %u", UDP_TEST_PORT);
    LOG_INF("Ready to receive UDP packets!");
    
    return 0;
}

/**
 * Send a test UDP message to a target address
 */
int udp_test_send(const char *target_addr, uint16_t target_port, const char *message)
{
    otError error;
    otMessage *msg;
    otMessageInfo msg_info;
    otIp6Address dest_addr;
    
    if (!s_ot_instance) {
        LOG_ERR("UDP test not initialized");
        return -EINVAL;
    }
    
    // Parse destination address
    error = otIp6AddressFromString(target_addr, &dest_addr);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Invalid IPv6 address: %s", target_addr);
        return -EINVAL;
    }
    
    // Create message
    msg = otUdpNewMessage(s_ot_instance, NULL);
    if (!msg) {
        LOG_ERR("Failed to allocate UDP message");
        return -ENOMEM;
    }
    
    // Append payload
    error = otMessageAppend(msg, message, strlen(message));
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to append message data: %d", error);
        otMessageFree(msg);
        return -EIO;
    }
    
    // Setup message info
    memset(&msg_info, 0, sizeof(msg_info));
    memcpy(&msg_info.mPeerAddr, &dest_addr, sizeof(otIp6Address));
    msg_info.mPeerPort = target_port;
    
    // Send message
    error = otUdpSend(s_ot_instance, &s_test_socket, msg, &msg_info);
    if (error != OT_ERROR_NONE) {
        LOG_ERR("Failed to send UDP message: %d", error);
        otMessageFree(msg);
        return -EIO;
    }
    
    s_packets_sent++;
    LOG_INF("UDP test packet #%u sent to [%s]:%u", s_packets_sent, target_addr, target_port);
    LOG_INF("  Content: %s", message);
    
    return 0;
}

/**
 * Get statistics
 */
void udp_test_get_stats(uint32_t *received, uint32_t *sent)
{
    if (received) *received = s_packets_received;
    if (sent) *sent = s_packets_sent;
}

/**
 * Close UDP test socket
 */
void udp_test_close(void)
{
    if (s_ot_instance) {
        otUdpClose(s_ot_instance, &s_test_socket);
        LOG_INF("UDP test socket closed");
        LOG_INF("Final stats - Received: %u, Sent: %u", s_packets_received, s_packets_sent);
    }
}
