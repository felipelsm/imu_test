-- Test Script: Multi-Server Comparison
-- Observes two servers and compares their distance readings
-- LED1/2 = Server 1 close/far, LED3/4 = Server 2 close/far

LOOP_ENABLED = true
local init_flag = get_initialized()

-- Configuration - replace with your actual server addresses
local SERVER1 = "fda9:e4b2:f3c5:1:9b4a:de26:49fd:3cf5"
local SERVER2 = "fda9:e4b2:f3c5:1:ce8a:8a26:ffe9:4b6f"
local THRESHOLD = 100  -- mm

if init_flag == "0" then
    print("=== Multi-Server Comparison Test ===")
    print("Server 1: " .. SERVER1)
    print("Server 2: " .. SERVER2)
    print("Threshold: " .. THRESHOLD .. "mm")
    
    reset_observer()
    
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    
    -- Observe both servers
    observe_server(SERVER1, "distance")
    observe_server(SERVER2, "distance")
    
    set_initialized("1")
    print("Observing both servers...")
    
else
    -- Get data from both servers
    local data1 = get_sensor_data_by_address(SERVER1)
    local data2 = get_sensor_data_by_address(SERVER2)
    
    local dist1 = nil
    local dist2 = nil
    
    -- Process Server 1
    if data1 then
        dist1 = tonumber(data1[1])
        if dist1 < THRESHOLD then
            set_led(1, 1)  -- Server 1 close indicator
            set_led(2, 0)
        else
            set_led(1, 0)
            set_led(2, 1)  -- Server 1 far indicator
        end
    else
        set_led(1, 0)
        set_led(2, 0)
    end
    
    -- Process Server 2
    if data2 then
        dist2 = tonumber(data2[1])
        if dist2 < THRESHOLD then
            set_led(3, 1)  -- Server 2 close indicator
            set_led(4, 0)
        else
            set_led(3, 0)
            set_led(4, 1)  -- Server 2 far indicator
        end
    else
        set_led(3, 0)
        set_led(4, 0)
    end
    
    -- Print comparison
    if dist1 and dist2 then
        local diff = math.abs(dist1 - dist2)
        print(string.format("S1: %dmm, S2: %dmm, Diff: %dmm", dist1, dist2, diff))
        
        if dist1 < dist2 then
            print("Server 1 is closer")
        elseif dist2 < dist1 then
            print("Server 2 is closer")
        else
            print("Equal distance")
        end
    elseif dist1 then
        print("S1: " .. dist1 .. "mm (S2 no data)")
    elseif dist2 then
        print("S2: " .. dist2 .. "mm (S1 no data)")
    else
        print("Waiting for data from both servers...")
    end
end
