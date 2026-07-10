-- Test Script: Distance Threshold Alarm
-- Implements a simple proximity alarm with multiple thresholds
-- Uses all 4 LEDs to indicate distance zones

LOOP_ENABLED = true
local init_flag = get_initialized()

-- Distance thresholds in mm
local ZONE_CRITICAL = 30   -- All LEDs flash
local ZONE_CLOSE = 75      -- 3 LEDs on
local ZONE_MEDIUM = 150    -- 2 LEDs on
local ZONE_FAR = 300       -- 1 LED on
                           -- Beyond FAR = all LEDs off

if init_flag == "0" then
    print("=== Distance Alarm Test ===")
    print("Zones: Critical<30mm, Close<75mm, Medium<150mm, Far<300mm")
    reset_observer()
    
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    
    -- Replace with your server address
    observe_server("fda9:e4b2:f3c5:1:fc7f:bef2:5950:1e1b", "distance")
    
    set_initialized("1")
    
else
    local data = get_sensor_data()
    
    if data and data[4] then
        local distance = tonumber(data[1])
        
        if distance < ZONE_CRITICAL then
            -- Critical: All LEDs on (alarm!)
            set_led(1, 1)
            set_led(2, 1)
            set_led(3, 1)
            set_led(4, 1)
            print("CRITICAL: " .. distance .. "mm")
            
        elseif distance < ZONE_CLOSE then
            -- Close: 3 LEDs
            set_led(1, 1)
            set_led(2, 1)
            set_led(3, 1)
            set_led(4, 0)
            print("Close: " .. distance .. "mm")
            
        elseif distance < ZONE_MEDIUM then
            -- Medium: 2 LEDs
            set_led(1, 1)
            set_led(2, 1)
            set_led(3, 0)
            set_led(4, 0)
            print("Medium: " .. distance .. "mm")
            
        elseif distance < ZONE_FAR then
            -- Far: 1 LED
            set_led(1, 1)
            set_led(2, 0)
            set_led(3, 0)
            set_led(4, 0)
            print("Far: " .. distance .. "mm")
            
        else
            -- Beyond far: all off
            set_led(1, 0)
            set_led(2, 0)
            set_led(3, 0)
            set_led(4, 0)
            print("Clear: " .. distance .. "mm")
        end
    end
end
