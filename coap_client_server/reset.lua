-- Reset Script - Run once to reset device state
local init_flag = get_initialized()
print("Current initialization flag: " .. tostring(init_flag) )
LOOP_ENABLED = false  -- Don't loop this script
reset_observer()
set_led(1, 0)
set_led(2, 0)
set_led(3, 0)
set_led(4, 0)


