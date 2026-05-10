std_msgs/Header header

# Camera metrics
string camera_namespace
float32 fps
float32 latency_ms
int64 total_frames
int64 dropped_frames

# GPU metrics
float32 gpu_usage_percent
float32 gpu_memory_usage_percent
float32 gpu_temperature

# System metrics
float32 cpu_usage_percent
float32 memory_usage_percent
