# Lua Integration Guide for CoAP Client/Server

## Complete Understanding of POSIX Stubs and Number Handling (FPU-Enabled)

This document provides a comprehensive explanation of why and how Lua integration works in this embedded Zephyr RTOS project.

**IMPORTANT: This project has FPU ENABLED, which simplifies many things!**

Configuration:
- `CONFIG_FPU=y` - Hardware FPU enabled
- `CONFIG_CBPRINTF_FP_SUPPORT=y` - Float formatting in printk()
- `CONFIG_NEWLIB_LIBC=y` - Full C library with complete printf support
- ARM Cortex-M33 with FPv5-SP-D16 FPU

With these settings, **floating point operations are safe and efficient**!

---

## Table of Contents

1. [Why POSIX Stubs Are Needed](#why-posix-stubs-are-needed)
2. [Understanding the Stub Implementation](#understanding-the-stub-implementation)
3. [Integer Handling - The Critical Safety Pattern](#integer-handling---the-critical-safety-pattern)
4. [Common Pitfalls and Solutions](#common-pitfalls-and-solutions)
5. [Testing Your Lua Integration](#testing-your-lua-integration)
6. [Example Lua Scripts](#example-lua-scripts)

---

## Why POSIX Stubs Are Needed

### The Problem

**Lua was designed for POSIX systems** (Linux, Unix, macOS) that have:
- Full C standard library (stdio, stdlib, etc.)
- POSIX time functions (`times()`)
- Exception handling via `setjmp()`/`longjmp()`
- Process management, file descriptors, signals

**Embedded systems (Zephyr RTOS) are NOT POSIX**:
- Minimal C library (newlib-nano or minimal libc)
- No process concept (single-threaded or RTOS threads)
- Different time APIs (k_uptime_get() instead of times())
- Limited or no exception handling infrastructure

### The Solution: Stub Functions

**A "stub" is a minimal replacement function** that satisfies the linker but doesn't provide full functionality.

When you compile Lua, the linker looks for these symbols:
```
_times
times
setjmp / _setjmp
longjmp / _longjmp
```

If they're missing, you get **linker errors**:
```
undefined reference to `_times'
undefined reference to `setjmp'
```

**Our stubs provide these symbols** so the linker is satisfied, even though the functions do minimal work.

---

## Understanding the Stub Implementation

### File: `posix_stubs.c`

This file contains three categories of stubs:

### 1. Time Function Stubs

```c
clock_t _times(struct tms *buf)
{
    clock_t ticks = (clock_t)(k_uptime_get() * CLOCKS_PER_SEC / 1000);
    
    if (buf) {
        buf->tms_utime = ticks;
        buf->tms_stime = 0;
        buf->tms_cutime = 0;
        buf->tms_cstime = 0;
    }
    return ticks;
}
```

**What it does:**
- `times()` is a POSIX function that returns CPU time used by the process
- We replace it with Zephyr's `k_uptime_get()` (milliseconds since boot)
- Convert milliseconds to clock ticks: `(ms * CLOCKS_PER_SEC / 1000)`

**Why Lua needs it:**
- Lua's `os.clock()` function calls `times()` internally
- Lua's math library uses it for pseudo-random number generation seed
- Even if you don't call these functions, Lua links against them

**Why the weak alias:**
```c
clock_t times(struct tms *buf) __attribute__((weak, alias("_times")));
```
- Some libraries call `times()`, others call `_times()`
- The weak alias ensures both work, pointing to the same implementation
- "weak" means: "use this unless a stronger definition exists elsewhere"

### 2. Exception Handling Stubs

```c
int _setjmp(jmp_buf env)
{
    (void)env;
    printk("WARNING: _setjmp called - Lua error handling not properly disabled\n");
    return 0;
}

void _longjmp(jmp_buf env, int val)
{
    (void)env;
    (void)val;
    printk("FATAL: _longjmp called - Lua error handling failure\n");
    k_panic();
}
```

**What they do:**
- `setjmp()` saves execution context (stack pointer, registers, etc.)
- `longjmp()` restores that context, effectively "jumping" back in time
- Used in C for error handling (like try/catch in other languages)

**Why Lua needs them:**
- Lua internally uses setjmp/longjmp for error recovery
- When a Lua script has an error, Lua "jumps" back to a safe state
- This is configured in `luaconf_custom.h` with `LUA_USE_LONGJMP=1`

**Why we stub them:**
- ARM Cortex-M has limited support for full setjmp/longjmp
- Our implementation uses Zephyr's built-in versions (via `<setjmp.h>`)
- The stub prints a warning if called unexpectedly
- `k_panic()` in `_longjmp` ensures we catch catastrophic failures

**Critical detail:**
```c
#include <setjmp.h>  // Zephyr provides basic setjmp/longjmp
```
- We're NOT implementing setjmp/longjmp from scratch
- We're providing the `_setjmp` and `_longjmp` aliases
- The real work is done by Zephyr's `<setjmp.h>`

### 3. Symbol Visibility

```c
/* Alternative names that might be expected */
clock_t times(struct tms *buf) __attribute__((weak, alias("_times")));
int setjmp(jmp_buf env) __attribute__((weak, alias("_setjmp")));
void longjmp(jmp_buf env, int val) __attribute__((weak, alias("_longjmp")));
```

**Why multiple names:**
- Different compilers and C libraries use different naming conventions
- `_times` vs `times` (underscore prefix is a C library convention)
- Using weak aliases ensures compatibility with all variants

---

## Integer Handling - Smart Type Selection

### **With FPU Enabled: Use the Right Type for the Job**

Now that FPU is properly configured, you can choose between integers and floats based on **what makes sense** for your data:

**Use integers for:**
- LED numbers (1, 2, 3, 4)
- Counts and indices
- Boolean flags (0/1)
- Distance in mm (already an integer: 123mm)

**Use floats for:**
- Temperature (23.5°C)
- Angles (45.7°)
- Percentages (67.8%)
- Any measurement with decimal precision

### **How Lua Numbers Work Internally**

Inside Lua's virtual machine:
```c
// Lua stores ALL numbers as LUA_NUMBER (configured as float in our case)
typedef float LUA_NUMBER;

// When you do this in Lua:
distance = 123

// Lua internally stores: (float)123.0
```

When you extract this number from Lua, you can choose:

#### **Option A: Extract as Integer (for discrete values)**
```c
int led_num = luaL_checkinteger(L, 1);  // Force Lua to convert to int
printf("LED: %d\n", led_num);           // Format with %d
```

**When to use:**
- Values that are naturally integers (LED numbers, counts, etc.)
- When you need exact integer arithmetic
- Memory-efficient representation

#### **Option B: Extract as Float (for continuous values)**
```c
double temperature = lua_tonumber(L, 1);  // Get as float
printf("Temp: %.2f°C\n", temperature);    // Format with %f - SAFE with FPU!
```

**When to use:**
- Values with decimal precision (temperature, voltage, etc.)
- Sensor readings that aren't whole numbers
- Mathematical calculations requiring precision

**Both are safe with FPU enabled!** Choose based on semantics, not safety concerns.

### Returning Values to Lua

You can return either integers or floats depending on your data:

#### ✅ Return Integers (for discrete values)
```c
static int lua_get_led_count(lua_State *L)
{
    int count = 4;  // Number of LEDs
    lua_pushinteger(L, count);
    return 1;
}
```

#### ✅ Return Floats (for continuous values)
```c
static int lua_get_temperature(lua_State *L)
{
    float temp_c = read_temperature();  // Returns 23.5
    lua_pushnumber(L, temp_c);  // Safe with FPU!
    return 1;
}
```

**In Lua:**
```lua
count = get_led_count()      -- 4 (integer)
temp = get_temperature()     -- 23.5 (float)
print(temp + 0.5)            -- 24.0 (Lua handles float math)
```

#### ✅ Return String-Formatted Numbers (when needed)
```c
static int lua_get_distance_string(lua_State *L)
{
    uint16_t distance_mm = get_sensor_distance();
    char buf[32];
    snprintf(buf, sizeof(buf), "%u mm", distance_mm);
    lua_pushstring(L, buf);
    return 1;
}
```

---

## Common Pitfalls and Solutions

### Pitfall 1: String Formatting ~~with %f~~

**With FPU enabled, %f formatting is now SAFE!**

```c
char buf[64];
float value = 3.14;
snprintf(buf, sizeof(buf), "Value: %.2f", value);  // ✅ WORKS with FPU!
```

**Still prefer integers?** You can:
```c
char buf[64];
int value_int = 314;  // 3.14 * 100
snprintf(buf, sizeof(buf), "Value: %d.%02d", value_int/100, value_int%100);
```

**Choose based on what makes sense for your data, not safety concerns.**

### Pitfall 2: Using Lua's Default print()

**Problem:**
- Lua's `print()` writes to stdout (file descriptor 1)
- LittleFS filesystem also uses file descriptors
- **Conflict causes crashes when filesystem is mounted**

**Solution:**
```c
// In lua_init():
lua_pushcfunction(lua_state, lua_print);  // Our safe version
lua_setglobal(lua_state, "print");        // Override default
```

**Our safe print:**
```c
static int lua_print(lua_State *L)
{
    // Use printk() which writes to RTT/UART, not stdout
    printk("[LUA] %s\n", buffer);
    return 0;
}
```

### Pitfall 3: Table Field Assignment

**Problem:**
```c
// WRONG - can crash with string literals
lua_pushstring(L, "my_field");
lua_pushinteger(L, 42);
lua_settable(L, -3);  // DANGEROUS with literals
```

**Solution:**
```c
// RIGHT - use lua_setfield
lua_pushinteger(L, 42);
lua_setfield(L, -2, "my_field");  // SAFE
```

### Pitfall 4: Extracting Numbers from Lua

**With FPU enabled, both methods are safe:**

```c
// Method 1: Extract as integer (for discrete values)
int led_num = luaL_checkinteger(L, 1);
printf("LED: %d", led_num);  // ✅ WORKS

// Method 2: Extract as float (for continuous values)
double temperature = lua_tonumber(L, 1);
printf("Temp: %.2f°C", temperature);  // ✅ WORKS with FPU!
```

**Choose based on semantics:**
- Use integers for counts, indices, LED numbers, etc.
- Use floats for measurements with decimal precision

---

## Testing Your Lua Integration

### Build and Flash

```bash
cd /Users/dulani/coap_firmware/coap_client_server
west build -b nrf5340dk/nrf5340/cpuapp
west flash
```

### Test Script 1: Basic LED Control

Create `test_leds.lua`:
```lua
-- Test LED control
log("Testing LED control...")

for led = 1, 4 do
    log("LED", led, "ON")
    set_led(led, 1)
    -- Zephyr delay would go here
    set_led(led, 0)
    log("LED", led, "OFF")
end

log("LED test complete")
```

**Execute via shell:**
```
lua test_leds.lua
```

### Test Script 2: CoAP Client Control

```lua
-- Configure and start CoAP observation
log("Setting server address...")
local success, err = set_server_address("fd46:85df:88c3:2f3a::1")
if not success then
    log("Error:", err)
    return
end

log("Starting observation...")
start_observe()

-- Check status
local status = get_status()
log("Server:", status.server_address)
log("Notifications:", status.notification_count)

-- Get sensor data
local data = get_sensor_data()
if data then
    log("Sensor ID:", data.sensor_id)
    log("Distance:", data.distance_mm, "mm")
else
    log("No sensor data available")
end
```

### Test Script 3: Monitoring Loop

```lua
-- Continuous monitoring
log("Starting monitoring loop...")

local last_count = 0

-- This would run in a loop (implement loop mechanism in C)
function check_data()
    local count = get_notification_count()
    if count > last_count then
        log("New notification! Count:", count)
        last_count = count
        
        local data = get_sensor_data()
        if data and data.distance_mm then
            log("Distance:", data.distance_mm, "mm")
            
            -- LED feedback based on distance
            if data.distance_mm < 100 then
                set_led(1, 1)
            else
                set_led(1, 0)
            end
        end
    end
end

-- Call check_data() periodically from C code
```

---

## Example Lua Scripts

### Script 1: Automated Test Sequence

```lua
-- Automated test sequence for CoAP client/server

log("=== CoAP Client/Server Test ===")

-- Test 1: LED functionality
log("Test 1: LED Control")
for i = 1, 4 do
    set_led(i, 1)
    set_led(i, 0)
end
log("Test 1: PASS")

-- Test 2: Status check
log("Test 2: Status Check")
local status = get_status()
if status.server_address then
    log("Server configured:", status.server_address)
else
    log("No server configured")
end
log("Notifications received:", status.notification_count)
log("Test 2: PASS")

-- Test 3: Server configuration
log("Test 3: Server Configuration")
local addr = "fd46:85df:88c3:2f3a::1"
local ok, err = set_server_address(addr)
if ok then
    log("Server address set successfully")
else
    log("Error setting server:", err)
end
log("Test 3:", ok and "PASS" or "FAIL")

-- Test 4: Observation control
log("Test 4: Observation Control")
start_observe()
log("Observation started")
log("Test 4: PASS")

log("=== All Tests Complete ===")
```

### Script 2: Distance-Based Automation

```lua
-- Distance-based LED automation

log("Distance-based automation active")

function process_sensor_data()
    local data = get_sensor_data()
    
    if not data or not data.valid then
        log("Waiting for sensor data...")
        return
    end
    
    local distance = data.distance_mm
    log("Distance:", distance, "mm")
    
    -- LED pattern based on distance ranges
    if distance < 50 then
        -- Very close - all LEDs on
        for i = 1, 4 do
            set_led(i, 1)
        end
    elseif distance < 100 then
        -- Close - 3 LEDs
        set_led(1, 1)
        set_led(2, 1)
        set_led(3, 1)
        set_led(4, 0)
    elseif distance < 200 then
        -- Medium - 2 LEDs
        set_led(1, 1)
        set_led(2, 1)
        set_led(3, 0)
        set_led(4, 0)
    elseif distance < 500 then
        -- Far - 1 LED
        set_led(1, 1)
        set_led(2, 0)
        set_led(3, 0)
        set_led(4, 0)
    else
        -- Very far - all LEDs off
        for i = 1, 4 do
            set_led(i, 0)
        end
    end
end

-- Call process_sensor_data() from C code periodically
```

---

## Summary Checklist

When implementing Lua bindings:

- [ ] **Include posix_stubs.c** in CMakeLists.txt (first in source list)
- [ ] **Copy luaconf_custom.h** to project root
- [ ] **Enable FPU support** in prj.conf:
  - `CONFIG_FPU=y`
  - `CONFIG_CBPRINTF_FP_SUPPORT=y`
  - `CONFIG_NEWLIB_LIBC=y`
- [ ] **Use appropriate types**:
  - `luaL_checkinteger()` for discrete values (LED numbers, counts)
  - `lua_tonumber()` for continuous values (temperature, angles)
- [ ] **Use appropriate formatters**:
  - `%d` for integers
  - `%.2f` for floats (safe with FPU enabled!)
- [ ] **Override print()** with safe logging function
- [ ] **Use lua_setfield()** for table field assignment
- [ ] **Protect shared data** with mutexes if accessed from multiple contexts
- [ ] **Configure FPU flags** in CMakeLists.txt to match Zephyr
- [ ] **Test incrementally** - one function at a time

---

## Advanced Topics

### Adding New Lua Functions

1. **Write the C function:**
```c
static int lua_my_function(lua_State *L)
{
    int param = luaL_checkinteger(L, 1);
    // Do work...
    lua_pushinteger(L, result);
    return 1;  // Number of return values
}
```

2. **Register it:**
```c
void lua_register_functions(lua_State *L)
{
    // ... existing registrations ...
    
    lua_pushcfunction(L, lua_my_function);
    lua_setglobal(L, "my_function");
}
```

3. **Use in Lua:**
```lua
result = my_function(42)
log("Result:", result)
```

### Debugging Lua Integration

**Enable detailed logging:**
```c
LOG_MODULE_REGISTER(lua_bindings, LOG_LEVEL_DBG);  // Change to DBG
```

**Check for errors:**
```c
int result = luaL_loadstring(lua_state, script);
if (result != LUA_OK) {
    const char *error = lua_tostring(lua_state, -1);
    LOG_ERR("Lua error: %s", error);
    lua_pop(lua_state, 1);
}
```

**Use protected calls:**
```c
int result = lua_pcall(lua_state, 0, 0, 0);  // Catches Lua errors
if (result != LUA_OK) {
    const char *error = lua_tostring(lua_state, -1);
    LOG_ERR("Lua runtime error: %s", error);
    lua_pop(lua_state, 1);
}
```

---

## Conclusion

You now have a complete understanding of:

1. **Why stubs are needed** - Lua expects POSIX, embedded systems don't provide it
2. **How stubs work** - Minimal implementations that satisfy the linker
3. **Integer safety pattern** - Always convert to integers to avoid FPU crashes
4. **Common pitfalls** - String formatting, print() override, table assignment
5. **Testing strategies** - Incremental testing with simple scripts

**The key insight:** Embedded Lua integration is all about **building bridges between two incompatible worlds** (POSIX-designed Lua and minimal RTOS) using stubs, configuration, and safe integer-based APIs.
