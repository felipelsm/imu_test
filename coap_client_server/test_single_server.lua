-- Test Script: Single Server Observer
-- Tests basic observe functionality with one server
-- Replace the address with your actual server's IPv6 address

LOOP_ENABLED = true
local init_flag = get_initialized()

if init_flag == "0" then
    print("=== Single Server Test ===")
    reset_observer()
    
    -- Turn off all LEDs
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    
    -- Observe one server
    local addr = "fda9:e4b2:f3c5:1:fc7f:bef2:5950:1e1b"  -- Replace with your server address
    print("Observing: " .. addr)
    observe_server(addr, "distance")
    
    set_initialized("1")
    print("Initialization complete")
    
else
    -- Main loop - check sensor data
    local data = get_sensor_data()
    
    if data and data[4] then
        local distance = tonumber(data[1])
        local status = tonumber(data[2])
        local timestamp = tonumber(data[3])
        
        print(string.format("Distance: %d mm, Status: %d, Time: %d", 
              distance, status, timestamp))
        
        -- LED feedback based on distance thresholds
        if distance < 50 then
            set_led(1, 1)  -- Very close
            set_led(2, 1)
        elseif distance < 100 then
            set_led(1, 1)  -- Close
            set_led(2, 0)
        else
            set_led(1, 0)  -- Far
            set_led(2, 0)
        end
    else
        print("Waiting for sensor data...")
    end
end
