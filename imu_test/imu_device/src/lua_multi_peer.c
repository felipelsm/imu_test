/* Lua Bindings for Multi-Peer Data Store
 * 
 * Provides Lua functions to access data from multiple simultaneous peer devices
 */

#include "lua.h"
#include "lauxlib.h"
#include "multi_peer_store.h"
#include <zephyr/logging/log.h>
#include <stdio.h>

LOG_MODULE_REGISTER(lua_multi_peer, LOG_LEVEL_DBG);

/* Register a peer device
 * Usage: peer_id = register_peer("fd11:22::device:address")
 * Returns: peer_id (0-7) on success, nil on failure
 */
static int lua_register_peer(lua_State *L)
{
    const char *address = luaL_checkstring(L, 1);
    
    int peer_id = multi_peer_register(address);
    
    if (peer_id >= 0) {
        lua_pushinteger(L, peer_id);
        return 1;
    } else {
        lua_pushnil(L);
        lua_pushstring(L, "Failed to register peer (max peers reached?)");
        return 2;
    }
}

/* Unregister a peer device
 * Usage: success = unregister_peer(peer_id)
 */
static int lua_unregister_peer(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    bool success = multi_peer_unregister(peer_id);
    lua_pushboolean(L, success);
    return 1;
}

/* Find peer ID by address
 * Usage: peer_id = find_peer("fd11:22::device:address")
 * Returns: peer_id or nil if not found
 */
static int lua_find_peer(lua_State *L)
{
    const char *address = luaL_checkstring(L, 1);
    int peer_id = multi_peer_find(address);
    
    if (peer_id >= 0) {
        lua_pushinteger(L, peer_id);
    } else {
        lua_pushnil(L);
    }
    
    return 1;
}

/* Get latest LiDAR data from a peer
 * Usage: lidar = get_peer_lidar_by_id(peer_id)
 * Returns: table with LiDAR data or nil
 */
static int lua_get_peer_lidar_by_id(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    lidar_sensor_data_entry_t lidar_data;
    if (!multi_peer_get_latest_lidar(peer_id, &lidar_data)) {
        lua_pushnil(L);
        return 1;
    }
    
    // Create table with LiDAR data
    lua_newtable(L);
    
    char buf[32];
    snprintf(buf, sizeof(buf), "%u", lidar_data.distance_mm);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "distance_mm");
    
    snprintf(buf, sizeof(buf), "%u", lidar_data.timestamp);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "timestamp");
    
    snprintf(buf, sizeof(buf), "%u", lidar_data.status);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "status");
    
    lua_pushboolean(L, lidar_data.valid);
    lua_setfield(L, -2, "valid");
    
    uint32_t age_ms = multi_peer_get_lidar_age_ms(peer_id);
    snprintf(buf, sizeof(buf), "%u", age_ms);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "age_ms");
    
    snprintf(buf, sizeof(buf), "%d", peer_id);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "peer_id");
    
    return 1;
}

/* Get latest IMU data from a peer
 * Usage: imu = get_peer_imu_by_id(peer_id)
 * Returns: table with IMU data or nil
 */
static int lua_get_peer_imu_by_id(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    imu_sensor_data_entry_t imu_data;
    if (!multi_peer_get_latest_imu(peer_id, &imu_data)) {
        lua_pushnil(L);
        return 1;
    }
    
    // Create table with IMU data
    lua_newtable(L);
    
    lua_pushnumber(L, imu_data.quat_r);
    lua_setfield(L, -2, "quat_r");
    
    lua_pushnumber(L, imu_data.quat_i);
    lua_setfield(L, -2, "quat_i");
    
    lua_pushnumber(L, imu_data.quat_j);
    lua_setfield(L, -2, "quat_j");
    
    lua_pushnumber(L, imu_data.quat_k);
    lua_setfield(L, -2, "quat_k");
    
    lua_pushnumber(L, imu_data.euler_yaw);
    lua_setfield(L, -2, "yaw");
    
    lua_pushnumber(L, imu_data.euler_pitch);
    lua_setfield(L, -2, "pitch");
    
    lua_pushnumber(L, imu_data.euler_roll);
    lua_setfield(L, -2, "roll");
    
    char buf[32];
    snprintf(buf, sizeof(buf), "%u", imu_data.timestamp);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "timestamp");
    
    lua_pushboolean(L, imu_data.valid);
    lua_setfield(L, -2, "valid");
    
    uint32_t age_ms = multi_peer_get_imu_age_ms(peer_id);
    snprintf(buf, sizeof(buf), "%u", age_ms);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "age_ms");
    
    snprintf(buf, sizeof(buf), "%d", peer_id);
    lua_pushstring(L, buf);
    lua_setfield(L, -2, "peer_id");
    
    return 1;
}

/* Get latest LiDAR data by peer address
 * Usage: lidar = get_peer_lidar_by_addr("fd11:22::address")
 * Returns: table with LiDAR data or nil
 */
static int lua_get_peer_lidar_by_addr(lua_State *L)
{
    const char *address = luaL_checkstring(L, 1);
    int peer_id = multi_peer_find(address);
    
    if (peer_id < 0) {
        lua_pushnil(L);
        lua_pushstring(L, "Peer not found");
        return 2;
    }
    
    // Call by ID version
    lua_pushinteger(L, peer_id);
    return lua_get_peer_lidar_by_id(L);
}

/* Get latest IMU data by peer address
 * Usage: imu = get_peer_imu_by_addr("fd11:22::address")
 * Returns: table with IMU data or nil
 */
static int lua_get_peer_imu_by_addr(lua_State *L)
{
    const char *address = luaL_checkstring(L, 1);
    int peer_id = multi_peer_find(address);
    
    if (peer_id < 0) {
        lua_pushnil(L);
        lua_pushstring(L, "Peer not found");
        return 2;
    }
    
    // Call by ID version
    lua_pushinteger(L, peer_id);
    return lua_get_peer_imu_by_id(L);
}

/* Get info about a peer
 * Usage: info = get_peer_info(peer_id)
 * Returns: table with peer information
 */
static int lua_get_peer_info(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    peer_info_t info;
    if (!multi_peer_get_info(peer_id, &info)) {
        lua_pushnil(L);
        return 1;
    }
    
    lua_newtable(L);
    
    lua_pushstring(L, info.address);
    lua_setfield(L, -2, "address");
    
    lua_pushboolean(L, info.active);
    lua_setfield(L, -2, "active");
    
    lua_pushinteger(L, info.last_update_time);
    lua_setfield(L, -2, "last_update_time");
    
    lua_pushinteger(L, info.registration_time);
    lua_setfield(L, -2, "registration_time");
    
    uint32_t age_ms = multi_peer_get_age_ms(peer_id);
    lua_pushinteger(L, age_ms);
    lua_setfield(L, -2, "age_ms");
    
    return 1;
}

/* Get statistics for a peer
 * Usage: stats = get_peer_stats(peer_id)
 */
static int lua_get_peer_stats(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    peer_stats_t stats;
    if (!multi_peer_get_stats(peer_id, &stats)) {
        lua_pushnil(L);
        return 1;
    }
    
    lua_newtable(L);
    
    lua_pushinteger(L, stats.total_messages);
    lua_setfield(L, -2, "total_messages");
    
    lua_pushinteger(L, stats.lidar_messages);
    lua_setfield(L, -2, "lidar_messages");
    
    lua_pushinteger(L, stats.imu_messages);
    lua_setfield(L, -2, "imu_messages");
    
    lua_pushinteger(L, stats.dropped_messages);
    lua_setfield(L, -2, "dropped_messages");
    
    lua_pushinteger(L, stats.last_message_time);
    lua_setfield(L, -2, "last_message_time");
    
    // Calculate some derived stats
    uint32_t total = stats.total_messages;
    if (total > 0) {
        float drop_rate = (stats.dropped_messages * 100.0f) / total;
        lua_pushnumber(L, drop_rate);
        lua_setfield(L, -2, "drop_rate_percent");
    }
    
    return 1;
}

/* Get list of all active peer IDs
 * Usage: peer_ids = get_active_peers()
 * Returns: array of peer_ids
 */
static int lua_get_active_peers(lua_State *L)
{
    int peer_ids[MAX_PEERS];
    int count = multi_peer_get_active_list(peer_ids, MAX_PEERS);
    
    // Create array table
    lua_createtable(L, count, 0);
    
    for (int i = 0; i < count; i++) {
        lua_pushinteger(L, peer_ids[i]);
        lua_rawseti(L, -2, i + 1);  // Lua arrays are 1-indexed
    }
    
    return 1;
}

/* Get total number of registered peers
 * Usage: count = get_peer_count()
 */
static int lua_get_peer_count(lua_State *L)
{
    int count = multi_peer_get_count();
    lua_pushinteger(L, count);
    return 1;
}

/* Get buffer counts for a peer
 * Usage: lidar_count, imu_count = get_peer_buffer_counts(peer_id)
 */
static int lua_get_peer_buffer_counts(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    uint8_t lidar_count = multi_peer_get_lidar_count(peer_id);
    uint8_t imu_count = multi_peer_get_imu_count(peer_id);
    
    lua_pushinteger(L, lidar_count);
    lua_pushinteger(L, imu_count);
    
    return 2;
}

/* Check if peer has data
 * Usage: has_lidar, has_imu = peer_has_data(peer_id)
 */
static int lua_peer_has_data(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    
    bool has_lidar = multi_peer_has_lidar_data(peer_id);
    bool has_imu = multi_peer_has_imu_data(peer_id);
    
    lua_pushboolean(L, has_lidar);
    lua_pushboolean(L, has_imu);
    
    return 2;
}

/* Get all data from all peers
 * Usage: all_data = get_all_peers_data()
 * Returns: table indexed by peer_id with data
 */
static int lua_get_all_peers_data(lua_State *L)
{
    int peer_ids[MAX_PEERS];
    int count = multi_peer_get_active_list(peer_ids, MAX_PEERS);
    
    lua_newtable(L);
    
    for (int i = 0; i < count; i++) {
        int peer_id = peer_ids[i];
        
        // Create nested table for this peer
        lua_newtable(L);
        
        // Get peer info
        peer_info_t info;
        if (multi_peer_get_info(peer_id, &info)) {
            lua_pushstring(L, info.address);
            lua_setfield(L, -2, "address");
        }
        
        // Get LiDAR data if available
        lidar_sensor_data_entry_t lidar;
        if (multi_peer_get_latest_lidar(peer_id, &lidar)) {
            lua_newtable(L);
            char buf[32];
            snprintf(buf, sizeof(buf), "%u", lidar.distance_mm);
            lua_pushstring(L, buf);
            lua_setfield(L, -2, "distance_mm");
            snprintf(buf, sizeof(buf), "%u", multi_peer_get_lidar_age_ms(peer_id));
            lua_pushstring(L, buf);
            lua_setfield(L, -2, "age_ms");
            lua_setfield(L, -2, "lidar");
        }
        
        // Get IMU data if available
        imu_sensor_data_entry_t imu;
        if (multi_peer_get_latest_imu(peer_id, &imu)) {
            lua_newtable(L);
            lua_pushnumber(L, imu.euler_yaw);
            lua_setfield(L, -2, "yaw");
            lua_pushnumber(L, imu.euler_pitch);
            lua_setfield(L, -2, "pitch");
            lua_pushnumber(L, imu.euler_roll);
            lua_setfield(L, -2, "roll");
            char buf[32];
            snprintf(buf, sizeof(buf), "%u", multi_peer_get_imu_age_ms(peer_id));
            lua_pushstring(L, buf);
            lua_setfield(L, -2, "age_ms");
            lua_setfield(L, -2, "imu");
        }
        
        // Set in main table using peer_id as key
        lua_rawseti(L, -2, peer_id);
    }
    
    return 1;
}

/* Clear data for a peer
 * Usage: clear_peer_data(peer_id)
 */
static int lua_clear_peer_data(lua_State *L)
{
    int peer_id = luaL_checkinteger(L, 1);
    multi_peer_clear_peer(peer_id);
    lua_pushboolean(L, 1);
    return 1;
}

/* Clear data for all peers
 * Usage: clear_all_peers_data()
 */
static int lua_clear_all_peers_data(lua_State *L)
{
    multi_peer_clear_all();
    lua_pushboolean(L, 1);
    return 1;
}

/* Register all multi-peer functions in Lua
 * Call this from your lua_register_functions()
 */
void lua_register_multi_peer_functions(lua_State *L)
{
    // Peer registration
    lua_pushcfunction(L, lua_register_peer);
    lua_setglobal(L, "register_peer");
    
    lua_pushcfunction(L, lua_unregister_peer);
    lua_setglobal(L, "unregister_peer");
    
    lua_pushcfunction(L, lua_find_peer);
    lua_setglobal(L, "find_peer");
    
    // Data access by peer ID
    lua_pushcfunction(L, lua_get_peer_lidar_by_id);
    lua_setglobal(L, "get_peer_lidar_by_id");
    
    lua_pushcfunction(L, lua_get_peer_imu_by_id);
    lua_setglobal(L, "get_peer_imu_by_id");
    
    // Data access by address
    lua_pushcfunction(L, lua_get_peer_lidar_by_addr);
    lua_setglobal(L, "get_peer_lidar_by_addr");
    
    lua_pushcfunction(L, lua_get_peer_imu_by_addr);
    lua_setglobal(L, "get_peer_imu_by_addr");
    
    // Peer information
    lua_pushcfunction(L, lua_get_peer_info);
    lua_setglobal(L, "get_peer_info");
    
    lua_pushcfunction(L, lua_get_peer_stats);
    lua_setglobal(L, "get_peer_stats");
    
    // List operations
    lua_pushcfunction(L, lua_get_active_peers);
    lua_setglobal(L, "get_active_peers");
    
    lua_pushcfunction(L, lua_get_peer_count);
    lua_setglobal(L, "get_peer_count");
    
    lua_pushcfunction(L, lua_get_peer_buffer_counts);
    lua_setglobal(L, "get_peer_buffer_counts");
    
    lua_pushcfunction(L, lua_peer_has_data);
    lua_setglobal(L, "peer_has_data");
    
    // Aggregate operations
    lua_pushcfunction(L, lua_get_all_peers_data);
    lua_setglobal(L, "get_all_peers_data");
    
    // Clear operations
    lua_pushcfunction(L, lua_clear_peer_data);
    lua_setglobal(L, "clear_peer_data");
    
    lua_pushcfunction(L, lua_clear_all_peers_data);
    lua_setglobal(L, "clear_all_peers_data");
    
    LOG_INF("Multi-peer Lua functions registered");
}
