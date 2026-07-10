-- Comprehensive IMU Device Test
-- Tests all major functions in sequence

print("=== COMPREHENSIVE IMU DEVICE TEST ===\n")

-- Test 1: IMU Data
print("Test 1: IMU Data Retrieval")
local imu = get_imu()
if imu then
    print("  ✓ IMU data available")
    print("    Roll=" .. string.format("%.1f", imu.roll) .. 
          "° Pitch=" .. string.format("%.1f", imu.pitch) .. 
          "° Yaw=" .. string.format("%.1f", imu.yaw) .. "°")
else
    print("  ✗ No IMU data")
end

-- Test 2: Buffer Statistics
print("\nTest 2: Buffer Statistics")
local stats = get_buffer_stats()
if stats then
    print("  ✓ Buffer stats available")
    print("    Count=" .. stats.count .. " Capacity=" .. stats.capacity)
else
    print("  ✗ No buffer stats")
end

-- Test 3: Motor Control (enable)
print("\nTest 3: Motor Enable")
if enable_motor(1) then
    print("  ✓ Motor enabled successfully")
else
    print("  ✗ Motor enable failed")
end

-- Test 4: Motor Control (disable)
print("\nTest 4: Motor Disable")
if enable_motor(0) then
    print("  ✓ Motor disabled successfully")
else
    print("  ✗ Motor disable failed")
end

-- Test 5: Quaternion data
print("\nTest 5: Quaternion Data")
if imu then
    print("  Quaternion components:")
    print("    r=" .. string.format("%.4f", imu.quat_r))
    print("    i=" .. string.format("%.4f", imu.quat_i))
    print("    j=" .. string.format("%.4f", imu.quat_j))
    print("    k=" .. string.format("%.4f", imu.quat_k))
    
    -- Verify quaternion is normalized
    local magnitude = math.sqrt(imu.quat_r^2 + imu.quat_i^2 + 
                                imu.quat_j^2 + imu.quat_k^2)
    print("    Magnitude: " .. string.format("%.4f", magnitude))
    if math.abs(magnitude - 1.0) < 0.01 then
        print("  ✓ Quaternion is normalized")
    else
        print("  ⚠ Quaternion may not be normalized")
    end
end

print("\n=== ALL TESTS COMPLETE ===")
