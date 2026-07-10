-- IMU Motion Detection Test
-- Detects orientation changes and motion patterns

print("=== IMU Motion Detection ===")

local imu = get_imu()

if not imu then
    print("ERROR: No IMU data")
    return
end

-- Check orientation
print("Orientation Analysis:")
if math.abs(imu.roll) < 15 and math.abs(imu.pitch) < 15 then
    print("  Device is FLAT")
elseif imu.pitch > 45 then
    print("  Device is TILTED FORWARD")
elseif imu.pitch < -45 then
    print("  Device is TILTED BACKWARD")
elseif imu.roll > 45 then
    print("  Device is TILTED RIGHT")
elseif imu.roll < -45 then
    print("  Device is TILTED LEFT")
else
    print("  Device is at an ANGLE")
end

-- Check if upside down
if imu.roll > 150 or imu.roll < -150 then
    print("  WARNING: Device appears UPSIDE DOWN!")
end

-- Yaw direction
if imu.yaw > 0 then
    print("  Heading: " .. imu.yaw .. "° (Clockwise from North)")
else
    print("  Heading: " .. (360 + imu.yaw) .. "° (Counterclockwise from North)")
end

print("\nMotion complete!")
