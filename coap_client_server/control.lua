LOOP_ENABLED = true 
local init_flag = get_initialized()
if init_flag == "0" then
    reset_observer()
    set_led(1, 0)
    set_led(2, 0)
    set_led(3, 0)
    set_led(4, 0)
    -- Use observe_server() directly with address and resource
    observe_server("fd46:85df:88c3:2f3a:0:0:0:2", "distance")
    set_initialized("1")
    
else
    local data = get_sensor_data()
    print("init_flag = " .. init_flag)
    if data and data[4] then 
        local distance = tonumber(data[1])  
        if distance < 100 then
            print("LED on")
            set_led(1, 1)
        else
            set_led(1, 0)
        end
    else
        print("Waiting for sensor data...")
        set_led(2, 0)
    end
end
