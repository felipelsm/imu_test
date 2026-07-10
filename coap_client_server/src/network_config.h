/* OpenThread Network Configuration
 * 
 * Shared network configuration for CoAP client-server device
 * This device acts as both client and server on the same Thread network
 */

#ifndef NETWORK_CONFIG_H
#define NETWORK_CONFIG_H

#include <openthread/instance.h>
#include <openthread/dataset_ftd.h>
#include <openthread/ip6.h>
#include <openthread/netdata.h>
#include <stdio.h>
#include <string.h>

#define OT_NETWORK_NAME "OpenThread-728d"
#define OT_CHANNEL 15
#define OT_PAN_ID 0x728d

/* Border router net data (from `ot-ctl netdata show`)
 * OMR prefix   : fd73:b0a6:6e5d:1::/64   (off-mesh-routable, host-reachable)
 * NAT64 route  : fd73:b0a6:6e5d:2::/96
 * Mesh-local   : fd75:553d:e34c:671f::/64
 */
#define OT_OMR_PREFIX   "fd73:b0a6:6e5d:1::"
#define OT_NAT64_PREFIX "fd73:b0a6:6e5d:2::"

/* Static IP Address Configuration
 * DEVICE_ID comes from Kconfig (CONFIG_DEVICE_ID in prj.conf)
 * Each device gets a predictable, host-reachable OMR address:
 * Device 1: fd73:b0a6:6e5d:1::1
 * Device 2: fd73:b0a6:6e5d:1::2
 *
 * To build for different devices, edit prj.conf:
 * CONFIG_DEVICE_ID=1  (for Device 1)
 * CONFIG_DEVICE_ID=2  (for Device 2)
 */
#define DEVICE_ID CONFIG_DEVICE_ID

void setNetworkConfiguration(otInstance *aInstance)
{
    static char          aNetworkName[] = "OpenThread-728d";
    otOperationalDataset aDataset;
    memset(&aDataset, 0, sizeof(otOperationalDataset));
    /*
     * Fields that can be configured in otOperationDataset to override defaults:
     *     Network Name, Mesh Local Prefix, Extended PAN ID, PAN ID, Delay Timer,
     *     Channel, Channel Mask Page 0, Network Key, PSKc, Security Policy
     */
    aDataset.mActiveTimestamp.mSeconds             = 1;
    aDataset.mActiveTimestamp.mTicks               = 0;
    aDataset.mActiveTimestamp.mAuthoritative       = false;
    aDataset.mComponents.mIsActiveTimestampPresent = true;
    /* Set Channel to 15 */
    aDataset.mChannel                      = 15;
    aDataset.mComponents.mIsChannelPresent = true;
    /* Set Pan ID to 0x728d */
    aDataset.mPanId                      = (otPanId)0x728d;
    aDataset.mComponents.mIsPanIdPresent = true;
    /* Set Extended Pan ID to c41ecd4405994f64 */
    uint8_t extPanId[OT_EXT_PAN_ID_SIZE] = {0xc4, 0x1e, 0xcd, 0x44, 0x05, 0x99, 0x4f, 0x64};
    memcpy(aDataset.mExtendedPanId.m8, extPanId, sizeof(aDataset.mExtendedPanId));
    aDataset.mComponents.mIsExtendedPanIdPresent = true;
    /* Set network key to e01ed34730e0e5715008fc3b3c0b155f */
    uint8_t key[OT_NETWORK_KEY_SIZE] = {
        0xe0, 0x1e, 0xd3, 0x47,
        0x30, 0xe0, 0xe5, 0x71,
        0x50, 0x08, 0xfc, 0x3b,
        0x3c, 0x0b, 0x15, 0x5f
    };
    memcpy(aDataset.mNetworkKey.m8, key, sizeof(aDataset.mNetworkKey));
    aDataset.mComponents.mIsNetworkKeyPresent = true;
    /* Set Network Name to OpenThread-728d */
    size_t length = strlen(aNetworkName);
    assert(length <= OT_NETWORK_NAME_MAX_SIZE);
    memcpy(aDataset.mNetworkName.m8, aNetworkName, length);
    aDataset.mComponents.mIsNetworkNamePresent = true;
    /* Set Mesh Local Prefix to fd75:553d:e34c:671f::/64 */
    otIp6Address meshLocalPrefix;
    otIp6AddressFromString("fd75:553d:e34c:671f::", &meshLocalPrefix);
    memcpy(&aDataset.mMeshLocalPrefix.m8, meshLocalPrefix.mFields.m8, OT_MESH_LOCAL_PREFIX_SIZE);
    aDataset.mComponents.mIsMeshLocalPrefixPresent = true;
    /* Set Channel Mask to 0x07fff800 */
    aDataset.mChannelMask                      = 0x07fff800;
    aDataset.mComponents.mIsChannelMaskPresent = true;
    /* Set PSKc to 4f1f431d5cfb14eb2d97c639e92e984e */
    uint8_t pskc[OT_PSKC_MAX_SIZE] = {
        0x4f, 0x1f, 0x43, 0x1d,
        0x5c, 0xfb, 0x14, 0xeb,
        0x2d, 0x97, 0xc6, 0x39,
        0xe9, 0x2e, 0x98, 0x4e
    };
    memcpy(aDataset.mPskc.m8, pskc, sizeof(aDataset.mPskc));
    aDataset.mComponents.mIsPskcPresent = true;
    
    otError error = otDatasetSetActive(aInstance, &aDataset);
    if (error != OT_ERROR_NONE)
    {
        //printk("Failed to set active dataset: %d\n", error);
    }
    else
    {
        //printk("Active dataset applied successfully.\n");
    }
}

/**
 * Add a static IPv6 address to the device
 * Call this after Thread network is enabled and attached
 * 
 * @param aInstance OpenThread instance
 */
void setStaticIpAddress(otInstance *aInstance)
{
    otNetifAddress staticAddr;
    memset(&staticAddr, 0, sizeof(otNetifAddress));
    
    /* Build static address based on DEVICE_ID, using the border router's
     * OMR prefix so the address is routable/reachable from the host.
     * Device 1: fd73:b0a6:6e5d:1::1
     * Device 2: fd73:b0a6:6e5d:1::2
     */
    char addrString[40];
    snprintf(addrString, sizeof(addrString), "%s%d", OT_OMR_PREFIX, DEVICE_ID);
    
    otIp6AddressFromString(addrString, &staticAddr.mAddress);
    staticAddr.mPrefixLength = 64;
    staticAddr.mPreferred = true;
    staticAddr.mValid = true;
    
    otError error = otIp6AddUnicastAddress(aInstance, &staticAddr);
    if (error != OT_ERROR_NONE && error != OT_ERROR_ALREADY)
    {
        //printk("Failed to add static IP %s: %d\n", addrString, error);
    }
    else
    {
        //printk("Static IP assigned: %s\n", addrString);
    }
}

#endif /* NETWORK_CONFIG_H */
