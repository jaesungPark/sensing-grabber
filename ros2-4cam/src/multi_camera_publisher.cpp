#include <rclcpp/rclcpp.hpp>
#include <memory>
#include <vector>
#include <string>
#include <map>
#include <fstream>
#include <cstdlib>
#include "ros2_camera/camera_manager.hpp"

using namespace ros2_camera;

static constexpr int kMaxCameras = 4;

static bool isJetson()
{
  if (std::getenv("JETSON_MODEL") != nullptr) return true;
  std::ifstream f("/etc/nv_tegra_release");
  return f.good();
}

class MultiCameraPublisher : public rclcpp::Node
{
public:
  MultiCameraPublisher()
  : Node("multi_camera_publisher")
  {
    // 카메라 설정 로드
    loadCameraConfigs();

    RCLCPP_INFO(this->get_logger(), "멀티 카메라 Publisher 초기화 시작: %zu 대의 카메라", camera_configs_.size());
  }

  void initialize()
  {
    // 생성자 완료 후 초기화 (shared_from_this 사용 가능)
    auto shared_this = std::static_pointer_cast<rclcpp::Node>(shared_from_this());
    for (const auto& config : camera_configs_) {
      auto manager = std::make_shared<CameraManager>(shared_this, config);
      camera_managers_.push_back(manager);
    }

    RCLCPP_INFO(this->get_logger(), "멀티 카메라 Publisher 초기화 완료: %zu 대의 카메라", camera_managers_.size());
  }

  ~MultiCameraPublisher()
  {
    camera_managers_.clear();
  }

private:
  void loadCameraConfigs()
  {
    this->declare_parameter("num_cameras", 4);
    int n = this->get_parameter("num_cameras").as_int();
    if (n < 1) {
      n = 1;
    }
    if (n > kMaxCameras) {
      n = kMaxCameras;
    }
    num_cameras_ = static_cast<size_t>(n);
    RCLCPP_INFO(this->get_logger(), "num_cameras=%zu (cameras.0..%zu 만 로드·오픈)", num_cameras_, num_cameras_ - 1);

    // YAML 파라미터가 반영되도록 기본값으로 declare 후 get (params_file 로드 시 덮어씀)
    for (size_t i = 0; i < num_cameras_; ++i) {
      std::string p = "cameras." + std::to_string(i) + ".";
      this->declare_parameter(p + "id", static_cast<int>(i));
      this->declare_parameter(p + "device", "/dev/video" + std::to_string(i));
      this->declare_parameter(p + "width", 1920);
      this->declare_parameter(p + "height", 1536);
      this->declare_parameter(p + "fps", 30);
      this->declare_parameter(p + "namespace", "camera" + std::to_string(i));
      this->declare_parameter(p + "camera_type", std::string("ISX031"));
      this->declare_parameter(p + "gstreamer_pipeline", std::string(""));
      this->declare_parameter(p + "scale_width", 0);
      this->declare_parameter(p + "scale_height", 0);
      this->declare_parameter(p + "use_opencv_capture", true);  // x86/CCG3 기본: v4l2src 검은 화면 방지
      this->declare_parameter(p + "publish_camera_info", true);  // usb_cam 호환: Image와 쌍으로 CameraInfo 발행
      this->declare_parameter(p + "use_hardware_timestamp", true);  // true: 캡처/캡처에 대응하는 stamp. false: 발행 시각 now()
      this->declare_parameter(
        p + "use_v4l2_buffer_timestamp", true);  // OpenCV: V4L2 MMAP+DQBUF ts->header( wall-clock ). false: cap.read
    }
    this->declare_parameter("profile_pipeline_timings", false);

    const bool profile_pipeline_timings = this->get_parameter("profile_pipeline_timings").as_bool();

    for (size_t i = 0; i < num_cameras_; ++i) {
      std::string prefix = "cameras." + std::to_string(i) + ".";
      CameraConfig config;
      try {
        config.id = this->get_parameter(prefix + "id").as_int();
        config.device = this->get_parameter(prefix + "device").as_string();
        config.width = this->get_parameter(prefix + "width").as_int();
        config.height = this->get_parameter(prefix + "height").as_int();
        config.fps = this->get_parameter(prefix + "fps").as_int();
        config.namespace_ = this->get_parameter(prefix + "namespace").as_string();
        config.camera_type = this->get_parameter(prefix + "camera_type").as_string();
        config.gstreamer_pipeline = this->get_parameter(prefix + "gstreamer_pipeline").as_string();
        config.scale_width = this->get_parameter(prefix + "scale_width").as_int();
        config.scale_height = this->get_parameter(prefix + "scale_height").as_int();
        config.use_opencv_capture = this->get_parameter(prefix + "use_opencv_capture").as_bool();
        config.publish_camera_info = this->get_parameter(prefix + "publish_camera_info").as_bool();
        config.use_hardware_timestamp = this->get_parameter(prefix + "use_hardware_timestamp").as_bool();
        config.use_v4l2_buffer_timestamp = this->get_parameter(prefix + "use_v4l2_buffer_timestamp").as_bool();
        config.profile_pipeline_timings = profile_pipeline_timings;
        // x86 + ISX031(CCG3): GStreamer v4l2src 검은 화면/버퍼 오류 방지를 위해 OpenCV 캡처 강제
        if (!isJetson() && config.camera_type == "ISX031") {
          config.use_opencv_capture = true;
        }

        camera_configs_.push_back(config);
        if (config.scale_width > 0 && config.scale_height > 0) {
          RCLCPP_INFO(this->get_logger(), "카메라 %d 설정 로드: %s, %dx%d, %d FPS, GPU 스케일 %dx%d",
                     config.id, config.device.c_str(), config.width, config.height, config.fps,
                     config.scale_width, config.scale_height);
        } else {
          RCLCPP_INFO(this->get_logger(), "카메라 %d 설정 로드: %s, %dx%d, %d FPS",
                     config.id, config.device.c_str(), config.width, config.height, config.fps);
        }
      } catch (const std::exception& e) {
        RCLCPP_WARN(this->get_logger(), "카메라 %zu 파라미터 읽기 오류: %s. 기본값 사용", i, e.what());
        config.id = static_cast<int>(i);
        config.device = "/dev/video" + std::to_string(i);
        config.width = 1920;
        config.height = 1536;
        config.fps = 30;
        config.namespace_ = "camera" + std::to_string(i);
        config.camera_type = "ISX031";
        config.gstreamer_pipeline = "";
        config.scale_width = 0;
        config.scale_height = 0;
        config.use_opencv_capture = (!isJetson() && config.camera_type == "ISX031");
        config.publish_camera_info = true;
        config.use_hardware_timestamp = true;
        config.use_v4l2_buffer_timestamp = true;
        config.profile_pipeline_timings = profile_pipeline_timings;
        camera_configs_.push_back(config);
      }
    }

    if (camera_configs_.empty()) {
      RCLCPP_WARN(this->get_logger(), "카메라 설정이 없습니다. 기본 설정을 사용합니다.");
      loadDefaultConfigs();
    }
  }

  void loadDefaultConfigs()
  {
    const bool profile_pipeline_timings = this->get_parameter("profile_pipeline_timings").as_bool();
    for (int i = 0; i < static_cast<int>(num_cameras_); ++i) {
      CameraConfig config;
      config.id = i;
      config.device = "/dev/video" + std::to_string(i);
      config.width = 1920;
      config.height = 1536;
      config.fps = 30;
      config.namespace_ = "camera" + std::to_string(i);
      config.camera_type = "ISX031";
      config.gstreamer_pipeline = "";
      config.scale_width = 0;
      config.scale_height = 0;
      config.use_opencv_capture = (!isJetson() && config.camera_type == "ISX031");
      config.publish_camera_info = true;
      config.use_hardware_timestamp = true;
      config.use_v4l2_buffer_timestamp = true;
      config.profile_pipeline_timings = profile_pipeline_timings;
      camera_configs_.push_back(config);
    }
  }

  size_t num_cameras_{4};
  std::vector<CameraConfig> camera_configs_;
  std::vector<std::shared_ptr<CameraManager>> camera_managers_;
};

int main(int argc, char** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<MultiCameraPublisher>();
  node->initialize();  // 생성자 완료 후 초기화
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
