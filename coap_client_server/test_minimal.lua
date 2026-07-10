-- Test Script: Minimal Observer Test
-- Simplest possible test - just observe and print data
-- Good for debugging connection issues

LOOP_ENABLED = true
local init_flag = get_initialized()

if init_flag == "0" then
    print("=== Minimal Observer Test ===")
    reset_observer()
    
    -- Replace with your server address
    local addr = "fda9:e4b2:f3c5:1:fc7f:bef2:5950:1e1b"
    print("Connecting to: " .. addr)
    
    local ok = observe_server(addr, "distance")
    if ok then
        print("observe_server returned success")
    else
        print("observe_server returned failure")
    end
    
    set_initialized("1")
    
else
    local data = get_sensor_data()
    
    if data then
        print("Data received:")
        print("  [1] distance: " .. tostring(data[1]))
        print("  [2] status: " .. tostring(data[2]))
        print("  [3] timestamp: " .. tostring(data[3]))
        print("  [4] valid: " .. tostring(data[4]))
    else
        print("No data yet (data is nil)")
    end
end
