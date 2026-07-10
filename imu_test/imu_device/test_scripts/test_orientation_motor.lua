-- Orientation-Based Motor Control
-- Enables motor when device is tilted beyond threshold

print("=== Orientation Motor Control ===")

local TILT_THRESHOLD = 30  -- degrees

local imu = get_imu()

if not imu then
    print("ERROR: No IMU data available")
    return
end

print("Current orientation:")
print("  Roll:  " .. imu.roll .. "°")
print("  Pitch: " .. imu.pitch .. "°")

-- Check if tilted beyond threshold
local tilt_magnitude = math.sqrt(imu.roll * imu.roll + imu.pitch * imu.pitch)
print("  Tilt magnitude: " .. string.format("%.1f", tilt_magnitude) .. "°")

if tilt_magnitude > TILT_THRESHOLD then
    print("TILT DETECTED! Enabling motor...")
    if enable_motor(1) then
        print("  Motor ENABLED")
    else
        print("  Motor enable FAILED")
    end
else
    print("Device is stable. Disabling motor...")
    if enable_motor(0) then
        print("  Motor DISABLED")
    else
        print("  Motor disable FAILED")
    end
end

print("Control complete!")
