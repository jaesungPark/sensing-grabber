#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include "ros2_camera/msg/performance_metrics.hpp"
#include <chrono>
#include <memory>
#include <string>
#include <map>
#include <fstream>
#include <sstream>

using namespace ros2_camera::msg;

class PerformanceMonitorNode : public rclcpp::Node
{
public:
  PerformanceMonitorNode()
  : Node("performance_monitor_node")
  {
    // 파라미터 선언
    this->declare_parameter<int>("num_cameras", 4);
    this->declare_parameter<float>("update_rate", 1.0);  // Hz
    this->declare_parameter<std::string>("output_topic", "/performance/metrics");

    // 파라미터 가져오기
    num_cameras_ = this->get_parameter("num_cameras").as_int();
    update_rate_ = this->get_parameter("update_rate").as_double();
    std::string output_topic = this->get_parameter("output_topic").as_string();

    // QoS 설정 (BEST_EFFORT로 지연 최소화, 카메라와 동일하게)
    // depth를 크게 설정하여 빠른 메시지도 놓치지 않도록 함
    rclcpp::QoS qos(100);  // depth 증가로 빠른 메시지 처리
    qos.best_effort();
    qos.durability_volatile();

    // Publisher 생성
    metrics_pub_ = this->create_publisher<PerformanceMetrics>(output_topic, qos);

    // 각 카메라에 대한 이미지 토픽 구독
    // 콜백을 최소화하여 빠르게 처리
    for (int i = 0; i < num_cameras_; ++i) {
      std::string topic = "/camera" + std::to_string(i) + "/image_raw";
      auto sub = this->create_subscription<sensor_msgs::msg::Image>(
        topic,
        qos,
        [this, i](const sensor_msgs::msg::Image::SharedPtr msg) {
          // 헤더의 타임스탬프만 사용하여 빠르게 처리
          updateCameraMetrics(i, msg->header.stamp);
        }
      );
      image_subs_.push_back(sub);
    }

    // 타이머로 주기적으로 메트릭 발행
    timer_ = this->create_wall_timer(
      std::chrono::milliseconds(static_cast<int>(1000.0 / update_rate_)),
      [this]() {
        publishMetrics();
      }
    );

    RCLCPP_INFO(this->get_logger(), "성능 모니터링 노드 시작됨");
    RCLCPP_INFO(this->get_logger(), "모니터링 카메라 수: %d, 업데이트 주기: %.1f Hz", num_cameras_, update_rate_);
  }

private:
  struct CameraStats
  {
    std::chrono::time_point<std::chrono::steady_clock> last_frame_time;
    std::chrono::time_point<std::chrono::steady_clock> window_start_time;
    std::vector<std::chrono::time_point<std::chrono::steady_clock>> frame_times;
    int64_t frame_count = 0;
    int64_t dropped_count = 0;
    double fps = 0.0;
    double latency_ms = 0.0;
    bool initialized = false;
  };

  void updateCameraMetrics(int camera_id, const rclcpp::Time& stamp)
  {
    auto now = std::chrono::steady_clock::now();
    auto& stats = camera_stats_[camera_id];

    // 첫 프레임 초기화
    if (!stats.initialized) {
      stats.window_start_time = now;
      stats.last_frame_time = now;
      stats.initialized = true;
      stats.frame_count = 0;
      stats.frame_times.clear();
      stats.frame_times.reserve(200);  // 최대 200개 프레임 저장 (30 FPS * 2초 * 4카메라)
    }

    // 프레임 시간 기록 (최근 2초 동안의 프레임만 유지)
    stats.frame_times.push_back(now);
    auto window_duration = std::chrono::seconds(2);
    
    // 2초 이전의 프레임 시간 제거 (벡터 erase는 느리므로, 주기적으로만 정리)
    // 매 10번째 프레임마다 정리하여 성능 향상
    if (stats.frame_count % 10 == 0) {
      while (!stats.frame_times.empty() && 
             (now - stats.frame_times.front()) > window_duration) {
        stats.frame_times.erase(stats.frame_times.begin());
      }
    }

    // FPS 계산 개선
    if (stats.frame_times.size() > 1) {
      // 최근 2초 윈도우 기반 계산
      auto window_span = std::chrono::duration_cast<std::chrono::milliseconds>(
        stats.frame_times.back() - stats.frame_times.front()).count();
      
      if (window_span > 0) {
        // 윈도우 내 프레임 수 / 시간(초) = FPS
        double window_fps = ((stats.frame_times.size() - 1) * 1000.0) / static_cast<double>(window_span);
        
        // 이동 평균으로 부드럽게 업데이트
        double alpha = 0.3;
        if (stats.fps == 0.0) {
          stats.fps = window_fps;
        } else {
          stats.fps = alpha * window_fps + (1.0 - alpha) * stats.fps;
        }
      }
    } else {
      // 프레임이 1개만 있거나 없는 경우
      if (stats.frame_count > 0) {
        // 전체 시간 기반 계산
        auto total_time_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
          now - stats.window_start_time).count();
        if (total_time_ms > 100) {  // 최소 100ms 경과 후 계산
          double total_fps = (stats.frame_count * 1000.0) / static_cast<double>(total_time_ms);
          stats.fps = total_fps;
        } else if (stats.frame_count == 1) {
          // 첫 프레임만 있는 경우, 프레임 간 시간으로 계산
          auto time_since_start = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - stats.window_start_time).count();
          if (time_since_start > 0) {
            stats.fps = 1000.0 / static_cast<double>(time_since_start);
          }
        }
      }
    }

    // 프레임 간 시간 차이 계산
    auto time_diff_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      now - stats.last_frame_time).count();
    
    // 프레임 드롭 감지 (100ms 이상 간격이면 드롭으로 간주)
    if (time_diff_ms > 100 && stats.frame_count > 0) {
      stats.dropped_count++;
    }

    // 지연시간 계산 (정확도 개선)
    auto ros_now = this->now();
    auto latency_ns = (ros_now - stamp).nanoseconds();
    stats.latency_ms = latency_ns / 1e6;  // ms

    stats.last_frame_time = now;
    stats.frame_count++;
  }

  void publishMetrics()
  {
    for (int i = 0; i < num_cameras_; ++i) {
      auto& stats = camera_stats_[i];

      auto msg = PerformanceMetrics();
      msg.header.stamp = this->now();
      msg.header.frame_id = "performance_monitor";
      msg.camera_namespace = "camera" + std::to_string(i);
      msg.fps = stats.fps;
      msg.latency_ms = stats.latency_ms;
      msg.total_frames = stats.frame_count;
      msg.dropped_frames = stats.dropped_count;

      // GPU 메트릭 가져오기
      getGpuMetrics(msg);

      // 시스템 메트릭 가져오기
      getSystemMetrics(msg);

      metrics_pub_->publish(msg);

      // 로그 출력 (주기적으로, 디버깅 정보 포함)
      static int log_counter = 0;
      if (++log_counter % 10 == 0) {
        RCLCPP_INFO(this->get_logger(),
                   "카메라 %d - FPS: %.1f, 지연: %.2f ms, 총 프레임: %ld, 드롭: %ld, 윈도우 프레임: %zu",
                   i, msg.fps, msg.latency_ms, msg.total_frames, msg.dropped_frames,
                   stats.frame_times.size());
      }
    }
  }

  void getGpuMetrics(PerformanceMetrics& msg)
  {
    // Jetson에서 GPU 메트릭 가져오기 (tegrastats 사용)
    FILE* pipe = popen("timeout 1 tegrastats 2>/dev/null | tail -1", "r");
    if (pipe) {
      char buffer[512];
      if (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        std::string line(buffer);
        try {
          // GR3D_FREQ 사용 (GPU 주파수, 사용률 근사값으로 사용)
          // 예: "GR3D_FREQ 32%" -> GPU 사용률 32%
          size_t gr3d_freq_pos = line.find("GR3D_FREQ");
          if (gr3d_freq_pos != std::string::npos) {
            size_t percent_pos = line.find('%', gr3d_freq_pos);
            if (percent_pos != std::string::npos) {
              size_t start = gr3d_freq_pos + 9; // "GR3D_FREQ" 다음
              while (start < percent_pos && (line[start] == ' ' || line[start] == '\t')) start++;
              if (start < percent_pos) {
                std::string gpu_str = line.substr(start, percent_pos - start);
                msg.gpu_usage_percent = std::stof(gpu_str);
              }
            }
          }
          
          // GPU 메모리 사용률 찾기 (예: "GPU 1234/8192MB")
          size_t gpu_mem_pos = line.find("GPU ");
          if (gpu_mem_pos != std::string::npos) {
            size_t slash_pos = line.find('/', gpu_mem_pos);
            size_t mb_pos = line.find("MB", gpu_mem_pos);
            if (slash_pos != std::string::npos && mb_pos != std::string::npos) {
              std::string used_str = line.substr(gpu_mem_pos + 4, slash_pos - gpu_mem_pos - 4);
              std::string total_str = line.substr(slash_pos + 1, mb_pos - slash_pos - 1);
              float used = std::stof(used_str);
              float total = std::stof(total_str);
              if (total > 0) {
                msg.gpu_memory_usage_percent = (used / total) * 100.0f;
              }
            }
          }
        } catch (const std::exception& e) {
          // 파싱 실패 시 기본값 유지
        }
      }
      pclose(pipe);
    }
  }

  void getSystemMetrics(PerformanceMetrics& msg)
  {
    // CPU 사용률 (간단한 방법)
    static std::ifstream stat_file("/proc/stat");
    if (stat_file.is_open()) {
      std::string line;
      std::getline(stat_file, line);
      stat_file.seekg(0);
      
      // 간단한 CPU 사용률 계산 (실제로는 더 복잡함)
      msg.cpu_usage_percent = 0.0;  // TODO: 실제 계산 구현
    }

    // 메모리 사용률
    std::ifstream meminfo("/proc/meminfo");
    if (meminfo.is_open()) {
      std::string line;
      long mem_total = 0, mem_available = 0;
      
      while (std::getline(meminfo, line)) {
        if (line.find("MemTotal:") == 0) {
          sscanf(line.c_str(), "MemTotal: %ld", &mem_total);
        } else if (line.find("MemAvailable:") == 0) {
          sscanf(line.c_str(), "MemAvailable: %ld", &mem_available);
        }
      }
      
      if (mem_total > 0) {
        msg.memory_usage_percent = ((mem_total - mem_available) / static_cast<float>(mem_total)) * 100.0f;
      }
    }
  }

  int num_cameras_;
  double update_rate_;
  std::map<int, CameraStats> camera_stats_;
  std::vector<rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr> image_subs_;
  rclcpp::Publisher<PerformanceMetrics>::SharedPtr metrics_pub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<PerformanceMonitorNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
