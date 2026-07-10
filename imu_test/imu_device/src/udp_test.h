/**
 * @file udp_test.h
 * @brief Simple UDP test module header
 */

#ifndef UDP_TEST_H
#define UDP_TEST_H

#include <openthread/instance.h>
#include <stdint.h>

/**
 * @brief Initialize UDP test receiver
 * 
 * Opens a UDP socket on port 12345 for testing basic UDP functionality
 * 
 * @param instance OpenThread instance
 * @return 0 on success, negative error code on failure
 */
int udp_test_init(otInstance *instance);

/**
 * @brief Send a test UDP message
 * 
 * @param target_addr IPv6 address string (e.g., "fd58:b20:91f2:d94a::1")
 * @param target_port Destination port
 * @param message Text message to send
 * @return 0 on success, negative error code on failure
 */
int udp_test_send(const char *target_addr, uint16_t target_port, const char *message);

/**
 * @brief Get UDP test statistics
 * 
 * @param received Pointer to store received packet count (can be NULL)
 * @param sent Pointer to store sent packet count (can be NULL)
 */
void udp_test_get_stats(uint32_t *received, uint32_t *sent);

/**
 * @brief Close UDP test socket
 */
void udp_test_close(void);

#endif /* UDP_TEST_H */
