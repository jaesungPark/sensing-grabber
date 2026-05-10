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
#include <cmath>

using namespace std;

struct VideoBuffer { void* start = nullptr; size_t length = 0; };

class CameraV4L2
{
public:
    int fd = -1;
    string dev_name;
    vector<VideoBuffer> buffers;

    explicit CameraV4L2(const string& name) : dev_name(name)
    {
        fd = open(dev_name.c_str(), O_RDWR);
        if (fd < 0) {
            perror(("open failed: " + dev_name).c_str());
            throw runtime_error("open failed");
        }

        v4l2_requestbuffers req = {};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
            perror(("VIDIOC_REQBUFS failed: " + dev_name).c_str());
            throw runtime_error("REQBUFS failed");
        }

        buffers.clear();
        for (int i = 0; i < 4; ++i) {
            v4l2_buffer buf = {};
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;
            if (ioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
                perror(("VIDIOC_QUERYBUF failed: " + dev_name).c_str());
                throw runtime_error("QUERYBUF failed");
            }

            void* ptr = mmap(NULL, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
            if (ptr == MAP_FAILED) {
                perror(("mmap failed: " + dev_name).c_str());
                throw runtime_error("mmap failed");
            }
            buffers.push_back({ptr, buf.length});

            if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
                perror(("VIDIOC_QBUF failed: " + dev_name).c_str());
                throw runtime_error("QBUF failed");
            }
        }

        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (ioctl(fd, VIDIOC_STREAMON, &type) < 0) {
            perror(("VIDIOC_STREAMON failed: " + dev_name).c_str());
            throw runtime_error("STREAMON failed");
        }
    }

    ~CameraV4L2()
    {
        if (fd >= 0) {
            int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            ioctl(fd, VIDIOC_STREAMOFF, &type);
            for (auto& b : buffers) {
                if (b.start) {
                    munmap(b.start, b.length);
                }
            }
            close(fd);
        }
    }

    long long dq(int& idx)
    {
        v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
            return -1;
        }
        idx = buf.index;
        // buf.timestamp.tv_sec * 1e6 + tv_usec
        return (long long)buf.timestamp.tv_sec * 1000000LL + buf.timestamp.tv_usec;
    }

    void q(int idx)
    {
        v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = idx;
        ioctl(fd, VIDIOC_QBUF, &buf);
    }
};

static long long llabsll(long long x) { return x < 0 ? -x : x; }

int main(int argc, char** argv)
{
    // Args:
    //   1) fps (default 20)
    //   2) tol_ms (default 2.0)
    //   3) max_frames (default 30)
    //   4,5,6) optional: expected delay us for cam1, cam2, cam3 (e.g. pcie_init_card0.sh camera_triger_delay[1..3])
    double fps = (argc >= 2) ? atof(argv[1]) : 20.0;
    double tol_ms = (argc >= 3) ? atof(argv[2]) : 2.0;
    int max_frames = (argc >= 4) ? atoi(argv[3]) : 30;
    bool use_config_delays = (argc >= 7);
    long long config_delay_us[3] = {0, 0, 0};
    if (use_config_delays) {
        config_delay_us[0] = (long long)atoll(argv[4]);
        config_delay_us[1] = (long long)atoll(argv[5]);
        config_delay_us[2] = (long long)atoll(argv[6]);
    }

    if (fps <= 0) {
        cerr << "Invalid fps\n";
        return 1;
    }

    // Expect 0/90/180/270 => quarter period steps (or use config delays if provided).
    long long period_us = (long long)llround(1000000.0 / fps);
    long long step_us = period_us / 4; // 90deg step
    long long tol_us = (long long)llround(tol_ms * 1000.0);

    vector<string> dev_nodes = {"/dev/video0", "/dev/video1", "/dev/video2", "/dev/video3"};
    vector<CameraV4L2*> cams;
    cams.reserve(4);

    try {
        for (auto& node : dev_nodes) {
            cams.push_back(new CameraV4L2(node));
        }
    } catch (...) {
        for (auto* c : cams) delete c;
        return 1;
    }

    // Drain a bit to reduce stale buffers.
    for (int f = 0; f < 10; ++f) {
        for (int i = 0; i < 4; ++i) {
            int idx;
            long long ts = cams[i]->dq(idx);
            if (ts >= 0) cams[i]->q(idx);
        }
    }

    cout << "=== delay_verify_4ch ===\n";
    cout << "fps=" << fps << " period_us=" << period_us
         << " step_us(90deg)=" << step_us << " tol_us=" << tol_us << "\n";
    if (use_config_delays) {
        cout << "Expected (config): cam0=0us, cam1=" << config_delay_us[0] << "us, cam2=" << config_delay_us[1] << "us, cam3=" << config_delay_us[2] << "us (relative to cam0)\n\n";
    } else {
        cout << "Expected: cam0=0us, cam1=+1*step, cam2=+2*step, cam3=+3*step (relative to cam0)\n\n";
    }

    int idx[4] = {0,0,0,0};
    int frame_count = 0;

    while (frame_count < max_frames) {
        // Fix cam0 to one frame, and find matching frames on cam1~cam3.
        long long ts0 = -1;
        while (ts0 < 0) {
            ts0 = cams[0]->dq(idx[0]);
            if (ts0 >= 0) break;
            usleep(1000);
        }

        long long expected_rel[4];
        expected_rel[0] = 0;
        if (use_config_delays) {
            expected_rel[1] = config_delay_us[0];
            expected_rel[2] = config_delay_us[1];
            expected_rel[3] = config_delay_us[2];
        } else {
            expected_rel[1] = step_us;
            expected_rel[2] = 2 * step_us;
            expected_rel[3] = 3 * step_us;
        }
        bool ok = true;

        long long ts_rel[4] = {0, 0, 0, 0};
        bool found_cam[4] = {true, false, false, false}; // cam0 is already fixed by ts0
        for (int cam = 1; cam < 4; ++cam) {
            // Search up to N frames for cam that matches expected offset from ts0.
            const int max_skip = 30;
            bool found = false;
            for (int k = 0; k < max_skip; ++k) {
                int local_idx;
                long long tsi = cams[cam]->dq(local_idx);
                if (tsi < 0) continue;

                long long d_us = tsi - ts0;
                // We expect tsi to be around ts0 + expected_rel[cam]
                if (llabsll(d_us - expected_rel[cam]) <= tol_us) {
                    idx[cam] = local_idx;
                    ts_rel[cam] = d_us;
                    found = true;
                    found_cam[cam] = true;
                    break; // accept this frame
                }

                // Not the right relative frame: drop it (return to queue).
                cams[cam]->q(local_idx);
            }

            if (!found) {
                ok = false;
                break;
            }
        }

        long long ts1 = (ok ? ts0 + ts_rel[1] : 0);
        long long ts2 = (ok ? ts0 + ts_rel[2] : 0);
        long long ts3 = (ok ? ts0 + ts_rel[3] : 0);

        double off01_ms = found_cam[1] ? (ts_rel[1] / 1000.0) : 0.0;
        double off02_ms = found_cam[2] ? (ts_rel[2] / 1000.0) : 0.0;
        double off03_ms = found_cam[3] ? (ts_rel[3] / 1000.0) : 0.0;

        cout << setw(4) << frame_count
             << " | ts0=" << ts0
             << " | off01=" << fixed << setprecision(3) << off01_ms << "ms"
             << " off02=" << fixed << setprecision(3) << off02_ms << "ms"
             << " off03=" << fixed << setprecision(3) << off03_ms << "ms"
             << " | " << (ok ? "PASS" : "FAIL") << "\n";

        // Return buffers
        cams[0]->q(idx[0]);
        for (int cam = 1; cam < 4; ++cam) {
            if (found_cam[cam]) {
                cams[cam]->q(idx[cam]);
            }
        }

        frame_count++;
        usleep(2000); // small pacing
    }

    for (auto* c : cams) delete c;
    return 0;
}

