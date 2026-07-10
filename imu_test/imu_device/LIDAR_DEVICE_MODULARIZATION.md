# LiDAR Device Modularization Guide

This document explains how to apply the same modular peer data architecture to your **coap_server** (LiDAR) and **coap_client** (LiDAR) devices so they can receive and store IMU data from peer devices.

## Architecture Overview

The modular system enables **bidirectional peer-to-peer sensor data exchange**:

- **IMU Device** (`ot-nRF5340-1-ot-imu`): 
  - Reads local BNO08x IMU sensor
  - Sends IMU data to registered clients via CoAP
  - **Receives and stores LiDAR data** from LiDAR peers
  - Accessible via Lua: `get_peer_lidar()`

- **LiDAR Device** (`coap_server`/`coap_client`):
  - Reads local VL53L0X LiDAR sensor
  - Sends LiDAR data to registered clients via CoAP
  - **Receives and stores IMU data** from IMU peers
  - Accessible via Lua: `get_peer_imu()`

## Step-by-Step Implementation for LiDAR Devices

### Step 1: Copy Interface Headers

Copy these files from `ot-nRF5340-1-ot-imu/interface/` to your LiDAR device's `interface/` directory:

```bash
# For coap_server
cp ot-nRF5340-1-ot-imu/interface/sensor_types.h coap_server/interface/

# For coap_client  
cp ot-nRF5340-1-ot-imu/interface/sensor_types.h coap_client/interface/
```

**File:** `interface/sensor_types.h`
- Defines `imu_sensor_data_entry_t` (quaternions, Euler angles, etc.)
- Defines `lidar_sensor_data_entry_t` (distance, timestamp, etc.)
- Already included in your LiDAR project

### Step 2: Copy Modular Source Files

Copy these files from `ot-nRF5340-1-ot-imu/src/` to your LiDAR device's `src/` directory:

```bash
# For coap_server
cp ot-nRF5340-1-ot-imu/src/sensor_parser.h coap_server/src/
cp ot-nRF5340-1-ot-imu/src/sensor_parser.c coap_server/src/
cp ot-nRF5340-1-ot-imu/src/peer_data_store.h coap_server/src/
cp ot-nRF5340-1-ot-imu/src/peer_data_store.c coap_server/src/

# For coap_client (if separate)
cp ot-nRF5340-1-ot-imu/src/sensor_parser.h coap_client/src/
cp ot-nRF5340-1-ot-imu/src/sensor_parser.c coap_client/src/
cp ot-nRF5340-1-ot-imu/src/peer_data_store.h coap_client/src/
cp ot-nRF5340-1-ot-imu/src/peer_data_store.c coap_client/src/
```

**Files:**
- `sensor_parser.h/.c`: Parses both IMU and LiDAR JSON payloads
- `peer_data_store.h/.c`: Thread-safe storage for peer sensor data

### Step 3: Update CMakeLists.txt

Add the new source files to your build:

**File:** `coap_server/CMakeLists.txt` (and `coap_client/CMakeLists.txt`)

```cmake
# Find the app_sources section and add:
set(app_sources
    # ... existing sources ...
    src/sensor_parser.c
    src/peer_data_store.c
)
```

### Step 4: Update CoAP Handler

Modify your CoAP message handler to use the new parser and store peer data.

**File:** `coap_server/src/main.c` (or wherever your CoAP handler is)

```c
#include "sensor_parser.h"
#include "peer_data_store.h"

/* In your CoAP data reception handler (e.g., handle_sensor_data) */
void handle_sensor_data_reception(const char *payload)
{
    // Detect sensor type
    sensor_type_t sensor_type = sensor_parser_detect_type(payload);
    
    if (sensor_type == SENSOR_TYPE_IMU) {
        // Received IMU data from peer
        imu_sensor_data_entry_t imu_data;
        if (sensor_parser_parse_imu(payload, &imu_data)) {
            peer_data_store_set_imu(&imu_data);  // Store for Lua access
            LOG_INF("Received peer IMU data: yaw=%.2f°", imu_data.euler_yaw);
        }
    } else if (sensor_type == SENSOR_TYPE_LIDAR) {
        // Received LiDAR data from another LiDAR device
        lidar_sensor_data_entry_t lidar_data;
        if (sensor_parser_parse_lidar(payload, &lidar_data)) {
            // Process or store as needed
            LOG_INF("Received peer LiDAR data: distance=%u mm", lidar_data.distance_mm);
        }
    }
}

/* When sending your LOCAL LiDAR data, use sensor_parser for formatting */
void push_lidar_data_to_clients(void)
{
    lidar_sensor_data_entry_t local_lidar_data = {
        .distance_mm = get_local_distance(),  // Your sensor reading function
        .timestamp = k_uptime_get_32(),
        .status = 0,
        .valid = true
    };
    
    char payload[256];
    int len = sensor_parser_format_lidar(&local_lidar_data, payload, sizeof(payload));
    
    if (len > 0) {
        // Send via CoAP to registered clients
        send_coap_message(payload, len);
    }
}
```

### Step 5: Initialize Peer Data Store

Add initialization in your `main()` function:

**File:** `coap_server/src/main.c`

```c
int main(void)
{
    // ... existing initialization ...
    
    /* Initialize peer data store */
    peer_data_store_init();
    
    // ... rest of initialization ...
}
```

### Step 6: Add Lua Bindings (Optional but Recommended)

If your LiDAR device uses Lua, add these bindings to access peer IMU data:

**File:** `coap_server/src/lua_bindings.c` (or wherever you define Lua functions)

```c
#include "peer_data_store.h"

/* Lua function: get_peer_imu() - Returns table with IMU data from peer */
static int lua_get_peer_imu(lua_State *L)
{
    imu_sensor_data_entry_t imu_data;
    
    if (!peer_data_store_get_imu(&imu_data)) {
        lua_pushnil(L);
        lua_pushstring(L, "No peer IMU data available");
        return 2;
    }
    
    // Return table with IMU data
    lua_newtable(L);
    
    lua_pushnumber(L, imu_data.quaternion_r);
    lua_setfield(L, -2, "quat_r");
    
    lua_pushnumber(L, imu_data.quaternion_i);
    lua_setfield(L, -2, "quat_i");
    
    lua_pushnumber(L, imu_data.quaternion_j);
    lua_setfield(L, -2, "quat_j");
    
    lua_pushnumber(L, imu_data.quaternion_k);
    lua_setfield(L, -2, "quat_k");
    
    lua_pushnumber(L, imu_data.euler_yaw);
    lua_setfield(L, -2, "yaw");
    
    lua_pushnumber(L, imu_data.euler_pitch);
    lua_setfield(L, -2, "pitch");
    
    lua_pushnumber(L, imu_data.euler_roll);
    lua_setfield(L, -2, "roll");
    
    lua_pushinteger(L, imu_data.timestamp);
    lua_setfield(L, -2, "timestamp");
    
    lua_pushboolean(L, imu_data.valid);
    lua_setfield(L, -2, "valid");
    
    uint32_t age_ms = peer_data_store_get_imu_age_ms();
    lua_pushinteger(L, age_ms);
    lua_setfield(L, -2, "age_ms");
    
    return 1;
}

/* Lua function: has_peer_data() - Check what peer data is available */
static int lua_has_peer_data(lua_State *L)
{
    lua_newtable(L);
    
    lua_pushboolean(L, peer_data_store_has_lidar_data());
    lua_setfield(L, -2, "has_lidar");
    
    lua_pushboolean(L, peer_data_store_has_imu_data());
    lua_setfield(L, -2, "has_imu");
    
    return 1;
}

/* Register functions in Lua */
void lua_register_functions(lua_State *L)
{
    // ... existing bindings ...
    
    lua_pushcfunction(L, lua_get_peer_imu);
    lua_setglobal(L, "get_peer_imu");
    
    lua_pushcfunction(L, lua_has_peer_data);
    lua_setglobal(L, "has_peer_data");
}
```

## Usage Examples

### From C Code

```c
// Check if peer IMU data is available
if (peer_data_store_has_imu_data()) {
    imu_sensor_data_entry_t imu_data;
    if (peer_data_store_get_imu(&imu_data)) {
        LOG_INF("Peer IMU yaw: %.2f°", imu_data.euler_yaw);
        
        // Use the data for decision making
        if (fabsf(imu_data.euler_yaw) > 45.0f) {
            activate_motor();
        }
    }
}
```

### From Lua Scripts

**On IMU device** (accessing peer LiDAR data):
```lua
-- Check if peer data is available
local peer_status = has_peer_data()
if peer_status.has_lidar then
    local lidar_data = get_peer_lidar()
    if lidar_data then
        log("Peer LiDAR distance: " .. lidar_data.distance_mm .. " mm")
        
        -- Activate motor if object is very close
        if lidar_data.distance_mm < 200 then
            motor_enable(1)
        end
    end
end
```

**On LiDAR device** (accessing peer IMU data):
```lua
-- Check if peer data is available
local peer_status = has_peer_data()
if peer_status.has_imu then
    local imu_data = get_peer_imu()
    if imu_data then
        log("Peer IMU yaw: " .. imu_data.yaw .. "°")
        
        -- Activate LED if peer device is tilted
        if math.abs(imu_data.yaw) > 45 then
            led_on(0)
        else
            led_off(0)
        end
    end
end
```

## JSON Payload Formats

The system automatically detects and parses both formats:

**IMU Data:**
```json
{
  "type": "imu",
  "quat_r": 0.707107,
  "quat_i": 0.0,
  "quat_j": 0.0,
  "quat_k": 0.707107,
  "yaw": 90.0,
  "pitch": 0.0,
  "roll": 0.0,
  "timestamp": 123456,
  "status": 0,
  "valid": true
}
```

**LiDAR Data:**
```json
{
  "type": "lidar",
  "distance": 1234,
  "timestamp": 123456,
  "status": 0,
  "valid": true
}
```

## Key Benefits

1. **No main.c Extension**: All new code is in separate modules
2. **Thread-Safe**: Mutex-protected peer data storage
3. **Type Detection**: Automatically identifies IMU vs LiDAR payloads
4. **Bidirectional**: Both device types can receive data from each other
5. **Lua Accessible**: Full peer data access from Lua scripts
6. **Age Tracking**: Know how fresh the peer data is

## Testing

1. **Build both devices**: `west build` in each directory
2. **Flash devices**: `west flash`
3. **Register devices**: Use `setserver <peer_ipv6>` shell command on each device
4. **Monitor logs**: Check for "Received peer IMU/LiDAR data" messages
5. **Test Lua access**: Run `lua_exec "d = get_peer_imu(); if d then log('Yaw: ' .. d.yaw) end"`

## Troubleshooting

- **No peer data received**: Check CoAP registration with `status` command
- **Parsing errors**: Verify JSON format matches expected structure
- **Data age increasing**: Peer device may have stopped sending or disconnected
- **Build errors**: Ensure all new files are added to CMakeLists.txt

## Future Enhancements

- Add sensor data fusion (combining IMU + LiDAR for better decisions)
- Implement data staleness timeouts
- Add circular buffer for peer data history
- Create unified decision-making module based on both sensors
