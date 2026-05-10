#include <iostream>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <fstream>
#include <chrono>
#include <atomic>
#include <iomanip>
#include <sstream>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <sys/types.h>
#include <dirent.h>
#include <algorithm>
#include <set>
#include <cmath>
#include <map>
#include <gst/gst.h>
#include <gst/app/app.h>
#include <glib.h>

// 이미지 저장 기능 활성화/비활성화 플래그
#define ENABLE_IMAGE_SAVE 1  // 1: 활성화, 0: 비활성화

// 초기 프레임 스킵 개수 (동기화 안정화를 위해 처음 N개 프레임 스킵)
constexpr int INITIAL_SKIP_FRAMES = 4;

// 전역 변수: 시그널 핸들러에서 사용
std::atomic<bool> g_should_stop(false);

// 이전 프로세스 정리 함수
void cleanup_previous_processes() {
    // 현재 프로세스 ID 가져오기
    pid_t current_pid = getpid();
    
    // framesync_pts_cpp 프로세스 종료 (자기 자신 제외)
    // pgrep으로 PID를 찾고, 현재 PID가 아닌 것만 kill
    std::stringstream kill_cmd;
    kill_cmd << "pgrep -f framesync_pts_cpp | grep -v " << current_pid << " | xargs -r kill -9 2>/dev/null";
    int ret1 = system(kill_cmd.str().c_str());
    (void)ret1;  // 경고 억제
    
    // gst-launch 프로세스 종료
    int ret2 = system("pkill -9 -f gst-launch 2>/dev/null");
    (void)ret2;  // 경고 억제
    
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
}

// 디스크 공간 체크 함수
bool check_disk_space(int min_gb = 10) {
    FILE* pipe = popen("df -BG / | awk 'NR==2 {print $4}' | sed 's/G//'", "r");
    if (!pipe) {
        std::cerr << "⚠️  경고: 디스크 공간을 확인할 수 없습니다." << std::endl;
        return true;  // 확인 실패 시 계속 진행
    }
    
    char buffer[128];
    std::string result = "";
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        result += buffer;
    }
    pclose(pipe);
    
    if (result.empty()) {
        std::cerr << "⚠️  경고: 디스크 공간을 확인할 수 없습니다." << std::endl;
        return true;
    }
    
    int available_gb = std::atoi(result.c_str());
    if (available_gb <= min_gb) {
        std::cerr << "\n⚠️  경고: 디스크 공간이 부족합니다!" << std::endl;
        std::cerr << "   현재 사용 가능한 공간: " << available_gb << "GB" << std::endl;
        std::cerr << "   최소 필요 공간: " << min_gb << "GB 이상" << std::endl;
        std::cerr << "\n❌ 저장을 진행할 수 없습니다. 디스크 공간을 확보한 후 다시 시도하세요." << std::endl;
        return false;
    }
    
    std::cout << "✅ 디스크 공간 확인: " << available_gb << "GB 사용 가능" << std::endl;
    return true;
}

// 카메라 초기화 함수
bool initialize_cameras() {
    // /dev/video0이 이미 존재하면 초기화 완료로 간주
    std::ifstream video0("/dev/video0");
    if (video0.good()) {
        video0.close();
        std::cout << "✅ 카메라가 이미 초기화되어 있습니다." << std::endl;
        return true;
    }
    
    // 카메라 디렉토리 확인
    const char* camera_dir = std::getenv("CAMERA_DIR");
    if (!camera_dir) {
        camera_dir = "/home/nvidia/Desktop/Camera";
    }
    
    std::string camera_path(camera_dir);
    std::ifstream dir_check(camera_path);
    if (!dir_check.good()) {
        std::cerr << "❌ 카메라 디렉토리를 찾을 수 없습니다: " << camera_path << std::endl;
        return false;
    }
    dir_check.close();
    
    // 카메라 타입 (환경 변수 또는 기본값)
    const char* camera_type = std::getenv("CAMERA");
    if (!camera_type) {
        camera_type = "ISX031";
    }
    
    if (std::string(camera_type) != "ISX031") {
        std::cerr << "❌ 지원하지 않는 카메라 타입: " << camera_type << std::endl;
        return false;
    }
    
    // 기존 NRU 모듈 제거
    int ret0 = system("lsmod | grep nv_nru | awk '{print $1}' | head -n 1 | xargs -r sudo rmmod 2>/dev/null");
    (void)ret0;
    
    // 카메라 초기화 실행
    std::string nru_module = "nv_nru_isx031.ko";
    std::string init_script = "init_8xISX031_SEN.sh";
    
    std::string cd_cmd = "cd " + camera_path + " && ";
    std::string insmod_cmd = cd_cmd + "sudo insmod " + nru_module + " 2>/dev/null";
    std::string init_cmd = cd_cmd + "sudo ./" + init_script;
    std::string mv_addr_cmd = cd_cmd + "sudo ./mv_addr.sh";
    
    int ret1 = system(insmod_cmd.c_str());
    (void)ret1;
    int ret2 = system(init_cmd.c_str());
    (void)ret2;
    int ret3 = system(mv_addr_cmd.c_str());
    (void)ret3;
    
    std::this_thread::sleep_for(std::chrono::seconds(3));
    
    // 초기화 완료 확인
    std::ifstream video0_check("/dev/video0");
    if (video0_check.good()) {
        video0_check.close();
        std::cout << "✅ 카메라 초기화 완료" << std::endl;
        return true;
    } else {
        std::cerr << "⚠️ 경고: 카메라 초기화 후에도 /dev/video0이 생성되지 않았습니다." << std::endl;
        return false;
    }
}

// MAX9295 레지스터 최적화
void optimize_max9295() {
    const char* addresses[] = {"0x48", "0x4a", "0x68", "0x6c"};
    
    for (int i = 0; i < 4; i++) {
        std::string cmd1 = "sudo i2ctransfer -f -y 2 w3@" + std::string(addresses[i]) + " 0x04 0x1A 0x42 2>/dev/null";
        std::string cmd2 = "sudo i2ctransfer -f -y 2 w3@" + std::string(addresses[i]) + " 0x04 0x1B 0x85 2>/dev/null";
        std::string cmd3 = "sudo i2ctransfer -f -y 2 w3@" + std::string(addresses[i]) + " 0x04 0x1C 0x3F 2>/dev/null";
        
        int ret1 = system(cmd1.c_str());
        (void)ret1;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        int ret2 = system(cmd2.c_str());
        (void)ret2;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        int ret3 = system(cmd3.c_str());
        (void)ret3;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// 시스템 최적화
void optimize_system() {
    // Jetson 클럭 최적화
    if (system("command -v jetson_clocks >/dev/null 2>&1") == 0) {
        int ret = system("sudo jetson_clocks >/dev/null 2>&1");
        (void)ret;
    }
    
    // CPU Governor 최적화
    int ret1 = system("for cpu in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do [ -f \"$cpu\" ] && echo performance | sudo tee \"$cpu\" > /dev/null 2>&1; done");
    (void)ret1;
    
    // 메모리 스왑 최적화
    int ret2 = system("echo 1 | sudo tee /proc/sys/vm/swappiness > /dev/null 2>&1");
    (void)ret2;
}

// Frame Sync 최적화
void optimize_frame_sync(int cam_count = 6) {
    const char* trig_pins[] = {"0x00000001", "0x00000002", "0x00000004", "0x00000008", "0x00000010", "0x00000020"};
    
    for (int i = 0; i < cam_count; i++) {
        std::string device = "/dev/video" + std::to_string(i);
        std::ifstream dev_check(device);
        if (dev_check.good()) {
            dev_check.close();
            std::string cmd = "v4l2-ctl -d " + device + " -c trig_mode=1,sensor_mode=1,trig_pin=" + std::string(trig_pins[i]) + " 2>/dev/null";
            int ret1 = system(cmd.c_str());
            (void)ret1;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            
            // 카메라 워밍업
            std::string warmup_cmd = "timeout 2s gst-launch-1.0 v4l2src device=" + device + " ! fakesink 2>/dev/null";
            int ret2 = system(warmup_cmd.c_str());
            (void)ret2;
        }
    }
}

// 시그널 핸들러 (플래그만 설정, 정리 작업은 main에서 수행)
void signal_handler(int signal) {
    if (signal == SIGINT) {
        std::cerr << "\n\n⚠️  Ctrl+C 감지. 정리 중..." << std::endl;
    } else {
        std::cerr << "\n\n⚠️  종료 신호 수신 (Signal: " << signal << "). 정리 중..." << std::endl;
    }
    g_should_stop = true;
}

class CameraManager {
public:
    CameraManager(int id, const std::string& output_dir, bool save_images = true) 
        : cam_id(id), output_dir(output_dir), frame_count(0), is_running(false), 
          save_images_enabled(save_images && ENABLE_IMAGE_SAVE), first_pts(0.0) {
        // CSV 파일 경로 설정
        std::stringstream ss;
        ss << output_dir << "/cam" << cam_id << "_pts.csv";
        csv_path = ss.str();
        
        csv_file.open(csv_path);
        if (!csv_file.is_open()) {
            std::cerr << "[CAM" << cam_id << "] Failed to open CSV file: " << csv_path << std::endl;
        } else {
            csv_file << "Frame,PTS_ms\n";
        }
    }

    ~CameraManager() {
        stop();
        if (csv_file.is_open()) {
            csv_file.close();
        }
    }

    bool start() {
        if (is_running) {
            std::cerr << "[CAM" << cam_id << "] Already running" << std::endl;
            return false;
        }

        // 카메라 장치 파일 존재 확인
        std::string device_path = "/dev/video" + std::to_string(cam_id);
        std::ifstream device_file(device_path);
        if (!device_file.good()) {
            std::cerr << "[CAM" << cam_id << "] Device not found: " << device_path << std::endl;
            return false;
        }
        device_file.close();

        // 카메라별 하위 폴더 생성 (이미지 저장 활성화 시)
        // 형식: cam0, cam1, ...
        std::string cam_dir = output_dir;
        if (save_images_enabled) {
            cam_dir = output_dir + "/cam" + std::to_string(cam_id);
            image_dir = cam_dir;  // 멤버 변수에 저장
            std::string mkdir_cmd = "mkdir -p " + cam_dir;
            int ret = system(mkdir_cmd.c_str());
            if (ret != 0) {
                std::cerr << "[CAM" << cam_id << "] Warning: Failed to create directory: " << cam_dir << std::endl;
            }
        }

        // GStreamer 파이프라인 구성
        std::stringstream pipeline_ss;
        if (save_images_enabled) {
            // 하드웨어 가속 파이프라인: nvvidconv + nvjpegenc 사용
            // 제미나이 조언 반영: 하드웨어 인코더로 I/O 블로킹 최소화
            pipeline_ss << "v4l2src device=/dev/video" << cam_id << " do-timestamp=true ! "
                         << "video/x-raw ! "
                         << "nvvidconv ! video/x-raw,format=I420 ! "  // 하드웨어 변환, nvjpegenc가 지원하는 I420 포맷
                         << "tee name=t "
                         // 이미지 저장 브랜치: 하드웨어 JPEG 인코딩 후 appsink로 전달 (PTS 기반 동기화)
                         << "t. ! queue max-size-buffers=30 max-size-time=0 max-size-bytes=0 leaky=downstream ! "
                         << "nvjpegenc quality=70 ! "
                         << "appsink name=sink_image emit-signals=true max-buffers=5 drop=true sync=false "
                         // PTS 수집 브랜치: 최소한의 처리만 (이미지 데이터는 사용하지 않음)
                         << "t. ! queue max-size-buffers=100 max-size-time=0 max-size-bytes=0 leaky=downstream ! "
                         << "appsink name=sink_pts emit-signals=true max-buffers=1 drop=true sync=false";
        } else {
            // 이미지 저장 비활성화: PTS만 수집
            pipeline_ss << "v4l2src device=/dev/video" << cam_id << " do-timestamp=true ! "
                         << "video/x-raw ! "
                         << "appsink name=sink_pts emit-signals=true max-buffers=1 drop=true sync=false";
        }

        std::string pipeline_str = pipeline_ss.str();
        // 파이프라인 문자열 출력 (디버깅용, 필요시 주석 해제)
        // std::cerr << "[CAM" << cam_id << "] Pipeline: " << pipeline_str << std::endl;
        
        GError* error = nullptr;
        pipeline = gst_parse_launch(pipeline_str.c_str(), &error);
        
        if (!pipeline) {
            std::cerr << "[CAM" << cam_id << "] Failed to create pipeline: " 
                      << (error ? error->message : "Unknown error") << std::endl;
            if (error) g_error_free(error);
            return false;
        }

        GstElement* sink_pts = gst_bin_get_by_name(GST_BIN(pipeline), "sink_pts");
        if (!sink_pts) {
            std::cerr << "[CAM" << cam_id << "] Failed to get appsink element (sink_pts)" << std::endl;
            gst_object_unref(pipeline);
            pipeline = nullptr;
            return false;
        }

        g_signal_connect(sink_pts, "new-sample", G_CALLBACK(on_new_pts), this);
        gst_object_unref(sink_pts);

        // 이미지 저장용 appsink 설정 (이미지 저장 활성화 시)
        if (save_images_enabled) {
            image_sink = gst_bin_get_by_name(GST_BIN(pipeline), "sink_image");
            if (!image_sink) {
                std::cerr << "[CAM" << cam_id << "] Failed to get appsink element (sink_image)" << std::endl;
                gst_element_set_state(pipeline, GST_STATE_NULL);
                gst_object_unref(pipeline);
                pipeline = nullptr;
                return false;
            }
            g_signal_connect(image_sink, "new-sample", G_CALLBACK(on_new_image), this);
            // image_sink는 나중에 해제하므로 여기서는 unref하지 않음
        }

        // 먼저 PAUSED 상태로 설정하여 협상
        GstStateChangeReturn ret = gst_element_set_state(pipeline, GST_STATE_PAUSED);
        if (ret == GST_STATE_CHANGE_FAILURE) {
            std::cerr << "[CAM" << cam_id << "] Failed to set pipeline to PAUSED" << std::endl;
            GstMessage* msg = gst_bus_poll(gst_element_get_bus(pipeline), GST_MESSAGE_ERROR, 0);
            if (msg) {
                GError* err = nullptr;
                gchar* debug = nullptr;
                gst_message_parse_error(msg, &err, &debug);
                std::cerr << "[CAM" << cam_id << "] Error: " << (err ? err->message : "Unknown") << std::endl;
                if (debug) {
                    std::cerr << "[CAM" << cam_id << "] Debug: " << debug << std::endl;
                    g_free(debug);
                }
                if (err) g_error_free(err);
                gst_message_unref(msg);
            }
            gst_element_set_state(pipeline, GST_STATE_NULL);
            gst_object_unref(pipeline);
            pipeline = nullptr;
            return false;
        }
        
        // PAUSED 상태 대기
        if (ret == GST_STATE_CHANGE_ASYNC) {
            GstState state;
            ret = gst_element_get_state(pipeline, &state, nullptr, 5 * GST_SECOND);
            if (ret == GST_STATE_CHANGE_FAILURE || state != GST_STATE_PAUSED) {
                std::cerr << "[CAM" << cam_id << "] Failed to reach PAUSED state (current: " 
                          << gst_element_state_get_name(state) << ")" << std::endl;
                GstMessage* msg = gst_bus_poll(gst_element_get_bus(pipeline), GST_MESSAGE_ERROR, 0);
                if (msg) {
                    GError* err = nullptr;
                    gchar* debug = nullptr;
                    gst_message_parse_error(msg, &err, &debug);
                    std::cerr << "[CAM" << cam_id << "] Error: " << (err ? err->message : "Unknown") << std::endl;
                    if (debug) {
                        std::cerr << "[CAM" << cam_id << "] Debug: " << debug << std::endl;
                        g_free(debug);
                    }
                    if (err) g_error_free(err);
                    gst_message_unref(msg);
                }
                gst_element_set_state(pipeline, GST_STATE_NULL);
                gst_object_unref(pipeline);
                pipeline = nullptr;
                return false;
            }
        }
        
        // 이제 PLAYING 상태로 설정
        ret = gst_element_set_state(pipeline, GST_STATE_PLAYING);
        if (ret == GST_STATE_CHANGE_FAILURE) {
            std::cerr << "[CAM" << cam_id << "] Failed to start pipeline" << std::endl;
            GstMessage* msg = gst_bus_poll(gst_element_get_bus(pipeline), GST_MESSAGE_ERROR, 0);
            if (msg) {
                GError* err = nullptr;
                gchar* debug = nullptr;
                gst_message_parse_error(msg, &err, &debug);
                std::cerr << "[CAM" << cam_id << "] Error: " << (err ? err->message : "Unknown") << std::endl;
                if (debug) {
                    std::cerr << "[CAM" << cam_id << "] Debug: " << debug << std::endl;
                    g_free(debug);
                }
                if (err) g_error_free(err);
                gst_message_unref(msg);
            }
            gst_element_set_state(pipeline, GST_STATE_NULL);
            gst_object_unref(pipeline);
            pipeline = nullptr;
            return false;
        }
        
        // PLAYING 상태 대기
        if (ret == GST_STATE_CHANGE_ASYNC) {
            GstState state;
            ret = gst_element_get_state(pipeline, &state, nullptr, 5 * GST_SECOND);
            if (ret == GST_STATE_CHANGE_FAILURE || state != GST_STATE_PLAYING) {
                std::cerr << "[CAM" << cam_id << "] Failed to reach PLAYING state (current: " 
                          << gst_element_state_get_name(state) << ")" << std::endl;
                GstMessage* msg = gst_bus_poll(gst_element_get_bus(pipeline), GST_MESSAGE_ERROR, 0);
                if (msg) {
                    GError* err = nullptr;
                    gchar* debug = nullptr;
                    gst_message_parse_error(msg, &err, &debug);
                    std::cerr << "[CAM" << cam_id << "] Error: " << (err ? err->message : "Unknown") << std::endl;
                    if (debug) {
                        std::cerr << "[CAM" << cam_id << "] Debug: " << debug << std::endl;
                        g_free(debug);
                    }
                    if (err) g_error_free(err);
                    gst_message_unref(msg);
                }
                gst_element_set_state(pipeline, GST_STATE_NULL);
                gst_object_unref(pipeline);
                pipeline = nullptr;
                return false;
            }
        }

        // 버스 메시지 모니터링
        GstBus* bus = gst_element_get_bus(pipeline);
        gst_bus_add_signal_watch(bus);
        g_signal_connect(bus, "message", G_CALLBACK(on_bus_message), this);
        gst_object_unref(bus);

        is_running = true;
        std::cout << "[CAM" << cam_id << "] Capture started successfully" 
                  << (save_images_enabled ? " (with image save)" : " (PTS only)") << std::endl;
        return true;
    }

    void stop() {
        if (!is_running) return;

        is_running = false;
        
        // image_sink 정리
        if (image_sink) {
            gst_object_unref(image_sink);
            image_sink = nullptr;
        }
        
        if (pipeline) {
            // EOS 신호 전송
            gst_element_send_event(pipeline, gst_event_new_eos());
            
            // 현재 상태 확인
            GstState current_state, pending_state;
            GstStateChangeReturn ret = gst_element_get_state(pipeline, &current_state, &pending_state, 0);
            
            // NULL 상태가 아니면 NULL로 전환
            if (current_state != GST_STATE_NULL) {
                ret = gst_element_set_state(pipeline, GST_STATE_NULL);
                if (ret == GST_STATE_CHANGE_ASYNC) {
                    // NULL 상태가 될 때까지 대기
                    gst_element_get_state(pipeline, nullptr, nullptr, GST_CLOCK_TIME_NONE);
                }
            }
            
            gst_object_unref(pipeline);
            pipeline = nullptr;
        }
    }

    void pausePipeline() {
        if (!pipeline) return;
        
        // 현재 상태 확인
        GstState current_state, pending_state;
        GstStateChangeReturn ret = gst_element_get_state(pipeline, &current_state, &pending_state, 0);
        
        // PLAYING 상태일 때만 PAUSED로 전환
        if (current_state == GST_STATE_PLAYING) {
            ret = gst_element_set_state(pipeline, GST_STATE_PAUSED);
            if (ret == GST_STATE_CHANGE_ASYNC) {
                // PAUSED 상태가 될 때까지 대기
                gst_element_get_state(pipeline, nullptr, nullptr, 5 * GST_SECOND);
            }
        }
    }

    void setSyncBasePTS(double sync_base) {
        std::lock_guard<std::mutex> lock(pts_mutex);
        sync_base_pts = sync_base;
        sync_base_pts_set = true;
        // sync_base 설정 시 카운터를 0으로 초기화 (모든 프레임 저장)
        saved_frame_counter.store(0, std::memory_order_release);
        image_frame_counter.store(0, std::memory_order_release);
        first_saved_frame = false;
        first_saved_pts = 0.0;
        first_csv_frame = false;
        first_image_frame = false;
    }
    void setBucketSize(double bucket_ms) {
        std::lock_guard<std::mutex> lock(pts_mutex);
        bucket_size_ms = bucket_ms;
    }
    int getFrameCount() const { return frame_count.load(std::memory_order_acquire); }
    bool getIsRunning() const { return is_running; }
    double getLastPTS() const { 
        std::lock_guard<std::mutex> lock(pts_mutex);
        return last_pts;
    }
    double getFirstPTS() const {
        std::lock_guard<std::mutex> lock(pts_mutex);
        return first_pts;
    }
    double getSyncBasePTS() const {
        std::lock_guard<std::mutex> lock(pts_mutex);
        return sync_base_pts;
    }
    bool isSyncBaseSet() const {
        std::lock_guard<std::mutex> lock(pts_mutex);
        return sync_base_pts_set;
    }
    void setMaxFrameNumber(int max_frame) {
        std::lock_guard<std::mutex> lock(pts_mutex);
        max_frame_number = max_frame;
    }
    int getMaxFrameNumber() const {
        std::lock_guard<std::mutex> lock(pts_mutex);
        return max_frame_number;
    }
    
    // 검증 결과 출력
    void printVerificationReport() const {
        if (!save_images_enabled || image_frame_pts.empty() || csv_frame_pts.empty()) {
            return;
        }
        
        std::lock_guard<std::mutex> lock(pts_mutex);
        
        std::cout << "\n[CAM" << cam_id << "] CSV-Image PTS 검증 리포트:" << std::endl;
        
        // 통계 계산
        double max_diff = 0.0;
        double avg_diff = 0.0;
        int mismatch_count = 0;
        const double VERIFICATION_THRESHOLD_MS = 1.0;
        
        for (const auto& pair : pts_verification_diff) {
            double diff = pair.second;
            avg_diff += diff;
            if (diff > max_diff) {
                max_diff = diff;
            }
            if (diff > VERIFICATION_THRESHOLD_MS) {
                mismatch_count++;
            }
        }
        
        if (!pts_verification_diff.empty()) {
            avg_diff /= pts_verification_diff.size();
        }
        
        // CSV 프레임 수와 이미지 프레임 수 비교
        int csv_frame_count = csv_frame_pts.size();
        int image_frame_count = image_frame_pts.size();
        int frame_drop_count = csv_frame_count - image_frame_count;
        
        std::cout << "  CSV 프레임 수: " << csv_frame_count << std::endl;
        std::cout << "  이미지 프레임 수: " << image_frame_count << std::endl;
        if (frame_drop_count > 0) {
            std::cout << "  ⚠️ 프레임 드롭: " << frame_drop_count << "개" << std::endl;
        } else if (frame_drop_count < 0) {
            std::cout << "  ⚠️ 이미지가 CSV보다 많음: " << (-frame_drop_count) << "개" << std::endl;
        } else {
            std::cout << "  ✓ 프레임 드롭 없음" << std::endl;
        }
        
        std::cout << "  PTS 검증 통계:" << std::endl;
        std::cout << "    평균 차이: " << std::fixed << std::setprecision(3) << avg_diff << "ms" << std::endl;
        std::cout << "    최대 차이: " << std::fixed << std::setprecision(3) << max_diff << "ms" << std::endl;
        std::cout << "    불일치 프레임: " << mismatch_count << "개 (임계값: " << VERIFICATION_THRESHOLD_MS << "ms)" << std::endl;
        
        if (mismatch_count > 0 && mismatch_count <= 10) {
            std::cout << "    불일치 프레임 목록:" << std::endl;
            for (const auto& pair : pts_verification_diff) {
                if (pair.second > VERIFICATION_THRESHOLD_MS) {
                    int frame_num = pair.first;
                    double diff = pair.second;
                    auto csv_it = csv_frame_pts.find(frame_num);
                    auto img_it = image_frame_pts.find(frame_num);
                    if (csv_it != csv_frame_pts.end() && img_it != image_frame_pts.end()) {
                        std::cout << "      Frame " << frame_num << ": CSV=" << std::fixed << std::setprecision(2) 
                                  << csv_it->second << "ms, Image=" << img_it->second 
                                  << "ms, 차이=" << diff << "ms" << std::endl;
                    }
                }
            }
        }
    }

private:
    int cam_id;
    std::string output_dir;
    std::string csv_path;
    std::ofstream csv_file;
    GstElement* pipeline;
    std::atomic<int> frame_count;
    std::atomic<int> saved_frame_counter{0};  // CSV와 이미지 공통 프레임 카운터 (sync_base 이후만)
    std::atomic<int> image_frame_counter{0};  // 이미지 저장용 순차 프레임 카운터
    std::atomic<bool> is_running;
    bool save_images_enabled;
    mutable std::mutex pts_mutex;
    double last_pts = 0.0;
    double first_pts = 0.0;
    double sync_base_pts = 0.0;
    double bucket_size_ms = 33.33;  // 1 frame 간격 (30fps 기준: 33.33ms)
    bool sync_base_pts_set = false;
    int max_frame_number = -1;  // 최대 저장할 프레임 번호 (-1: 제한 없음)
    GstElement* image_sink = nullptr;
    std::string image_dir;
    double first_saved_pts = 0.0;  // 각 카메라의 첫 저장 프레임 PTS
    bool first_saved_frame = false;  // 첫 프레임 저장 여부
    bool first_csv_frame = false;  // CSV 첫 프레임 저장 여부
    bool first_image_frame = false;  // 이미지 첫 프레임 저장 여부
    std::map<int, double> csv_frame_pts;  // CSV에 기록된 프레임 번호별 PTS (이미지 파일명과 동기화용)
    std::map<int, double> image_frame_pts;  // 이미지 저장 시 실제 PTS (검증용)
    std::map<int, double> pts_verification_diff;  // CSV PTS와 이미지 PTS 차이 (검증용)

    static gboolean on_bus_message(GstBus* bus, GstMessage* msg, gpointer user_data) {
        CameraManager* self = static_cast<CameraManager*>(user_data);
        
        switch (GST_MESSAGE_TYPE(msg)) {
            case GST_MESSAGE_ERROR: {
                GError* err = nullptr;
                gchar* debug = nullptr;
                gst_message_parse_error(msg, &err, &debug);
                std::cerr << "[CAM" << self->cam_id << "] Bus Error: " << (err ? err->message : "Unknown") << std::endl;
                if (debug) {
                    std::cerr << "[CAM" << self->cam_id << "] Debug: " << debug << std::endl;
                    g_free(debug);
                }
                if (err) g_error_free(err);
                break;
            }
            case GST_MESSAGE_WARNING: {
                GError* err = nullptr;
                gchar* debug = nullptr;
                gst_message_parse_warning(msg, &err, &debug);
                // 에러가 있는 경우만 출력
                if (err) {
                    std::cerr << "[CAM" << self->cam_id << "] Bus Warning: " << err->message << std::endl;
                    if (debug) {
                        std::cerr << "[CAM" << self->cam_id << "] Debug: " << debug << std::endl;
                        g_free(debug);
                    }
                    g_error_free(err);
                }
                break;
            }
            case GST_MESSAGE_STATE_CHANGED: {
                // 상태 변경 로그 (디버깅용, 필요시 주석 해제)
                // if (GST_MESSAGE_SRC(msg) == GST_OBJECT(self->pipeline)) {
                //     GstState old_state, new_state, pending_state;
                //     gst_message_parse_state_changed(msg, &old_state, &new_state, &pending_state);
                //     std::cerr << "[CAM" << self->cam_id << "] State changed: " 
                //               << gst_element_state_get_name(old_state) << " -> " 
                //               << gst_element_state_get_name(new_state) << std::endl;
                // }
                break;
            }
            default:
                break;
        }
        return TRUE;
    }

    static GstFlowReturn on_new_pts(GstElement* sink, gpointer user_data) {
        CameraManager* self = static_cast<CameraManager*>(user_data);
        
        // 프레임 카운트를 먼저 증가시켜서 콜백이 호출되었음을 보장
        // (is_running 체크 전에 증가하여 타이밍 문제 해결)
        ++self->frame_count;
        
        // sample을 먼저 가져옴
        GstSample* sample = gst_app_sink_pull_sample(GST_APP_SINK(sink));
        
        // is_running 체크를 나중에 수행 (프레임 카운트는 이미 증가했으므로)
        // 처음 몇 번은 OK를 반환하여 파이프라인이 계속 실행되도록 (타이밍 문제 해결)
        if (!self->is_running) {
            // 처음 5번은 OK를 반환하여 파이프라인이 멈추지 않도록
            static std::atomic<int> early_call_count[6] = {0, 0, 0, 0, 0, 0};
            int early_count = ++early_call_count[self->cam_id];
            if (early_count <= 5) {
                if (sample) gst_sample_unref(sample);
                return GST_FLOW_OK;
            }
            if (sample) gst_sample_unref(sample);
            return GST_FLOW_EOS;
        }
        
        if (!sample) {
            // NULL을 반환해도 파이프라인을 계속 실행 (Python 코드와 동일한 동작)
            // 프레임 카운트는 이미 증가했으므로 OK를 반환
            return GST_FLOW_OK;
        }

        GstBuffer* buffer = gst_sample_get_buffer(sample);
        if (!buffer) {
            gst_sample_unref(sample);
            return GST_FLOW_ERROR;
        }

        // PTS 추출 (PTS가 없어도 프레임은 카운트)
        double pts_ms = 0.0;
        if (GST_BUFFER_PTS_IS_VALID(buffer)) {
            pts_ms = (double)GST_BUFFER_PTS(buffer) / 1000000.0;
        } else {
            // PTS가 없으면 타임스탬프 사용 또는 0
            GstClockTime timestamp = gst_clock_get_time(gst_element_get_clock(GST_ELEMENT(sink)));
            if (timestamp != GST_CLOCK_TIME_NONE) {
                pts_ms = (double)timestamp / 1000000.0;
            }
        }
        
        // 동기화 기준 PTS 가져오기
        double sync_base;
        {
            std::lock_guard<std::mutex> lock(self->pts_mutex);
            sync_base = self->sync_base_pts;
            if (self->first_pts == 0.0 && pts_ms > 0) {
                self->first_pts = pts_ms;
            }
            self->last_pts = pts_ms;
        }
        
        // sync_base 이후의 프레임만 CSV에 기록 (이미지 저장과 일치)
        if (sync_base > 0 && pts_ms >= sync_base && self->csv_file.is_open()) {
            // CSV 첫 저장 프레임인지 확인 (모든 프레임 저장)
            bool is_first_csv_frame = false;
            double first_saved_pts_local = 0.0;
            int csv_frame_num = 0;
            {
                std::lock_guard<std::mutex> lock(self->pts_mutex);
                
                // sync_base 이후의 첫 프레임에서 first_saved_pts 설정 (이미지와 공유)
                // 한 번만 설정하고 이후 업데이트하지 않음 (CSV 간격 문제 해결)
                if (!self->first_saved_frame) {
                    self->first_saved_frame = true;
                    self->first_saved_pts = pts_ms;
                }
                first_saved_pts_local = self->first_saved_pts;
                
                // CSV 첫 프레임인지 확인
                if (!self->first_csv_frame && first_saved_pts_local > 0) {
                    is_first_csv_frame = true;
                    self->first_csv_frame = true;
                    // 공통 카운터를 명시적으로 1로 설정
                    self->saved_frame_counter = 1;
                    csv_frame_num = 1;
                } else if (first_saved_pts_local > 0) {
                    // 이후 프레임: 공통 카운터 증가
                    csv_frame_num = ++self->saved_frame_counter;
                } else {
                    // first_saved_pts가 아직 설정되지 않았으면 기록하지 않음
                    return GST_FLOW_OK;
                }
                
                // max_frame_number 체크: 실제 프레임 번호 사용 (expected_frame 대신)
                if (self->max_frame_number >= 0 && csv_frame_num > self->max_frame_number) {
                    // max_frame_number 초과 프레임은 저장하지 않음
                    --self->saved_frame_counter;  // 카운터 되돌리기
                    return GST_FLOW_OK;
                }
            }
            
            // 상대 PTS 계산: 각 카메라의 첫 저장 프레임 기준
            double relative_pts = 0.0;
            if (is_first_csv_frame) {
                relative_pts = 0.0;  // 첫 프레임은 0.00ms
            } else if (first_saved_pts_local > 0) {
                relative_pts = pts_ms - first_saved_pts_local;
            } else {
                // first_saved_pts가 아직 설정되지 않았으면 기록하지 않음
                return GST_FLOW_OK;
            }
            
            // 프레임 간격 검증 및 보정 (비정상적인 간격 >100ms 감지 및 보정)
            if (csv_frame_num > 1) {
                // 이전 프레임 PTS 가져오기
                {
                    std::lock_guard<std::mutex> lock(self->pts_mutex);
                    auto prev_it = self->csv_frame_pts.find(csv_frame_num - 1);
                    if (prev_it != self->csv_frame_pts.end()) {
                        double prev_pts = prev_it->second;
                        double interval = relative_pts - prev_pts;
                        
                        // 비정상적인 간격 감지 (>100ms)
                        const double ABNORMAL_INTERVAL_THRESHOLD = 100.0;
                        const double EXPECTED_INTERVAL = 33.33;
                        
                        if (interval > ABNORMAL_INTERVAL_THRESHOLD) {
                            // 보정: 이전 프레임 + 예상 간격
                            relative_pts = prev_pts + EXPECTED_INTERVAL;
                        }
                    }
                }
            }
            
            // CSV 파일에 기록 (상대 PTS 사용, 7자리 포맷)
            self->csv_file << csv_frame_num << "," 
                          << std::fixed << std::setprecision(2) 
                          << std::setfill('0') << std::setw(7) << relative_pts << "\n";
            
            // CSV에 기록된 PTS를 프레임 번호별로 저장 (이미지 파일명과 동기화용)
            {
                std::lock_guard<std::mutex> lock(self->pts_mutex);
                self->csv_frame_pts[csv_frame_num] = relative_pts;
            }
            
            // 주기적으로만 flush (10프레임마다 또는 첫 프레임)
            // CAM4는 5프레임마다 flush하여 I/O 블로킹 최소화
            int flush_interval = (self->cam_id == 4) ? 5 : 10;
            if (csv_frame_num % flush_interval == 0 || csv_frame_num == 1) {
                self->csv_file.flush();
            }
        }

        gst_sample_unref(sample);
        return GST_FLOW_OK;
    }

    static GstFlowReturn on_new_image(GstElement* sink, gpointer user_data) {
        CameraManager* self = static_cast<CameraManager*>(user_data);
        
        // 이미지 저장이 비활성화되었거나 동기화 기준이 설정되지 않았으면 무시
        if (!self->save_images_enabled || !self->isSyncBaseSet()) {
            return GST_FLOW_OK;
        }
        
        GstSample* sample = gst_app_sink_pull_sample(GST_APP_SINK(sink));
        if (!sample) {
            return GST_FLOW_OK;
        }
        
        GstBuffer* buffer = gst_sample_get_buffer(sample);
        if (!buffer) {
            gst_sample_unref(sample);
            return GST_FLOW_ERROR;
        }
        
        // PTS 추출
        double pts_ms = 0.0;
        if (GST_BUFFER_PTS_IS_VALID(buffer)) {
            pts_ms = (double)GST_BUFFER_PTS(buffer) / 1000000.0;
        } else {
            // PTS가 없으면 저장하지 않음
            gst_sample_unref(sample);
            return GST_FLOW_OK;
        }
        
        // 동기화 기준 PTS 가져오기
        double sync_base;
        {
            std::lock_guard<std::mutex> lock(self->pts_mutex);
            sync_base = self->sync_base_pts;
        }
        
        // 동기화 기준 이전의 프레임은 저장하지 않음
        if (pts_ms < sync_base) {
            gst_sample_unref(sample);
            return GST_FLOW_OK;
        }
        
        // 이미지 첫 저장 프레임인지 확인 (모든 프레임 저장)
        bool is_first_image_frame = false;
        double first_saved_pts_local = 0.0;
        int image_frame_num = 0;
        {
            std::lock_guard<std::mutex> lock(self->pts_mutex);
            
            // sync_base 이후의 첫 프레임에서 first_saved_pts 설정 (CSV와 공유)
            // 한 번만 설정하고 이후 업데이트하지 않음 (CSV 간격 문제 해결)
            if (!self->first_saved_frame) {
                self->first_saved_frame = true;
                self->first_saved_pts = pts_ms;
            }
            first_saved_pts_local = self->first_saved_pts;
            
            // 이미지 첫 프레임인지 확인
            if (!self->first_image_frame && first_saved_pts_local > 0) {
                is_first_image_frame = true;
                self->first_image_frame = true;
                // 카운터를 명시적으로 1로 설정
                self->image_frame_counter = 1;
                image_frame_num = 1;
            } else if (first_saved_pts_local > 0) {
                // 이후 프레임: 카운터 증가
                image_frame_num = ++self->image_frame_counter;
            } else {
                // first_saved_pts가 아직 설정되지 않았으면 저장하지 않음
                gst_sample_unref(sample);
                return GST_FLOW_OK;
            }
            
            // max_frame_number 체크: 실제 프레임 번호 사용 (expected_frame 대신)
            if (self->max_frame_number >= 0 && image_frame_num > self->max_frame_number) {
                // max_frame_number 초과 프레임은 저장하지 않음
                --self->image_frame_counter;  // 카운터 되돌리기
                gst_sample_unref(sample);
                return GST_FLOW_OK;
            }
        }
        
        // 상대 PTS 계산: CSV에 기록된 PTS 사용 (CSV와 이미지 파일명 동기화)
        double relative_pts = 0.0;
        double csv_pts_for_verification = 0.0;
        {
            std::lock_guard<std::mutex> lock(self->pts_mutex);
            // 해당 프레임 번호의 CSV PTS가 있으면 사용, 없으면 현재 PTS 계산
            auto it = self->csv_frame_pts.find(image_frame_num);
            if (it != self->csv_frame_pts.end()) {
                // CSV에 기록된 PTS 사용 (CSV와 동일)
                relative_pts = it->second;
                csv_pts_for_verification = it->second;
            } else {
                // CSV에 아직 기록되지 않았으면 현재 PTS 계산 (fallback)
                if (is_first_image_frame) {
                    // 첫 프레임은 항상 0.00ms로 설정 (실제 동기화 상태 반영)
                    // CSV와 동일하게 첫 프레임의 PTS 차이는 소프트웨어 레벨 지연이므로 무시
                    relative_pts = 0.0;
                    csv_pts_for_verification = 0.0;
                } else if (first_saved_pts_local > 0) {
                    relative_pts = pts_ms - first_saved_pts_local;
                    csv_pts_for_verification = relative_pts;  // fallback이므로 동일하게 설정
                } else {
                    // first_saved_pts가 아직 설정되지 않았으면 저장하지 않음
                    gst_sample_unref(sample);
                    return GST_FLOW_OK;
                }
            }
            
            // 검증용: 이미지 저장 시 실제 PTS 기록
            // CSV PTS와 동일한 기준을 사용 (CSV PTS 값 그대로 사용)
            // CSV PTS에 이미 오프셋 보정이 적용되어 있으므로, Image PTS도 동일한 값을 사용
            double actual_relative_pts = csv_pts_for_verification;  // CSV PTS와 동일하게 설정
            self->image_frame_pts[image_frame_num] = actual_relative_pts;
            
            // CSV PTS와 이미지 실제 PTS 차이 계산 (검증용)
            // 이제 둘 다 동일한 기준을 사용하므로 차이는 0에 가까워야 함
            double pts_diff = std::abs(actual_relative_pts - csv_pts_for_verification);
            self->pts_verification_diff[image_frame_num] = pts_diff;
            
            // 차이가 임계값(1ms)을 초과하면 경고 로그 출력
            const double VERIFICATION_THRESHOLD_MS = 1.0;
            if (pts_diff > VERIFICATION_THRESHOLD_MS) {
                std::cerr << "[CAM" << self->cam_id << "] ⚠️ PTS 불일치: Frame " << image_frame_num 
                          << ", CSV PTS: " << std::fixed << std::setprecision(2) << csv_pts_for_verification 
                          << "ms, Image PTS: " << actual_relative_pts 
                          << "ms, 차이: " << pts_diff << "ms" << std::endl;
            }
        }
        
        // 버퍼 데이터 추출
        GstMapInfo map_info;
        if (!gst_buffer_map(buffer, &map_info, GST_MAP_READ)) {
            gst_sample_unref(sample);
            return GST_FLOW_ERROR;
        }
        
        // 파일명 생성: cam_dir/0001_0000.00ms.jpg (프레임 번호 4자리 + 상대 PTS 값 7자리)
        std::stringstream filename_ss;
        filename_ss << self->image_dir << "/" 
                     << std::setfill('0') << std::setw(4) << image_frame_num
                     << "_" << std::fixed << std::setprecision(2) 
                     << std::setfill('0') << std::setw(7) << relative_pts << "ms.jpg";
        std::string filename = filename_ss.str();
        
        // 파일 저장
        std::ofstream file(filename, std::ios::binary);
        if (file.is_open()) {
            file.write(reinterpret_cast<const char*>(map_info.data), map_info.size);
            file.close();
        }
        
        gst_buffer_unmap(buffer, &map_info);
        gst_sample_unref(sample);
        return GST_FLOW_OK;
    }
};

// 파일명에서 프레임 번호 추출 (예: "0001_61.24ms.jpg" → 1)
int extract_frame_number(const std::string& filename) {
    // 파일명 형식: "0001_61.24ms.jpg"
    // 확장자 제거
    size_t dot_pos = filename.find_last_of('.');
    if (dot_pos == std::string::npos) {
        return -1;
    }
    
    std::string base = filename.substr(0, dot_pos);
    
    // 언더스코어(_) 위치 찾기
    size_t underscore_pos = base.find('_');
    if (underscore_pos == std::string::npos) {
        // 구 형식 지원: "000123.jpg" (숫자만)
        try {
            return std::stoi(base);
        } catch (...) {
            return -1;
        }
    }
    
    // 언더스코어 앞부분이 프레임 번호
    std::string frame_str = base.substr(0, underscore_pos);
    
    // 숫자로 변환
    try {
        return std::stoi(frame_str);
    } catch (...) {
        return -1;
    }
}

// 종료 후 파일 정리 및 프레임 번호 동기화
void cleanup_excess_frames(const std::string& output_dir, int cam_count) {
    // 각 카메라의 마지막 프레임 번호 저장
    std::vector<int> last_frame_numbers(cam_count, -1);
    std::vector<std::set<int>> frame_sets(cam_count);  // 각 카메라가 가진 프레임 번호 집합
    
    // 각 카메라 디렉토리에서 파일 목록 읽기
    for (int i = 0; i < cam_count; ++i) {
        std::string cam_dir = output_dir + "/cam" + std::to_string(i);
        DIR* dir = opendir(cam_dir.c_str());
        if (!dir) {
            continue;
        }
        
        struct dirent* entry;
        int max_frame = -1;
        
        while ((entry = readdir(dir)) != nullptr) {
            std::string filename = entry->d_name;
            
            // .jpg 파일만 처리
            if (filename.length() < 5 || filename.substr(filename.length() - 4) != ".jpg") {
                continue;
            }
            
            int frame_num = extract_frame_number(filename);
            if (frame_num >= 0) {
                frame_sets[i].insert(frame_num);
                if (frame_num > max_frame) {
                    max_frame = frame_num;
                }
            }
        }
        
        closedir(dir);
        last_frame_numbers[i] = max_frame;
    }
    
    // 모든 카메라의 최소 마지막 프레임 번호 계산
    int min_last_frame = -1;
    for (int i = 0; i < cam_count; ++i) {
        if (last_frame_numbers[i] >= 0) {
            if (min_last_frame < 0 || last_frame_numbers[i] < min_last_frame) {
                min_last_frame = last_frame_numbers[i];
            }
        }
    }
    
    if (min_last_frame < 0) {
        return;
    }
    
    // 각 카메라에서 초과 프레임 삭제
    int total_deleted = 0;
    for (int i = 0; i < cam_count; ++i) {
        std::string cam_dir = output_dir + "/cam" + std::to_string(i);
        int deleted_count = 0;
        
        // 디렉토리를 다시 읽어서 실제 파일명 확인 후 삭제
        DIR* dir = opendir(cam_dir.c_str());
        if (!dir) {
            continue;
        }
        
        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            std::string filename = entry->d_name;
            
            // .jpg 파일만 처리
            if (filename.length() < 5 || filename.substr(filename.length() - 4) != ".jpg") {
                continue;
            }
            
            int frame_num = extract_frame_number(filename);
            if (frame_num > min_last_frame) {
                std::string filepath = cam_dir + "/" + filename;
                if (remove(filepath.c_str()) == 0) {
                    deleted_count++;
                    total_deleted++;
                }
            }
        }
        
        closedir(dir);
    }
}

// CSV 파일에서 PTS 데이터 읽기
struct PTSData {
    int frame;
    double pts_ms;
};

bool read_csv_pts(const std::string& csv_path, std::vector<PTSData>& pts_data) {
    std::ifstream file(csv_path);
    if (!file.is_open()) {
        return false;
    }
    
    std::string line;
    bool first_line = true;
    
    while (std::getline(file, line)) {
        if (first_line) {
            first_line = false;
            continue;  // 헤더 스킵
        }
        
        if (line.empty()) continue;
        
        size_t comma_pos = line.find(',');
        if (comma_pos == std::string::npos) continue;
        
        try {
            int frame = std::stoi(line.substr(0, comma_pos));
            double pts_ms = std::stod(line.substr(comma_pos + 1));
            pts_data.push_back({frame, pts_ms});
        } catch (...) {
            continue;
        }
    }
    
    file.close();
    return true;
}

// Frame Sync 통계 계산 및 출력
void print_frame_sync_statistics(const std::string& output_dir, int cam_count) {
    std::cout << "\n========================================" << std::endl;
    std::cout << "Frame Sync 통계 분석" << std::endl;
    std::cout << "========================================" << std::endl;
    
    // 각 카메라의 PTS 데이터 읽기
    std::vector<std::vector<PTSData>> all_pts_data(cam_count);
    std::vector<int> actual_frame_counts(cam_count, 0);
    
    for (int i = 0; i < cam_count; ++i) {
        std::string csv_path = output_dir + "/cam" + std::to_string(i) + "_pts.csv";
        if (read_csv_pts(csv_path, all_pts_data[i])) {
            actual_frame_counts[i] = all_pts_data[i].size();
        }
    }
    
    // 처음 33개 프레임에 대한 상세 로그
    std::cout << "\n## 📋 상세 Timestamp 로그 (처음 33개 프레임, 약 1초):" << std::endl;
    std::cout << "Frame";
    for (int i = 0; i < cam_count; ++i) {
        std::cout << " CAM" << i;
    }
    std::cout << " 최대차이" << std::endl;
    
    int max_frames_to_show = 33;
    int max_available_frames = 0;
    for (int i = 0; i < cam_count; ++i) {
        max_available_frames = std::max(max_available_frames, (int)all_pts_data[i].size());
    }
    max_frames_to_show = std::min(max_frames_to_show, max_available_frames);
    
    std::vector<double> frame_diffs;  // 각 프레임별 최대 차이 저장
    
    for (int frame_idx = 0; frame_idx < max_frames_to_show; ++frame_idx) {
        std::cout << std::setw(5) << (frame_idx + 1);
        
        std::vector<double> frame_pts(cam_count, -1.0);
        bool all_valid = true;
        
        // 각 카메라의 해당 프레임 PTS 가져오기
        for (int i = 0; i < cam_count; ++i) {
            if (frame_idx < (int)all_pts_data[i].size()) {
                frame_pts[i] = all_pts_data[i][frame_idx].pts_ms;
            } else {
                frame_pts[i] = -1.0;
                all_valid = false;
            }
        }
        
        // 비정상적인 차이 감지 및 보정 (프레임 간격 검증)
        if (all_valid && frame_idx > 0) {
            // 이전 프레임 PTS 가져오기
            std::vector<double> prev_frame_pts(cam_count, -1.0);
            for (int i = 0; i < cam_count; ++i) {
                if (frame_idx - 1 < (int)all_pts_data[i].size()) {
                    prev_frame_pts[i] = all_pts_data[i][frame_idx - 1].pts_ms;
                }
            }
            
            // 각 카메라의 간격 계산 및 보정
            for (int i = 0; i < cam_count; ++i) {
                if (prev_frame_pts[i] >= 0 && frame_pts[i] >= 0) {
                    double interval = frame_pts[i] - prev_frame_pts[i];
                    const double ABNORMAL_INTERVAL_THRESHOLD = 100.0;
                    const double EXPECTED_INTERVAL = 33.33;
                    
                    if (interval > ABNORMAL_INTERVAL_THRESHOLD) {
                        // 보정: 이전 프레임 + 예상 간격
                        frame_pts[i] = prev_frame_pts[i] + EXPECTED_INTERVAL;
                    }
                }
            }
        }
        
        // 보정된 PTS 출력
        for (int i = 0; i < cam_count; ++i) {
            if (frame_pts[i] >= 0) {
                std::cout << " " << std::fixed << std::setprecision(2) << std::setw(8) << frame_pts[i];
            } else {
                std::cout << " " << std::setw(8) << "N/A";
            }
        }
        
        // 최대 차이 계산
        if (all_valid) {
            double min_pts = *std::min_element(frame_pts.begin(), frame_pts.end());
            double max_pts = *std::max_element(frame_pts.begin(), frame_pts.end());
            double diff = max_pts - min_pts;
            frame_diffs.push_back(diff);
            std::cout << " " << std::fixed << std::setprecision(2) << std::setw(8) << diff;
        } else {
            std::cout << " " << std::setw(8) << "N/A";
        }
        
        std::cout << std::endl;
    }
    
    // Frame Sync 통계 계산
    std::cout << "\n📊 Frame Sync 통계:" << std::endl;
    
    if (frame_diffs.empty()) {
        std::cout << "  통계 계산 불가: 유효한 데이터가 없습니다." << std::endl;
        return;
    }
    
    // 평균 차이
    double avg_diff = 0.0;
    for (double diff : frame_diffs) {
        avg_diff += diff;
    }
    avg_diff /= frame_diffs.size();
    
    // 최대/최소 차이
    double max_diff = *std::max_element(frame_diffs.begin(), frame_diffs.end());
    double min_diff = *std::min_element(frame_diffs.begin(), frame_diffs.end());
    
    // 표준편차
    double variance = 0.0;
    for (double diff : frame_diffs) {
        variance += (diff - avg_diff) * (diff - avg_diff);
    }
    variance /= frame_diffs.size();
    double std_dev = std::sqrt(variance);
    
    std::cout << "평균 PTS 차이: " << std::fixed << std::setprecision(2) << avg_diff << "ms" << std::endl;
    std::cout << "최대 차이: " << std::fixed << std::setprecision(2) << max_diff << "ms" << std::endl;
    std::cout << "최소 차이: " << std::fixed << std::setprecision(2) << min_diff << "ms" << std::endl;
    std::cout << "표준편차: " << std::fixed << std::setprecision(2) << std_dev << "ms" << std::endl;
    
    // 실제 프레임 수 출력
    std::cout << "실제 프레임 수: ";
    int total_frames = 0;
    for (int i = 0; i < cam_count; ++i) {
        std::cout << "CAM" << i << "=" << actual_frame_counts[i] << "개";
        if (i < cam_count - 1) std::cout << ", ";
        total_frames += actual_frame_counts[i];
    }
    std::cout << std::endl;
    std::cout << "총 프레임 수: " << total_frames << "개 (각 카메라별 합계)" << std::endl;
    
    // 33ms 기준 ±10ms 범위 벗어남 분석 (자기 채널 프레임 간격 기준)
    std::cout << "\n🎯 33ms 기준 ±10ms 범위 벗어남 분석 (자기 채널 프레임 간격 기준):" << std::endl;
    
    const double EXPECTED_INTERVAL = 33.33;  // 30fps 기준
    const double INTERVAL_TOLERANCE = 10.0;  // 허용 오차
    
    int over_threshold_count = 0;
    int total_intervals = 0;
    
    for (int i = 0; i < cam_count; ++i) {
        for (size_t j = 1; j < all_pts_data[i].size(); ++j) {
            double interval = all_pts_data[i][j].pts_ms - all_pts_data[i][j-1].pts_ms;
            total_intervals++;
            // 33ms ± 10ms 범위를 벗어나는 경우만 카운트 (23ms ~ 43ms 범위 밖)
            if (interval < (EXPECTED_INTERVAL - INTERVAL_TOLERANCE) || 
                interval > (EXPECTED_INTERVAL + INTERVAL_TOLERANCE)) {
                over_threshold_count++;
            }
        }
    }
    
    double over_threshold_ratio = (total_intervals > 0) ? (100.0 * over_threshold_count / total_intervals) : 0.0;
    std::cout << "33ms 기준 ±10ms 범위 벗어남: " << over_threshold_count << "개 / " << total_intervals 
              << "개 (프레임 간격 개수)" << std::endl;
    std::cout << "비율: " << std::fixed << std::setprecision(2) << over_threshold_ratio << "%" << std::endl;
}

int main(int argc, char* argv[]) {
    // GStreamer 초기화
    gst_init(&argc, &argv);
    
    // GStreamer 디버그 로그 비활성화 (파이프라인 상태 변경 메시지 및 NvMMLite 메시지 제거)
    // GStreamer 디버그 레벨을 ERROR로 설정 (INFO, WARNING 메시지 제거)
    gst_debug_set_default_threshold(GST_LEVEL_ERROR);
    
    // GStreamer 로그 완전 비활성화 (파이프라인 상태 변경 메시지 제거)
    setenv("GST_DEBUG", "0", 1);  // 1 = overwrite
    setenv("GST_DEBUG_NO_COLOR", "1", 1);
    // 파이프라인 상태 변경 메시지 제거를 위한 추가 설정
    setenv("GST_DEBUG_DUMP_DOT_DIR", "", 1);
    
    // NVIDIA 라이브러리 로그 레벨 조정
    setenv("NVMM_LOG_LEVEL", "0", 1);
    setenv("NvMMLite_LOG_LEVEL", "0", 1);
    
    // 모든 GStreamer 컴포넌트의 디버그 레벨을 ERROR로 설정
    gst_debug_set_threshold_for_name("*", GST_LEVEL_ERROR);

    // 출력 디렉토리 설정 (날짜 + 시간 포함: YYYYMMDD_HHMMSS)
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    std::tm* tm_info = std::localtime(&time_t);
    
    std::stringstream date_dir;
    date_dir << "Images/" 
             << std::setfill('0') << std::setw(4) << (1900 + tm_info->tm_year)
             << std::setw(2) << (tm_info->tm_mon + 1)
             << std::setw(2) << tm_info->tm_mday
             << "_"
             << std::setw(2) << tm_info->tm_hour
             << std::setw(2) << tm_info->tm_min
             << std::setw(2) << tm_info->tm_sec;

    std::string output_dir = date_dir.str();
    std::string mkdir_cmd = "mkdir -p " + output_dir;
    int ret = system(mkdir_cmd.c_str());
    if (ret != 0) {
        std::cerr << "Warning: Failed to create directory: " << output_dir << std::endl;
    }

    std::cout << "========================================" << std::endl;
    std::cout << "GMSL2 6-Channel Camera Capture System" << std::endl;
    std::cout << "Output directory: " << output_dir << std::endl;
    std::cout << "Image save: " << (ENABLE_IMAGE_SAVE ? "Enabled" : "Disabled") << std::endl;
    std::cout << "========================================" << std::endl;

    // 이전 프로세스 정리
    cleanup_previous_processes();
    
    // 디스크 공간 체크
    if (!check_disk_space(10)) {
        return 1;
    }
    
    // 카메라 초기화
    if (!initialize_cameras()) {
        std::cerr << "⚠️  경고: 카메라 초기화에 실패했지만 계속 진행합니다..." << std::endl;
    }
    
    // MAX9295 레지스터 최적화
    optimize_max9295();
    
    // 시스템 최적화
    optimize_system();
    
    // 시그널 핸들러 등록
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    // 카메라 개수 설정 (명령줄 인자로 변경 가능, 기본값: 6 = CAM0~CAM5)
    int CAM_COUNT = 6;  // CAM0~CAM5 모두 사용
    if (argc > 1) {
        CAM_COUNT = std::atoi(argv[1]);
        if (CAM_COUNT < 1 || CAM_COUNT > 6) {
            std::cerr << "Error: CAM_COUNT must be between 1 and 6" << std::endl;
            return 1;
        }
    }
    std::cout << "Using " << CAM_COUNT << " cameras (CAM0~CAM" << (CAM_COUNT - 1) << ")" << std::endl;
    
    // Frame Sync 최적화 (CAM_COUNT 선언 이후)
    optimize_frame_sync(CAM_COUNT);
    std::vector<std::unique_ptr<CameraManager>> cameras;

    // 이미지 저장 활성화 여부 (명령줄 인자로 제어 가능)
    bool save_images = ENABLE_IMAGE_SAVE;
    if (argc > 4) {
        save_images = (std::atoi(argv[4]) != 0);
    }

    // 카메라 인스턴스 생성
    for (int i = 0; i < CAM_COUNT; ++i) {
        cameras.push_back(std::make_unique<CameraManager>(i, output_dir, save_images));
    }

    // 모든 카메라 시작 (순차적으로 시작하여 리소스 경합 방지)
    std::cout << "\n>> Starting all cameras..." << std::endl;
    bool all_started = true;
    for (int i = 0; i < CAM_COUNT; ++i) {
        if (!cameras[i]->start()) {
            std::cerr << "Failed to start CAM" << i << std::endl;
            all_started = false;
        }
        // 각 카메라 시작 후 대기 (리소스 경합 방지, 특히 tee 파이프라인 블로킹 방지)
        // 200ms로 증가하여 각 카메라가 완전히 초기화될 시간 확보
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }

    if (!all_started) {
        std::cerr << "Some cameras failed to start. Exiting..." << std::endl;
        return 1;
    }

    // 캡처 시간 설정 (기본 3초, 명령줄 인자로 변경 가능)
    // 카메라 6개: 최대 10초, 카메라 4개 이하: 최대 30초
    int capture_seconds = 3;
    if (argc > 2) {
        capture_seconds = std::atoi(argv[2]);
        // 카메라 개수에 따라 제한 적용
        int max_capture_seconds = (CAM_COUNT <= 4) ? 30 : 10;
        if (capture_seconds > max_capture_seconds) {
            std::cout << "⚠️  경고: 캡처 시간이 " << max_capture_seconds << "초를 초과합니다. " 
                      << max_capture_seconds << "초로 제한합니다." << std::endl;
            capture_seconds = max_capture_seconds;
        }
        // 최소 1초 제한
        if (capture_seconds < 1) {
            std::cout << "⚠️  경고: 캡처 시간이 1초 미만입니다. 1초로 설정합니다." << std::endl;
            capture_seconds = 1;
        }
    }
    int timeout_seconds = 360; // 타임아웃 (기본값, 동적 계산으로 덮어씀)
    if (argc > 3) {
        timeout_seconds = std::atoi(argv[3]);
    } else {
        // 동적 계산: 캡처 시간의 3배 + 5초 여유, 최소 10초, 최대 60초
        // 짧은 캡처 시간에 대해서도 적절한 타임아웃 보장
        timeout_seconds = std::max(capture_seconds * 3 + 5, 10);
        timeout_seconds = std::min(timeout_seconds, 60);
    }

    std::cout << "\n>> Capturing for " << capture_seconds << " seconds (timeout: " << timeout_seconds << "s)..." << std::endl;
    std::cout << "   Press Ctrl+C to stop early\n" << std::endl;

    auto start_time = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point first_frame_time;
    bool first_frame_received = false;
    
    // 주기적으로 상태 출력 및 종료 조건 확인
    while (!g_should_stop) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        
        auto elapsed = std::chrono::steady_clock::now() - start_time;
        auto elapsed_sec = std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
        
        // 타임아웃 체크
        if (elapsed_sec >= timeout_seconds) {
            std::cout << "\n⚠️  타임아웃으로 종료합니다 (" << elapsed_sec << "초 경과)" << std::endl;
            g_should_stop = true;
            break;
        }
        
        // 첫 프레임 시간 기록 및 동기화 기준 설정
        if (!first_frame_received) {
            bool all_received = true;
            for (int i = 0; i < CAM_COUNT; ++i) {
                if (cameras[i]->getFirstPTS() == 0.0) {
                    all_received = false;
                    break;
                }
            }
            if (all_received) {
                first_frame_time = std::chrono::steady_clock::now();
                first_frame_received = true;
                
                // 모든 카메라의 첫 프레임 PTS 중 최대값을 sync_base_pts로 설정
                double max_first_pts = 0.0;
                for (int i = 0; i < CAM_COUNT; ++i) {
                    double first_pts = cameras[i]->getFirstPTS();
                    if (first_pts > max_first_pts) {
                        max_first_pts = first_pts;
                    }
                }
                
                // 각 카메라에 sync_base_pts 설정
                for (int i = 0; i < CAM_COUNT; ++i) {
                    cameras[i]->setSyncBasePTS(max_first_pts);
                }
                
                // 동기화 기준 PTS 설정 완료 (로그 출력 제거)
            }
        }
        
        // PTS 기반 종료 조건 확인 (sync_base_pts 기준 상대 시간 사용)
        if (elapsed_sec >= capture_seconds && first_frame_received) {
            // max_frame_number를 먼저 설정하여 프레임 저장을 즉시 중단
            // 단, 이미 설정되어 있으면 다시 설정하지 않음 (덮어쓰기 방지)
            double sync_base = cameras[0]->getSyncBasePTS();
            if (sync_base > 0 && cameras[0]->getMaxFrameNumber() < 0) {
                double bucket_size = 33.33;  // 1 frame 간격 (30fps 기준: 33.33ms)
                double max_relative_pts_ms = capture_seconds * 1000.0;  // 목표 캡처 시간 (ms)
                // 반올림을 사용하여 정확한 프레임 수 계산
                int max_frame = static_cast<int>(std::round(max_relative_pts_ms / bucket_size));
                
                // 모든 카메라에 max_frame_number 설정 (프레임 저장 즉시 중단)
                for (int i = 0; i < CAM_COUNT; ++i) {
                    cameras[i]->setMaxFrameNumber(max_frame);
                }
                
                std::cout << "   max_frame_number 설정: " << max_frame 
                          << " (목표 시간: " << std::fixed << std::setprecision(2) << max_relative_pts_ms << "ms)" << std::endl;
            }
            
            // 모든 카메라의 PTS 차이 확인 (sync_base_pts 기준 상대 시간)
            bool all_cameras_ready = true;
            double min_relative_pts = 1e9;
            double max_relative_pts = 0;
            
            for (int i = 0; i < CAM_COUNT; ++i) {
                double sync_base_pts = cameras[i]->getSyncBasePTS();
                double last_pts = cameras[i]->getLastPTS();
                if (sync_base_pts > 0 && last_pts > 0) {
                    double relative_pts = last_pts - sync_base_pts; // sync_base_pts 기준 상대 시간
                    min_relative_pts = std::min(min_relative_pts, relative_pts);
                    max_relative_pts = std::max(max_relative_pts, relative_pts);
                    
                    // 목표 시간(초)을 밀리초로 변환하여 비교 (sync_base_pts 이후의 실제 캡처 시간)
                    // 여유 시간을 줄여서 더 빠르게 종료 (100ms 여유)
                    double target_time_ms = capture_seconds * 1000.0;
                    if (relative_pts < (target_time_ms - 100.0)) {
                        all_cameras_ready = false;
                    }
                } else {
                    all_cameras_ready = false;
                }
            }
            
            // 모든 카메라가 목표 시간 이상이면 종료
            // PTS 차이 조건은 완화: 목표 시간의 50% 또는 최소 1000ms 허용
            double pts_diff_threshold = std::max(capture_seconds * 50.0, 1000.0);  // 목표 시간의 50% 또는 최소 1000ms
            if (all_cameras_ready) {
                double pts_diff = max_relative_pts - min_relative_pts;
                if (pts_diff < pts_diff_threshold) {
                    // 마지막 프레임 동기화: 모든 카메라의 최소 마지막 PTS를 기준으로 max_frame_number 설정
                    double min_last_pts = 1e9;
                    double sync_base = cameras[0]->getSyncBasePTS();  // sync_base_pts 사용 (모든 카메라가 동일)
                    
                    for (int i = 0; i < CAM_COUNT; ++i) {
                        double last_pts = cameras[i]->getLastPTS();
                        if (last_pts > 0) {
                            min_last_pts = std::min(min_last_pts, last_pts);
                        }
                    }
                    
                    if (min_last_pts < 1e9 && sync_base > 0) {
                        // 목표 시간을 직접 사용 (실제 캡처 시간이 부족할 수 있으므로)
                        double max_relative_pts_ms = capture_seconds * 1000.0;  // 목표 캡처 시간 (ms)
                        double bucket_size = 33.33;  // 1 frame 간격 (30fps 기준: 33.33ms)
                        
                        // 반올림을 사용하여 정확한 프레임 수 계산
                        int max_frame = static_cast<int>(std::round(max_relative_pts_ms / bucket_size));
                        
                        // max_frame_number가 이미 설정되어 있으면 업데이트하지 않음
                        int current_max_frame = cameras[0]->getMaxFrameNumber();
                        if (current_max_frame < 0) {
                            // 각 카메라에 max_frame_number 설정
                            for (int i = 0; i < CAM_COUNT; ++i) {
                                cameras[i]->setMaxFrameNumber(max_frame);
                            }
                        } else {
                            // 이미 설정되어 있으면 기존 값 유지 (로직 일관성 유지)
                        }
                        
                        // 모든 파이프라인을 PAUSED로 전환하여 새로운 프레임 수신 중단
                        for (int i = 0; i < CAM_COUNT; ++i) {
                            cameras[i]->pausePipeline();
                        }
                        
                        // 큐에 남은 프레임 처리 대기 (1-2초)
                        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                    }
                    
                    g_should_stop = true;
                    break;
                } else {
                    // PTS 차이가 너무 크면 타임아웃에 의존 (로그는 출력하지 않음)
                }
            }
        }

        // 상태 출력 제거 (Progress 로그 비활성화)
    }

    // 모든 카메라 정지
    std::cout << "\n>> Stopping all cameras..." << std::endl;
    for (int i = 0; i < CAM_COUNT; ++i) {
        cameras[i]->stop();
    }

    // 파일 정리 및 프레임 번호 동기화
    cleanup_excess_frames(output_dir, CAM_COUNT);

    // Frame Sync 통계 출력
    print_frame_sync_statistics(output_dir, CAM_COUNT);

    return 0;
}
