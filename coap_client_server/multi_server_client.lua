-- Multi-Server Client Script
-- This script observes multiple servers simultaneously and processes their data
-- Each device acts as both server and client, creating a mesh of data exchange

LOOP_ENABLED = true

local init_flag = get_initialized()

if init_flag == "0" then
    print("=== Initializing Multi-Server Client ===")
    
    -- Reset any previous observations
    reset_observer()
    
    -- Turn off all LEDs initially
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    
    -- Configure multiple servers to observe
    -- IMPORTANT: Replace these addresses with your actual device addresses
    -- Get addresses from boot logs: "Device IP Addresses: fd..."
    
    local servers = {
        {addr = "fdfe:3250:ba48:eeff::1", resource = "distance"},  -- Server 1
        {addr = "fdfe:3250:ba48:eeff::2", resource = "distance"},  -- Server 2
        -- Uncomment to add more servers (supports up to 4 total):
        -- {addr = "fdfe:3250:ba48:eeff::3", resource = "distance"},  -- Server 3
        -- {addr = "fdfe:3250:ba48:eeff::4", resource = "distance"},  -- Server 4
    }
    
    print("Starting observations...")
    for i, server in ipairs(servers) do
        print("Observing server " .. i .. ": " .. server.addr)
        -- Use observe_server() directly - avoids intermediate global state issues
        observe_server(server.addr, server.resource)
        -- Small delay between observations
        -- Note: Lua doesn't have native sleep, so we'll process on next iteration
    end
    
    set_initialized("1")
    print("=== Multi-Server Client Initialized ===")
    print("Now receiving data from " .. #servers .. " servers")
    
else
    -- Main processing loop - runs repeatedly after initialization
    
    -- Get sensor data (aggregated from all observed servers)
    local data = get_sensor_data()
    
    if data and data[4] then
        -- Data format: {distance, status, timestamp, valid}
        local distance = tonumber(data[1])
        local status = tonumber(data[2])
        local timestamp = tonumber(data[3])
        
        print(string.format("Data received: distance=%dmm, status=%d, time=%d", 
              distance, status, timestamp))
        
        -- Example 1: LED indicators based on distance thresholds
        if distance < 100 then
            set_led(1, 1)  -- Very close
            set_led(2, 0)
        elseif distance < 300 then
            set_led(1, 0)
            set_led(2, 1)  -- Medium distance
        else
            set_led(1, 0)
            set_led(2, 0)  -- Far away
        end
        
        -- Example 2: Check status byte for sensor health
        if status == 0 then
            set_led(3, 1)  -- Good sensor reading
        else
            set_led(3, 0)  -- Sensor error or out of range
        end
        
        -- LED4 indicates active observation (managed by C code)
        
    else
        -- No data yet - waiting for first notification
        print("Waiting for sensor data from servers...")
        set_led(1, 0)
        set_led(2, 0)
        set_led(3, 0)
    end
    
    -- Note: get_sensor_data() returns the MOST RECENT notification
    -- from ANY of the observed servers. To distinguish between servers,
    -- you would need to check token values in the C code or use
    -- separate resource paths for each server.
end
