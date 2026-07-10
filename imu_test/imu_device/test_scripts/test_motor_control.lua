-- Motor Control Test
-- Tests motor enable/disable and control functions

print("=== Motor Control Test ===")

-- Test motor enable
print("Enabling motor...")
local result = enable_motor(1)
if result then
    print("  Motor ENABLED")
else
    print("  Motor enable FAILED")
end

-- Brief delay to show enabled state
-- (In real scenario, you'd wait for actual motor operation)

-- Test motor disable
print("Disabling motor...")
result = enable_motor(0)
if result then
    print("  Motor DISABLED")
else
    print("  Motor disable FAILED")
end

print("Motor control test complete!")
