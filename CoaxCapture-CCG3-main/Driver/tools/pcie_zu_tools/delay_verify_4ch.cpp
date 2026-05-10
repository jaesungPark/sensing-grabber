#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/videodev2.h>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cerrno>
#include <ctime>

using namespace std;

static string fourcc_str(__u32 f)
{
    string s(4, ' ');
    s[0] = (char)(f & 0xff);
    s[1] = (char)((f >> 8) & 0xff);
    s[2] = (char)((f >> 16) & 0xff);
    s[3] = (char)((f >> 24) & 0xff);
    return s;
}

static bool mkdir_p(const string& path)
{
    if (path.empty())
        return false;
    string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) {
            if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST)
                return false;
        }
    }
    if (mkdir(path.c_str(), 0755) != 0 && errno != EEXIST)
        return false;
    return true;
}

struct VideoBuffer { void* start = nullptr; size_t length = 0; };

class CameraV4L2
{
public:
    int fd = -1;
    string dev_name;
    vector<VideoBuffer> buffers;
    __u32 cap_width = 0;
    __u32 cap_height = 0;
    __u32 cap_pixelformat = 0;

    explicit CameraV4L2(const string& name) : dev_name(name)
    {
        fd = open(dev_name.c_str(), O_RDWR);
        if (fd < 0) {
            perror(("open failed: " + dev_name).c_str());
            throw runtime_error("open failed");
        }

        v4l2_format gfmt = {};
        gfmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (ioctl(fd, VIDIOC_G_FMT, &gfmt) < 0) {
            perror(("VIDIOC_G_FMT failed: " + dev_name).c_str());
            throw runtime_error("G_FMT failed");
        }
        cap_width = gfmt.fmt.pix.width;
        cap_height = gfmt.fmt.pix.height;
        cap_pixelformat = gfmt.fmt.pix.pixelformat;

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

    long long dq(int& idx, __u32& bytesused)
    {
        v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
            return -1;
        }
        idx = buf.index;
        bytesused = buf.bytesused;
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

// Usage:
//   delay_verify_4ch [fps] [tol_ms] [max_frames] [delay1_us delay2_us delay3_us] [--save <base_dir>]
//   --save <base_dir>: 매 실행마다 base_dir/run_YYYYMMDD_HHMMSS_PID/ 아래에 PASS raw + manifest.csv + format.txt

int main(int argc, char** argv)
{
    // Positional: fps tol_ms max_frames [delay_us_cam1 delay_us_cam2 delay_us_cam3]
    // Optional: --save <base_dir>
    string save_base;
    vector<string> pos;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            save_base = argv[++i];
            continue;
        }
        pos.push_back(argv[i]);
    }

    double fps = pos.size() >= 1 ? atof(pos[0].c_str()) : 20.0;
    double tol_ms = pos.size() >= 2 ? atof(pos[1].c_str()) : 2.0;
    int max_frames = pos.size() >= 3 ? atoi(pos[2].c_str()) : 30;
    bool use_config_delays = (pos.size() >= 6);
    long long config_delay_us[3] = {0, 0, 0};
    if (use_config_delays) {
        config_delay_us[0] = (long long)atoll(pos[3].c_str());
        config_delay_us[1] = (long long)atoll(pos[4].c_str());
        config_delay_us[2] = (long long)atoll(pos[5].c_str());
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

    for (int i = 1; i < 4; ++i) {
        if (cams[i]->cap_width != cams[0]->cap_width || cams[i]->cap_height != cams[0]->cap_height
            || cams[i]->cap_pixelformat != cams[0]->cap_pixelformat) {
            cerr << "Warning: cam0 vs cam" << i << " format mismatch (save/compare may need per-cam meta)\n";
        }
    }

    string save_dir;
    ofstream manifest;
    if (!save_base.empty()) {
        if (!mkdir_p(save_base)) {
            cerr << "Failed to create save base directory: " << save_base << "\n";
            for (auto* c : cams) delete c;
            return 1;
        }
        time_t t = time(nullptr);
        struct tm lt_storage;
        struct tm* lt = localtime_r(&t, &lt_storage);
        char stamp[32];
        if (!lt || strftime(stamp, sizeof(stamp), "run_%Y%m%d_%H%M%S", lt) == 0) {
            cerr << "Failed to build run timestamp subdirectory name\n";
            for (auto* c : cams) delete c;
            return 1;
        }
        save_dir = save_base + "/" + string(stamp) + "_" + to_string((long long)getpid());
        if (!mkdir_p(save_dir)) {
            cerr << "Failed to create run directory: " << save_dir << "\n";
            for (auto* c : cams) delete c;
            return 1;
        }
        cout << "Save directory (this run): " << save_dir << "\n";
        string mf = save_dir + "/manifest.csv";
        manifest.open(mf);
        if (!manifest.is_open()) {
            cerr << "Failed to open manifest: " << mf << "\n";
            for (auto* c : cams) delete c;
            return 1;
        }
        manifest << "frame,cam,buffer_index,ts_usec,bytesused,filename\n";
        string ft = save_dir + "/format.txt";
        ofstream fmt_out(ft);
        if (fmt_out.is_open()) {
            fmt_out << "width=" << cams[0]->cap_width << "\nheight=" << cams[0]->cap_height
                    << "\npixelformat=" << fourcc_str(cams[0]->cap_pixelformat)
                    << " (0x" << hex << cams[0]->cap_pixelformat << dec << ")\n";
        }
    }

    // Drain a bit to reduce stale buffers.
    for (int f = 0; f < 10; ++f) {
        for (int i = 0; i < 4; ++i) {
            int di;
            __u32 bu;
            long long ts = cams[i]->dq(di, bu);
            if (ts >= 0) cams[i]->q(di);
        }
    }

    cout << "=== delay_verify_4ch ===\n";
    cout << "capture: " << cams[0]->cap_width << "x" << cams[0]->cap_height
         << " " << fourcc_str(cams[0]->cap_pixelformat) << "\n";
    cout << "fps=" << fps << " period_us=" << period_us
         << " step_us(90deg)=" << step_us << " tol_us=" << tol_us << "\n";
    if (use_config_delays) {
        cout << "Expected (config): cam0=0us, cam1=" << config_delay_us[0] << "us, cam2=" << config_delay_us[1] << "us, cam3=" << config_delay_us[2] << "us (relative to cam0)\n\n";
    } else {
        cout << "Expected: cam0=0us, cam1=+1*step, cam2=+2*step, cam3=+3*step (relative to cam0)\n\n";
    }

    int idx[4] = {0, 0, 0, 0};
    __u32 bytesused[4] = {0, 0, 0, 0};
    int frame_count = 0;

    while (frame_count < max_frames) {
        // Fix cam0 to one frame, and find matching frames on cam1~cam3.
        long long ts0 = -1;
        while (ts0 < 0) {
            ts0 = cams[0]->dq(idx[0], bytesused[0]);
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
                __u32 bu = 0;
                long long tsi = cams[cam]->dq(local_idx, bu);
                if (tsi < 0) continue;

                long long d_us = tsi - ts0;
                // We expect tsi to be around ts0 + expected_rel[cam]
                if (llabsll(d_us - expected_rel[cam]) <= tol_us) {
                    idx[cam] = local_idx;
                    bytesused[cam] = bu;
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

        double off01_ms = found_cam[1] ? (ts_rel[1] / 1000.0) : 0.0;
        double off02_ms = found_cam[2] ? (ts_rel[2] / 1000.0) : 0.0;
        double off03_ms = found_cam[3] ? (ts_rel[3] / 1000.0) : 0.0;

        cout << setw(4) << frame_count
             << " | ts0=" << ts0
             << " | off01=" << fixed << setprecision(3) << off01_ms << "ms"
             << " off02=" << fixed << setprecision(3) << off02_ms << "ms"
             << " off03=" << fixed << setprecision(3) << off03_ms << "ms"
             << " | " << (ok ? "PASS" : "FAIL") << "\n";

        if (!save_dir.empty() && ok && manifest.is_open()) {
            long long abs_ts[4];
            abs_ts[0] = ts0;
            for (int c = 1; c < 4; ++c)
                abs_ts[c] = ts0 + ts_rel[c];
            for (int cam = 0; cam < 4; ++cam) {
                ostringstream fn;
                fn << save_dir << "/f" << setw(5) << setfill('0') << frame_count << "_cam" << cam
                   << "_ts" << abs_ts[cam] << "_b" << bytesused[cam] << ".raw";
                string path = fn.str();
                FILE* fp = fopen(path.c_str(), "wb");
                if (!fp) {
                    cerr << "save open failed: " << path << "\n";
                    continue;
                }
                size_t nw = fwrite(cams[cam]->buffers[idx[cam]].start, 1, bytesused[cam], fp);
                fclose(fp);
                if (nw != bytesused[cam])
                    cerr << "short write cam" << cam << " frame " << frame_count << "\n";
                manifest << frame_count << "," << cam << "," << idx[cam] << "," << abs_ts[cam] << ","
                         << bytesused[cam] << "," << path << "\n";
            }
            manifest.flush();
        }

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

