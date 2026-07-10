-- Example: Using History Queue (Proper FIFO)
-- This script shows how to access past sensor data from the queue

-- Start observing a server
observe_server("fd46:85df:88c3:2f3a::2", "sensor")

-- Wait for some data to accumulate
k_sleep(5000)  -- 5 seconds

-- Queue structure: [oldest] ← ← ← [newest]
-- get_history(0) = newest (most recent)
-- get_history(N) = oldest (N = count-1)

-- Get most recent reading
current = get_history(0)
if current then
    print("NEWEST distance: " .. current[1] .. " mm")
    print("Timestamp: " .. current[3])
end

-- Get previous reading
previous = get_history(1)
if previous then
    print("Previous distance: " .. previous[1] .. " mm")
    print("Timestamp: " .. previous[3])
end

-- Check how many entries in queue
count = tonumber(get_history_count())
print("\nTotal queue entries: " .. count)

-- Get oldest reading
if count > 0 then
    oldest = get_history(count - 1)
    if oldest then
        print("OLDEST distance: " .. oldest[1] .. " mm")
        print("Timestamp: " .. oldest[3])
    end
end

-- Print last 10 readings (newest to oldest)
print("\nLast 10 readings (newest → oldest):")
local max_display = math.min(10, count)
for i = 0, max_display - 1 do
    local data = get_history(i)
    if data then
        print("  [" .. i .. "] Distance: " .. data[1] .. " mm at time " .. data[3])
    end
end

-- Calculate average over last 5 readings
local sum = 0
local valid_count = 0
local max_avg = math.min(5, count)
for i = 0, max_avg - 1 do
    local data = get_history(i)
    if data then
        sum = sum + tonumber(data[1])
        valid_count = valid_count + 1
    end
end

if valid_count > 0 then
    local avg = sum / valid_count
    print("\nAverage distance (last " .. valid_count .. "): " .. avg .. " mm")
end

-- Detect trend (increasing or decreasing)
if count >= 3 then
    local d0 = tonumber(get_history(0)[1])  -- newest
    local d1 = tonumber(get_history(1)[1])
    local d2 = tonumber(get_history(2)[1])  -- older
    
    if d0 > d1 and d1 > d2 then
        print("\nTrend: Distance INCREASING (moving away)")
    elseif d0 < d1 and d1 < d2 then
        print("Trend: Distance DECREASING (moving closer)")
    else
        print("Trend: Stable or fluctuating")
    end
end
