-- Basic IMU Data Test
-- Tests basic IMU sensor data retrieval

print("=== IMU Basic Test ===")

-- Get IMU data
local imu = get_imu()

if imu then
    print("IMU Data Available:")
    print("  Quaternion: r=" .. imu.quat_r .. ", i=" .. imu.quat_i .. 
          ", j=" .. imu.quat_j .. ", k=" .. imu.quat_k)
    print("  Euler Angles:")
    print("    Roll:  " .. imu.roll .. " degrees")
    print("    Pitch: " .. imu.pitch .. " degrees")
    print("    Yaw:   " .. imu.yaw .. " degrees")
    print("  Accuracy: " .. imu.accuracy)
    print("  Timestamp: " .. imu.timestamp)
else
    print("ERROR: No IMU data available")
end

print("Test complete!")
