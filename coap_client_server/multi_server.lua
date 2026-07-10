LOOP_ENABLED = true
local init_flag = get_initialized()
local iteration_count = 0

if init_flag == "0" then
    -- Use observe_server() directly - avoids intermediate global state issues
    observe_server("fda9:e4b2:f3c5:1:1727:79eb:29e9:89d6", "distance")
    observe_server("fda9:e4b2:f3c5:1:6ac3:10ae:c2a0:671e", "distance")
    set_initialized("1")

else
    local sensor1 = get_sensor_data_by_resource("fda9:e4b2:f3c5:1:1727:79eb:29e9:89d6", "distance")
    if sensor1 then
        local distance1 = tonumber(sensor1[1])
        if distance1 < 100 then
            set_led(1, 1)
        else
            set_led(1, 0)
        end
    else
        set_led(1, 0)
    end
    local sensor2 = get_sensor_data_by_resource("fda9:e4b2:f3c5:1:6ac3:10ae:c2a0:671e", "distance")
    if sensor2 then
        local distance2 = tonumber(sensor2[1])
        if distance2 < 100 then
            set_led(3, 1)
        else
            set_led(3, 0)
        end
    else
        set_led(3, 0)
    end
end