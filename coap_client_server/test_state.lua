-- Simple Test: Counter that increments every second
-- Shows the LOOP_ENABLED flag in action

LOOP_ENABLED = true  -- Enable looping for this script

if get_initialized() == 0 then
    print("\n=== Starting Counter Test ===")
    print("This will count up every second")
    print("LOOP_ENABLED = true")
    set_initialized(1)  -- Use this as our counter (starts at 1)
else
    local count = get_initialized()
    print("Counter: " .. count)
    set_initialized(count + 1)  -- Increment the counter
end
