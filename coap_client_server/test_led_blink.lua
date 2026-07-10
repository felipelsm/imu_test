-- Test Script: LED Blink Pattern
-- Tests LED control without network dependencies
-- Good for verifying Lua execution is working

LOOP_ENABLED = true
local init_flag = get_initialized()

if init_flag == "0" then
    print("=== LED Blink Test ===")
    -- Turn off all LEDs initially
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    set_initialized("1")
    print("Starting LED sequence...")
    
else
    -- Cycle through LEDs based on a simple counter
    -- Note: We use timestamp from sensor data as a "clock" source
    -- or just toggle all LEDs on each iteration
    
    local data = get_sensor_data()
    local cycle = 0
    
    if data and data[3] then
        -- Use timestamp modulo 4 to determine which LED
        cycle = tonumber(data[3]) % 4
    end
    
    -- Turn off all, then turn on one based on cycle
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    
    if cycle == 0 then
        set_led(1, 1)
        print("LED 1 ON")
    elseif cycle == 1 then
        set_led(2, 1)
        print("LED 2 ON")
    elseif cycle == 2 then
        set_led(3, 1)
        print("LED 3 ON")
    else
        set_led(4, 1)
        print("LED 4 ON")
    end
end
