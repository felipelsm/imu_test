-- Buffer Statistics Test
-- Displays circular buffer information

print("=== Buffer Statistics ===")

local stats = get_buffer_stats()

if stats then
    print("Buffer Information:")
    print("  Total entries: " .. stats.count)
    print("  Head index:    " .. stats.head)
    print("  Tail index:    " .. stats.tail)
    print("  Capacity:      " .. stats.capacity)
    
    -- Calculate usage percentage
    local usage_percent = (stats.count / stats.capacity) * 100
    print("  Usage:         " .. string.format("%.1f", usage_percent) .. "%")
    
    if stats.count == 0 then
        print("  Status: EMPTY")
    elseif stats.count == stats.capacity then
        print("  Status: FULL (will overwrite oldest data)")
    else
        print("  Status: OK")
    end
else
    print("ERROR: Could not retrieve buffer statistics")
end

print("\nStats complete!")
