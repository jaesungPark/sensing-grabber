#include <iostream>
#include <vector>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include <iomanip>
#include <algorithm>

using namespace std;

/**
 * @brief Video buffer structure for V4L2 capture
 * Used to store memory-mapped video buffer information:
 * - start: Pointer to the mapped memory region
 * - length: Size of the buffer in bytes
 */
struct VideoBuffer { void* start; size_t length; };

/**
 * @brief V4L2 Camera wrapper class
 * Provides camera operations based on Video4Linux2 interface
 * Supports memory-mapped mode (MMAP) for video frame capture
 */
class CameraV4L2 {
public:
    int fd;                              // Device file descriptor
    string dev_name;                     // Device node path, e.g., /dev/video0
    vector<VideoBuffer> buffers;         // Video buffer list (for MMAP mode)
    long long last_ts = 0;               // Last frame timestamp (microseconds), used for interval calculation

    /**
     * @brief Constructor - Initialize V4L2 camera
     * @param name Device node path
     * 
     * Initialization flow:
     * 1. Open V4L2 device node
     * 2. Request 4 video buffers (MMAP mode)
     * 3. Map buffers to user-space memory
     * 4. Queue buffers to capture queue
     * 5. Start video streaming
     */
    CameraV4L2(string name) : dev_name(name) {
        // Open device node, O_RDWR allows both read and write
        fd = open(dev_name.c_str(), O_RDWR);
        
        // V4L2 buffer request structure
        // count=4: Request 4 buffers
        // type=VIDEO_CAPTURE: Video capture type
        // memory=MMAP: Memory mapped mode (user-space direct access to kernel buffers)
        v4l2_requestbuffers req = {4, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP};
        ioctl(fd, VIDIOC_REQBUFS, &req);
        
        // For each buffer, perform the following operations:
        // 1. Query buffer info (get offset and size)
        // 2. Map kernel buffer to user-space
        // 3. Queue buffer to capture queue (available for hardware to fill)
        for (int i = 0; i < 4; ++i) {
            v4l2_buffer buf = {0};
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE; 
            buf.memory = V4L2_MEMORY_MMAP; 
            buf.index = i;
            ioctl(fd, VIDIOC_QUERYBUF, &buf);
            
            // mmap: Map kernel buffer to user-space
            // PROT_READ|PROT_WRITE: Read and write access
            // MAP_SHARED: Shared mapping mode (changes visible to all mappings)
            void* ptr = mmap(NULL, buf.length, PROT_READ|PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
            buffers.push_back({ptr, buf.length});
            
            // VIDIOC_QBUF: Queue buffer to capture queue
            // Hardware will fill frame data, then can be dequeued with DQBUF
            ioctl(fd, VIDIOC_QBUF, &buf);
        }
        
        // Start video streaming
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        ioctl(fd, VIDIOC_STREAMON, &type);
    }

    /**
     * @brief Dequeue operation - Get one frame of video data
     * @param idx [output] Buffer index
     * @return Timestamp in microseconds, -1 on failure
     * 
     * VIDIOC_DQBUF: Dequeue completed buffer from capture queue
     * Returned timestamp contains seconds and microseconds, converted to pure microseconds
     */
    long long dq(int &idx) {
        v4l2_buffer buf = {0};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE; 
        buf.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) return -1;
        idx = buf.index;
        // Convert timestamp to microseconds: seconds * 1000000 + microseconds
        return (long long)buf.timestamp.tv_sec * 1000000LL + buf.timestamp.tv_usec;
    }

    /**
     * @brief Queue operation - Return buffer to capture queue
     * @param idx Buffer index
     * 
     * VIDIOC_QBUF: Return buffer to capture queue for hardware to fill again
     * This enables circular buffer usage
     */
    void q(int idx) {
        v4l2_buffer buf = {0};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE; 
        buf.memory = V4L2_MEMORY_MMAP; 
        buf.index = idx;
        ioctl(fd, VIDIOC_QBUF, &buf);
    }
};

int main() {
    // Device node list - 4 cameras corresponding to V4L2 devices
    vector<string> dev_nodes = {"/dev/video0", "/dev/video1", "/dev/video2", "/dev/video3"};
    vector<CameraV4L2*> cams;
    
    // Initialize all cameras
    for (auto& node : dev_nodes) cams.push_back(new CameraV4L2(node));

    cout << "Step 1: Draining initial buffers (10 frames)..." << endl;
    // Step 1: Drain initial buffers
    // When camera just starts, buffers may contain old data/residual frames
    // Need to dequeue some frames to get the latest real-time data
    for (int f = 0; f < 10; ++f) {
        for (int i = 0; i < 4; ++i) {
            int idx; 
            cams[i]->dq(idx);  // Dequeue one frame
            cams[i]->q(idx);   // Return buffer
        }
    }

    cout << "Step 2: Start Force-Alignment..." << endl;
    long long ts[4];   // Timestamps for 4 cameras
    int idx[4];        // Buffer indices for 4 cameras

    // Initial capture - Get current frame timestamps from all cameras
    for (int i = 0; i < 4; ++i) ts[i] = cams[i]->dq(idx[i]);

    /**
     * Step 2: Force Alignment
     * 
     * Purpose: Let 4 cameras capture frames at the same moment (or as close as possible)
     * 
     * Algorithm:
     * 1. Find the frame with the maximum (newest) timestamp among current 4 frames
     * 2. If any camera lags behind the "newest" by more than 5ms:
     *    - Drop that camera's current frame (captured too early)
     *    - Capture a new frame from that camera
     *    - Repeat checking until all cameras are within 5ms of the maximum timestamp
     * 
     * Why 5ms tolerance?
     * - Assuming cameras run at 20Hz (50ms/frame)
     * - 5ms tolerance corresponds to 10% of frame period, sufficient for hardware delays
     */
    bool aligned = false;
    int retry = 0;
    while (!aligned && retry < 100) {
        // Find the maximum timestamp (newest moment) among current 4 frames
        long long max_ts = *max_element(ts, ts + 4);
        aligned = true;  // Assume aligned first, set to false if problem found

        // Iterate all cameras, check if synchronized with newest frame
        for (int i = 0; i < 4; ++i) {
            // If a camera lags behind the fastest one by more than 5ms (5000 microseconds)
            while (max_ts - ts[i] > 5000) {
                cout << "  [Align] Cam " << i << " is slow (Diff: " << (max_ts - ts[i])/1000.0 << "ms). Skipping..." << endl;
                cams[i]->q(idx[i]);           // Drop current frame (too old)
                ts[i] = cams[i]->dq(idx[i]); // Capture new frame
                aligned = false;              // Mark as not aligned
                // Update maximum to prevent infinite loop (when this camera catches up)
                max_ts = max(max_ts, ts[i]); 
            }
        }
        retry++;
    }

    // Release the alignment frame
    // After alignment, each camera holds a synchronized frame
    // To avoid duplicate processing of this frame, release it back to capture queue
    for (int i = 0; i < 4; ++i) cams[i]->q(idx[i]);

    cout << "Step 3: All cameras aligned. Starting Monitor..." << endl;
    
    // Print header
    // Idx: Frame index
    // CamN_TS: Camera N timestamp (microseconds)
    // Intv: Time interval from previous frame for this camera (milliseconds)
    // Diff_ms: Maximum timestamp difference among 4 cameras (milliseconds)
    // Status: Sync status (<1ms is SYNC, otherwise OFFSET)
    printf("\nIdx   | Cam0_TS          Intv   | Cam1_TS          Intv   | Cam2_TS          Intv   | Cam3_TS          Intv   | Diff_ms | Status\n");
    printf("%s\n", string(145, '-').c_str());

    int frame_count = 0;
    while (true) {
        // Capture one frame from each of the 4 cameras simultaneously
        for (int i = 0; i < 4; ++i) ts[i] = cams[i]->dq(idx[i]);

        // Calculate minimum and maximum timestamps among 4 cameras
        long long min_v = *min_element(ts, ts+4), max_v = *max_element(ts, ts+4);
        // Maximum time difference (milliseconds)
        double max_diff = (max_v - min_v) / 1000.0;

        // Print detailed information
        // Frame number, camera timestamps, frame intervals, max difference, sync status
        printf("%-5d | %-16lld %-6.2f | %-16lld %-6.2f | %-16lld %-6.2f | %-16lld %-6.2f | %-7.3f | %s\n",
               frame_count++, 
               ts[0], (cams[0]->last_ts==0?0:(ts[0]-cams[0]->last_ts)/1000.0),
               ts[1], (cams[1]->last_ts==0?0:(ts[1]-cams[1]->last_ts)/1000.0),
               ts[2], (cams[2]->last_ts==0?0:(ts[2]-cams[2]->last_ts)/1000.0),
               ts[3], (cams[3]->last_ts==0?0:(ts[3]-cams[3]->last_ts)/1000.0),
               max_diff, (max_diff < 1.0 ? "[ SYNC ]" : "[ OFFSET ]"));

        // Update each camera's last_ts and return buffer
        for (int i = 0; i < 4; ++i) { 
            cams[i]->last_ts = ts[i]; 
            cams[i]->q(idx[i]); 
        }
        
        // Sleep 10ms before capturing next frame
        // Adjust sleep time according to actual requirements
        usleep(10000); 
    }
    return 0;
}
