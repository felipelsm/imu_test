# Lua IMU Embedding Guide for coap_firmware

## Overview

This guide explains how Lua is embedded with IMU sensor support in the coap_firmware project and how to integrate it into new modules.

## Architecture

### Current Implementations

#### 1. **imu_device** (Complete Reference Implementation)
- **Purpose**: Standalone device with full IMU + Lua + multi-peer networking
- **IMU Support**: Yes (BNO08x via I2C)
- **Lua Features**: Scripts, persistence, UDP remote execution
- **Networking**: OpenThread with multi-peer support (up to 8 simultaneous peers)

#### 2. **coap_client_server** (Being Enhanced)
- **Purpose**: Combined CoAP client/server with distance sensor
- **IMU Support**: Being added
- **Lua Features**: Basic motor/LED/sensor control
- **Networking**: OpenThread (client/server roles)

### Integration Pattern

All modules follow this consistent pattern:

```
Module/
├── src/
│   ├── main.c                    # Entry point & initialization
│   ├── imu_handler.c/h           # Hardware driver (BNO08x I2C)
│   ├── lua_bindings.c/h          # Lua C API functions
│   ├── *.c                       # Other modules (motor, LED, etc.)
│   └── posix_stubs.c             # POSIX compatibility stubs
├── lua-5.4.7/                    # Unmodified Lua interpreter
├── CMakeLists.txt                # Build configuration
├── luaconf_custom.h              # Lua configuration for embedded
├── prj.conf                       # Zephyr kernel config
├── app.overlay                    # Device tree overlay (device definitions)
└── interface/                     # Public headers (if applicable)
```

---

## Hardware: BNO08x IMU Sensor

### Physical Specifications
- **Manufacturer**: Bosch Sensortec
- **Type**: 9-DOF (9 Degrees of Freedom) Inertial Measurement Unit
- **Interface**: I2C (TWI on Nordic boards)
- **I2C Address**: 0x4B
- **Power**: 3.3V (typical for Nordic boards)
- **GPIO Pins** (optional control):
  - BOOTN (GPIO0.13): Bootloader mode select
  - RESETN (GPIO0.23): Active low reset
  - INTN (GPIO1.14): Interrupt to host
  - CLKSEL0 (GPIO1.6): Clock select
  - CS (GPIO1.5): Chip select

### Data Outputs
The BNO08x provides:

| Data Type | Format | Values | Units | Notes |
|-----------|--------|--------|-------|-------|
| **Quaternion** | (r, i, j, k) | Float | Normalized (-1 to 1) | Primary output; rotation representation |
| **Euler Angles** | (yaw, pitch, roll) | Float | Degrees | Derived from quaternion |
| **Status** | Validity flag | Boolean | - | Indicates if data is valid |
| **Timestamp** | Milliseconds | uint32_t | ms | Device time reference |

### Key Quaternion Information
- **Represents**: Full 3D rotation/orientation
- **Format**: Normalized (magnitude = 1.0)
- **Conversions Available**:
  - `imu_quaternion_to_yaw()` - Extract yaw angle
  - `imu_quaternion_to_pitch()` - Extract pitch angle
  - `imu_quaternion_to_roll()` - Extract roll angle
  - `imu_quaternion_to_ypr()` - Extract all three angles at once
  - `imu_delta_quaternion()` - Calculate angular difference between two quaternions

---

## C Integration: imu_handler Module

### Header: `imu_handler.h`
```c
// Initialize BNO08x IMU sensor
bool imu_init(sh2_ProductIds_t *prodIds);

// Enable a specific sensor report with given interval (in microseconds)
bool imu_enable_report(sh2_SensorId_t sensorId, uint32_t interval_us);

// Get sensor event (non-blocking, returns false if no new data)
bool imu_get_sensor_event(sh2_SensorValue_t *value);

// Quaternion to Euler angle conversions
float imu_quaternion_to_yaw(float r, float i, float j, float k);
float imu_quaternion_to_pitch(float r, float i, float j, float k);
float imu_quaternion_to_roll(float r, float i, float j, float k);
void imu_quaternion_to_ypr(float r, float i, float j, float k, 
                           float *pYaw, float *pPitch, float *pRoll);

// Calculate angular difference between two quaternions (returns radians)
float imu_delta_quaternion(float r1, float i1, float j1, float k1,
                           float r2, float i2, float j2, float k2);
```

### Implementation Details

**I2C Communication**:
- Zephyr I2C driver handles low-level communication
- Device tree entry: `bno086@4b` on `&i2c1`
- 256-byte I2C buffer with automatic multi-chunk packet handling
- SHTP (Sensor HUB Transport Protocol) packet format

**Initialization Flow**:
```
imu_init()
  ├─ i2chal_open()          # I2C setup + soft reset
  ├─ sh2_hal_init()         # SH2 library initialization
  ├─ imu_enable_report()    # Enable rotation vector report (100ms)
  └─ Returns product IDs    # BNO085, BNO086, etc.
```

**Data Collection Loop** (typically in main thread):
```c
sh2_SensorValue_t value;
while (imu_get_sensor_event(&value)) {
    // Process quaternion: value.un.rotationVector
    // Store in circular buffer
    // Update Lua accessible data
}
```

---

## Lua Integration: lua_bindings Module

### Exposed Lua Functions for IMU

#### 1. `get_imu_latest()` - Get current sensor reading
```lua
local imu = get_imu_latest()
-- Returns table with:
-- {
--   quat_r = float,      -- Quaternion real component
--   quat_i = float,      -- Quaternion imaginary i component
--   quat_j = float,      -- Quaternion imaginary j component
--   quat_k = float,      -- Quaternion imaginary k component
--   yaw = float,         -- Yaw angle in degrees
--   pitch = float,       -- Pitch angle in degrees
--   roll = float,        -- Roll angle in degrees
--   valid = boolean      -- Whether data is valid
-- }

if imu then
    print(string.format("Yaw: %.2f°, Pitch: %.2f°, Roll: %.2f°", 
                        imu.yaw, imu.pitch, imu.roll))
end
```

#### 2. `get_imu(sensor_type)` - Get specific field
```lua
-- Get individual values
local yaw = get_imu("yaw")       -- Returns float or nil
local pitch = get_imu("pitch")
local roll = get_imu("roll")
local quat_r = get_imu("quat_r")
-- ... etc for all fields
```

#### 3. `get_imu()` - Alias for `get_imu_latest()`
```lua
local imu = get_imu()  -- Same as get_imu_latest()
```

### Example Lua Scripts

**Example 1: Monitor orientation**
```lua
-- Simple orientation monitor
while true do
    local imu = get_imu_latest()
    if imu then
        log("Orientation: Y=" .. tostring(math.floor(imu.yaw)) .. 
            " P=" .. tostring(math.floor(imu.pitch)) .. 
            " R=" .. tostring(math.floor(imu.roll)))
    end
    k_sleep(1000)  -- Sleep 1 second
end
```

**Example 2: Trigger motor on orientation change**
```lua
-- Turn motor on when device is tilted > 30 degrees
local last_pitch = 0
while true do
    local imu = get_imu_latest()
    if imu and math.abs(imu.pitch) > 30 then
        if math.abs(imu.pitch - last_pitch) > 5 then
            motor_on()
            log("Motor ON: pitch changed to " .. imu.pitch)
            last_pitch = imu.pitch
        end
    else
        motor_off()
    end
    k_sleep(100)
end
```

**Example 3: Circular buffer query** (if implemented)
```lua
-- Get historical IMU data from circular buffer
local history = get_imu_buffer(0)  -- Get oldest entry
if history then
    log("Buffer entry: yaw=" .. history.yaw)
end
```

---

## Build Configuration

### 1. **prj.conf** - Kernel Configuration

Required settings:
```conf
# ========== I2C AND FPU (CRITICAL) ==========
CONFIG_I2C=y                          # Enable I2C peripheral
CONFIG_FPU=y                          # Enable ARM FPU (for float operations)
CONFIG_CBPRINTF_FP_SUPPORT=y         # Enable %f in printf/snprintf

# ========== MEMORY ==========
CONFIG_HEAP_MEM_POOL_SIZE=32768      # 32KB heap for Lua tables

# ========== FILESYSTEM (for Lua script storage) ==========
CONFIG_FILE_SYSTEM=y
CONFIG_FILE_SYSTEM_LITTLEFS=y
CONFIG_LFS_ENABLE_INFO=n

# ========== LOGGING ==========
CONFIG_LOG=y
CONFIG_LOG_DEFAULT_LEVEL=3            # Info level
CONFIG_UART_CONSOLE=y
```

### 2. **app.overlay** - Device Tree

Required additions:
```devicetree
/* IMU Sensor */
&i2c1 {
    status = "okay";
    
    /* BNO086 9-DOF IMU */
    bno086: bno086@4b {
        compatible = "vnd,i2c-device";
        reg = <0x4b>;
        label = "BNO086";
        status = "okay";
    };
};
```

### 3. **CMakeLists.txt** - Compilation

Key sections:

```cmake
# ========== POSIX STUBS (CRITICAL - Link first) ==========
set(app_sources 
    posix_stubs.c          # Must be first!
    src/imu_handler.c      # IMU driver
    src/lua_bindings.c     # Lua bindings
    src/main.c
    # ... other sources
)

# ========== LUA CORE LIBRARY ==========
set(LUA_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lapi.c
    ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/lauxlib.c
    # ... (all lua files from imu_device or coap_client_server reference)
)

add_library(lua_embedded STATIC ${LUA_CORE_SOURCES})

# ========== SH2 LIBRARY (for BNO08x) ==========
# Set this if you have lib/sh2/ with pre-built or source files
# Usually provided as pre-built .a archive
include_directories(lib/sh2/include)

# Link if available:
# target_link_libraries(app PUBLIC sh2)  # If compiled from source
# Or link pre-built: 
# target_link_libraries(app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/lib/sh2/libsh2.a)
```

---

## Step-by-Step Integration into coap_client_server

### 1. Copy IMU Handler
```bash
# Copy from imu_device
cp imu_device/src/imu_handler.c → coap_client_server/src/
cp imu_device/src/imu_handler.h → coap_client_server/src/
```

### 2. Update app.overlay
Add BNO086 device tree entry (with VL53L0X already present)

### 3. Update prj.conf
Add I2C, FPU, and heap configuration

### 4. Update CMakeLists.txt
Add imu_handler.c to sources and link SH2 library

### 5. Update lua_bindings.c
Add `lua_get_imu_latest()` and `lua_get_imu()` functions, register in Lua globals

### 6. Update main.c
Call `imu_init()` during device initialization

### 7. Build and Test
```bash
west build -b nrf5340dk/nrf5340/cpuapp
```

---

## POSIX Stubs: Why They're Needed

Lua was designed for POSIX systems with full C standard library support. Embedded systems (Zephyr RTOS) don't have complete POSIX compatibility. Missing functions:

| Function | Purpose | Provided By |
|----------|---------|-------------|
| `times()` | Get process time | `posix_stubs.c` - returns dummy values |
| `setjmp()` | Save call stack | `posix_stubs.c` - minimal implementation |
| `longjmp()` | Restore call stack | `posix_stubs.c` - basic unwind |
| `getenv()` | Get environment variable | `posix_stubs.c` - returns NULL |
| `abort()` | Terminate process | Zephyr kernel |

**Critical**: Compile posix_stubs.c FIRST in the source list, before Lua core, so symbols are resolved correctly.

---

## Floating-Point Handling

### Why FPU Configuration Matters

Lua uses floating-point numbers extensively. Without proper FPU configuration:
- `lua_tonumber()` fails
- `snprintf("%f")` causes crashes
- Quaternion calculations are impossible

### Proper Configuration

**In prj.conf**:
```conf
CONFIG_FPU=y                    # Enable ARM Cortex-M33 FPU hardware
CONFIG_CBPRINTF_FP_SUPPORT=y   # Enable %f in all printf variants
```

**Result**: Safe to use:
- `lua_pushnumber()` with float values
- `snprintf("%f", quaternion_value)`
- `math.sqrt()`, `math.sin()`, etc. in Lua

---

## Circular Buffer for Historical Data (Optional)

The imu_device implements a circular buffer for historical IMU data:

```c
#define SENSOR_BUFFER_SIZE 100
static imu_sensor_data_entry_t sensor_buffer[SENSOR_BUFFER_SIZE];
static int buffer_head = 0;  // Oldest
static int buffer_tail = 0;  // Next write
```

### Lua Access:
```lua
-- Get oldest entry
local entry = get_imu_buffer(0)

-- Get newest entry  
local entry = get_imu_buffer(99)

-- Returns same fields as get_imu_latest():
-- {quat_r, quat_i, quat_j, quat_k, yaw, pitch, roll, valid}
```

**Benefits**:
- Historical analysis
- Trend detection
- Anomaly detection

---

## Sensor Types and Reporting Intervals

The BNO08x supports multiple sensor types with configurable reporting intervals:

```c
// Common sensor types:
SH2_ROTATION_VECTOR      // Primary 9-DOF fusion (recommended)
SH2_LINEAR_ACCELERATION  // Linear accel only
SH2_GRAVITY              // Gravity vector
SH2_GAME_ROTATION_VECTOR // Fast rotation (no gravity)
SH2_GEOMAGNETIC_ROTATION_VECTOR  // Magnetic field fusion

// Reporting interval examples:
imu_enable_report(SH2_ROTATION_VECTOR, 100000);  // 100ms
imu_enable_report(SH2_ROTATION_VECTOR, 50000);   // 50ms (faster updates)
imu_enable_report(SH2_ROTATION_VECTOR, 10000);   // 10ms (fastest)
```

---

## Troubleshooting

### "Undefined reference to `times()`"
**Cause**: posix_stubs.c not linked first  
**Fix**: Ensure posix_stubs.c is first in app_sources in CMakeLists.txt

### "`lua_tonumber()` returns 0"
**Cause**: CONFIG_FPU not enabled  
**Fix**: Add `CONFIG_FPU=y` and `CONFIG_CBPRINTF_FP_SUPPORT=y` to prj.conf

### "BNO086 not responding on I2C"
**Cause**: Device tree overlay missing or I2C not enabled  
**Fix**: Check app.overlay has bno086@4b entry, ensure CONFIG_I2C=y

### "Heap exhausted after Lua initialization"
**Cause**: Heap too small for Lua tables  
**Fix**: Increase CONFIG_HEAP_MEM_POOL_SIZE to 65536 or higher

---

## Summary: Key Takeaways

1. **IMU Hardware**: BNO08x provides quaternion + Euler angles via I2C
2. **Lua Access**: Use `get_imu_latest()` to get all current sensor values as a Lua table
3. **Build Requirements**: I2C + FPU + POSIX stubs + SH2 library
4. **Device Tree**: BNO086 node at address 0x4b on i2c1
5. **Initialization**: Call `imu_init()` during startup, then poll `imu_get_sensor_event()`
6. **Floating-Point**: Essential for both Lua and quaternion calculations

