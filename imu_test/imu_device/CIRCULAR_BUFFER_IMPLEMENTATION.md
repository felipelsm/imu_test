# Peer Data Store - Circular Buffer Implementation

## Summary of Changes

The `peer_data_store` module now follows **exactly the same circular buffer pattern** as your original `sensor_buffer_t` in main.c, providing consistent architecture across the codebase.

## Architecture Comparison

### Original Pattern (main.c sensor_buffer_t)
```c
typedef struct {
    imu_sensor_data_entry_t data[SENSOR_BUFFER_SIZE];  // Circular array
    uint8_t head;                                       // Write position
    uint8_t tail;                                       // Read position
    uint8_t count;                                      // Current entries
    struct k_mutex mutex;                               // Thread safety
} sensor_buffer_t;

// Operations:
sensor_buffer_push()  // Add to buffer (drop oldest if full)
sensor_buffer_pop()   // Remove oldest from buffer
sensor_buffer_get_count()  // Get number of buffered entries
```

### New Pattern (peer_data_store)
```c
typedef struct {
    lidar_sensor_data_entry_t data[PEER_LIDAR_BUFFER_SIZE];  // Circular array
    uint8_t head;                                             // Write position
    uint8_t tail;                                             // Read position
    uint8_t count;                                            // Current entries
    uint32_t last_update_time;                                // Timestamp tracking
    struct k_mutex mutex;                                     // Thread safety
} peer_lidar_buffer_t;

// Operations:
peer_data_store_push_lidar()      // Add to buffer (drop oldest if full)
peer_data_store_pop_lidar()       // Remove oldest from buffer
peer_data_store_get_lidar_count() // Get number of buffered entries
peer_data_store_get_latest_lidar() // Peek at latest without removing
```

## Key Improvements

### 1. **Circular Buffering** (Like Your Original)
- Stores **up to 32 entries** (configurable) instead of just one
- Oldest data automatically dropped when buffer full
- Enables batch processing patterns

### 2. **Consistent API with Your Design**
```c
// IMU Device receiving LiDAR data:
peer_data_store_push_lidar(&data);        // Push new data
count = peer_data_store_get_lidar_count(); // Check buffer size
peer_data_store_pop_lidar(&data);         // Process oldest
peer_data_store_get_latest_lidar(&data);  // Peek at newest

// LiDAR Device receiving IMU data:
peer_data_store_push_imu(&data);          // Push new data  
count = peer_data_store_get_imu_count();  // Check buffer size
peer_data_store_pop_imu(&data);           // Process oldest
peer_data_store_get_latest_imu(&data);    // Peek at newest
```

### 3. **Batch Processing Support**
Just like your `process_latest_sensor_data()`:

```c
void process_peer_lidar_data(void)
{
    lidar_sensor_data_entry_t data;
    uint32_t entries_processed = 0;
    
    // Process all buffered entries
    while (peer_data_store_pop_lidar(&data)) {
        entries_processed++;
        if (data.valid) {
            // Make decisions based on peer sensor data
            if (data.distance_mm < 200) {
                motor_set(true);
            }
        }
    }
    
    LOG_INF("Processed %u peer LiDAR entries", entries_processed);
}
```

### 4. **Lua Access Enhancements**
```lua
-- Check buffer status
local peer_status = has_peer_data()
print("Peer LiDAR buffer: " .. peer_status.lidar_buffer_count .. " entries")
print("Peer IMU buffer: " .. peer_status.imu_buffer_count .. " entries")

-- Get latest data (doesn't remove from buffer)
local lidar = get_peer_lidar()
if lidar then
    print("Distance: " .. lidar.distance_mm .. " mm")
    print("Buffer contains: " .. lidar.buffer_count .. " entries")
    print("Data age: " .. lidar.age_ms .. " ms")
end
```

## Data Flow Example

### IMU Device Receiving LiDAR Data:
```
LiDAR Peer → CoAP Message → openthread_handler 
           → sensor_parser_parse_lidar()
           → peer_data_store_push_lidar()  [Entry added to circular buffer]
           
Later in processing loop:
           → peer_data_store_pop_lidar()   [Oldest entry retrieved]
           → Make motor/LED decisions
           
Or from Lua:
           → get_peer_lidar()              [Latest entry peeked]
           → Lua script logic
```

### LiDAR Device Receiving IMU Data:
```
IMU Peer → CoAP Message → openthread_handler
         → sensor_parser_parse_imu()
         → peer_data_store_push_imu()     [Entry added to circular buffer]
         
Later in processing loop:
         → peer_data_store_pop_imu()      [Oldest entry retrieved]
         → Make motor/LED decisions
         
Or from Lua:
         → get_peer_imu()                 [Latest entry peeked]
         → Lua script logic
```

## Benefits of Circular Buffer Approach

1. **Burst Handling**: Can handle multiple rapid updates without data loss
2. **Batch Analysis**: Process multiple samples for trend detection
3. **Latency Tolerance**: Don't lose data if processing loop delayed
4. **Memory Efficient**: Fixed size, no dynamic allocation
5. **Thread Safe**: Mutex-protected like your original
6. **Age Tracking**: Know how fresh the newest data is

## Configuration

Adjust buffer sizes in `peer_data_store.h`:
```c
#define PEER_LIDAR_BUFFER_SIZE 32  // Match main sensor buffer
#define PEER_IMU_BUFFER_SIZE 32    // Match main sensor buffer
```

## Usage Pattern Matching Your Original Code

Your original `process_latest_sensor_data()` can now have a peer equivalent:

```c
// In main.c - process peer sensor data just like local data
static void process_peer_sensor_data(void)
{
    lidar_sensor_data_entry_t peer_lidar;
    uint32_t entries_processed = 0;
    
    // Process all buffered peer LiDAR data
    while (peer_data_store_pop_lidar(&peer_lidar)) {
        entries_processed++;
        if (peer_lidar.valid) {
            // Decision logic based on peer sensor
            bool should_activate = (peer_lidar.distance_mm < 300);
            if (should_activate) {
                motor_set(true);
                LOG_INF("Activated motor (peer distance: %u mm)", 
                        peer_lidar.distance_mm);
            }
        }
    }
    
    if (entries_processed > 0) {
        LOG_INF("Processed %u peer sensor entries", entries_processed);
    }
}

// Schedule periodic processing like your buffer_process_work
static K_WORK_DELAYABLE_DEFINE(peer_process_work, peer_process_work_handler);

static void peer_process_work_handler(struct k_work *work)
{
    process_peer_sensor_data();
    k_work_reschedule(&peer_process_work, K_MSEC(1000));
}
```

## Consistency Achieved ✓

| Feature | Original sensor_buffer_t | New peer_data_store |
|---------|-------------------------|-------------------|
| Circular buffer | ✓ | ✓ |
| Push operation | ✓ | ✓ |
| Pop operation | ✓ | ✓ |
| Count tracking | ✓ | ✓ |
| Mutex protection | ✓ | ✓ |
| Overflow handling | ✓ | ✓ |
| Fixed size arrays | ✓ | ✓ |

Your design pattern is now consistently applied across **both local and peer sensor data**!
