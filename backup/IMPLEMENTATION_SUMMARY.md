# Lua IMU Embedding Implementation Summary

## Overview
Successfully integrated Lua scripting with BNO08x 9-DOF IMU sensor into the `coap_client_server` firmware module. This allows Lua scripts to access real-time orientation data from the IMU sensor.

## Changes Made

### 1. **Hardware Driver** (imu_handler.c/h)
- **Added**: Complete BNO08x IMU driver implementation
- **Location**: `coap_client_server/src/imu_handler.c` and `imu_handler.h`
- **Functionality**:
  - I2C communication with BNO08x sensor at address 0x4B
  - Quaternion to Euler angle conversion
  - Angular difference calculations
  - 100ms polling interval (configurable)

### 2. **Device Tree Configuration** (app.overlay)
- **Added**: BNO086 device node to I2C1 bus
```devicetree
&i2c1 {
    bno086: bno086@4b {
        compatible = "vnd,i2c-device";
        reg = <0x4b>;
    };
};
```
- Works alongside existing VL53L0X distance sensor on same I2C bus

### 3. **Kernel Configuration** (prj.conf)
- **Enabled**: I2C peripheral support
- **Enabled**: ARM FPU (Floating Point Unit) - **CRITICAL** for quaternion math
- **Enabled**: Float support in printf (%f formatting)
- **Increased**: Heap size to 64KB for Lua table operations
```conf
CONFIG_I2C=y
CONFIG_FPU=y
CONFIG_CBPRINTF_FP_SUPPORT=y
CONFIG_HEAP_MEM_POOL_SIZE=65536
```

### 4. **Lua Bindings** (lua_bindings.c/h)
Added two new Lua-callable functions:

#### `get_imu_latest()` - Get all IMU data
```lua
local imu = get_imu_latest()
if imu then
    print("Yaw:", imu.yaw, "Pitch:", imu.pitch, "Roll:", imu.roll)
end
```
Returns Lua table with:
- `quat_r`, `quat_i`, `quat_j`, `quat_k` - Quaternion components
- `yaw`, `pitch`, `roll` - Euler angles in degrees
- `valid` - Whether data is valid

#### `get_imu(field)` - Get specific field
```lua
local yaw = get_imu("yaw")           -- Get yaw angle
local pitch = get_imu("pitch")       -- Get pitch angle
local quat_r = get_imu("quat_r")   -- Get quaternion component
```

### 5. **Build Configuration** (CMakeLists.txt)
- **Added**: `imu_handler.c` to application sources (right after posix_stubs.c)
- Ensures proper linking order for POSIX symbol resolution

### 6. **Initialization** (main.c)
```c
// Initialize IMU after Lua setup
sh2_ProductIds_t prodIds;
if (!imu_init(&prodIds)) {
    LOG_WRN("Failed to initialize IMU");
} else {
    imu_enable_report(SH2_ROTATION_VECTOR, 100000);  // 100ms interval
}
```

### 7. **Sensor Polling** (lua_script.c)
- **Added**: IMU polling to background thread
- **Polls**: Every 100ms (responsive but not CPU-intensive)
- **Updates**: Lua-accessible IMU data structure
- **Thread**: Same thread that executes Lua scripts

## How It Works

### Data Flow
```
Hardware: BNO08x IMU
   ↓ (I2C at 0x4B)
I2C Driver: Zephyr I2C peripheral
   ↓
imu_handler.c: SH2 library protocol handling
   ↓
lua_script.c: Background thread polling
   ↓
lua_update_imu_data(): Store in protected mutex-guarded structure
   ↓
Lua Scripts: Access via get_imu_latest() or get_imu()
```

### Thread Safety
- IMU data protected by `K_MUTEX_DEFINE(imu_data_mutex)`
- Lua scripts and polling thread coordinate via mutex
- No race conditions or data corruption

## Usage Examples

### Example 1: Monitor Orientation
```lua
while true do
    local imu = get_imu_latest()
    if imu then
        log("Orientation: Yaw=" .. math.floor(imu.yaw) .. 
            " Pitch=" .. math.floor(imu.pitch) ..
            " Roll=" .. math.floor(imu.roll))
    end
    k_sleep(500)  -- Every 500ms
end
```

### Example 2: Trigger on Tilt
```lua
-- Turn motor on when device tilted > 45 degrees
while true do
    local imu = get_imu_latest()
    if imu and math.abs(imu.pitch) > 45 then
        motor_on()
        log("Motor ON: Device tilted " .. imu.pitch .. " degrees")
    else
        motor_off()
    end
    k_sleep(100)
end
```

### Example 3: Quaternion Calculations
```lua
local imu = get_imu_latest()
if imu then
    -- Access raw quaternion for custom calculations
    local r = imu.quat_r
    local i = imu.quat_i
    local j = imu.quat_j
    local k = imu.quat_k
    
    -- Quaternion magnitude (should be ~1.0 if normalized)
    local magnitude = math.sqrt(r*r + i*i + j*j + k*k)
    log("Quaternion magnitude:", magnitude)
end
```

## Verification Checklist

Before building, verify:
- ✅ `imu_handler.c` created in `coap_client_server/src/`
- ✅ `imu_handler.h` created in `coap_client_server/src/`
- ✅ `app.overlay` updated with BNO086 device node
- ✅ `prj.conf` has I2C, FPU, and heap configuration
- ✅ `CMakeLists.txt` includes `imu_handler.c` in sources
- ✅ `lua_bindings.c` has `lua_get_imu_latest()` and `lua_get_imu()` functions
- ✅ `lua_bindings.h` exports `lua_update_imu_data()` function
- ✅ `main.c` initializes IMU with `imu_init()` and `imu_enable_report()`
- ✅ `lua_script.c` polls IMU in background thread

## Build Command

```bash
cd coap_firmware/coap_client_server
west build -b nrf5340dk/nrf5340/cpuapp
```

## Testing

1. **Start device** - Monitor serial output for IMU initialization messages
2. **Verify IMU**: Look for "IMU sensor initialized" and "rotation vector reporting enabled" messages
3. **Test Lua access**: Load a simple script via UDP that calls `get_imu_latest()`
4. **Verify output**: Confirm Lua table with quaternion and Euler angles is returned

## Architecture Comparison

| Feature | imu_device | coap_client_server |
|---------|-----------|-------------------|
| **IMU Support** | ✅ Complete | ✅ Added |
| **Lua Bindings** | ✅ Yes | ✅ Added |
| **Distance Sensor** | ❌ No | ✅ VL53L0X |
| **CoAP Client/Server** | ❌ No | ✅ Both roles |
| **Multi-peer Support** | ✅ Yes | ⏳ Possible future |
| **Script Persistence** | ✅ LittleFS | ⏳ Possible future |

## File Summary

| File | Changes | Purpose |
|------|---------|---------|
| `imu_handler.c` | New | BNO08x I2C driver |
| `imu_handler.h` | New | IMU API header |
| `lua_bindings.c` | Modified | Added IMU Lua functions |
| `lua_bindings.h` | Modified | Added lua_update_imu_data() |
| `lua_script.c` | Modified | Added IMU polling to thread |
| `main.c` | Modified | Added IMU initialization |
| `app.overlay` | Modified | Added BNO086 device node |
| `prj.conf` | Modified | Enabled I2C and FPU |
| `CMakeLists.txt` | Modified | Added imu_handler.c to sources |

## Next Steps

1. **Build** the firmware using the west command above
2. **Test** Lua IMU access with a simple test script
3. **Implement** more complex IMU-based control logic in Lua
4. **Document** any custom Lua IMU functions you create

## References

- Main Guide: [LUA_IMU_EMBEDDING_GUIDE.md](../LUA_IMU_EMBEDDING_GUIDE.md)
- Hardware: Bosch BNO08x 9-DOF IMU
- Lua Binding Pattern: Consistent with existing coap_client_server
- FPU Support: ARM Cortex-M33 with FPv5-SP-D16

