#include <rclcpp/rclcpp.hpp>
#include <memory>
#include <vector>
#include <string>
#include <map>
#include "ros2_camera/camera_manager.hpp"

using namespace ros2_camera;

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
    // 각 카메라 설정 파싱 (인덱스 기반)
    // YAML 파일에서 직접 파라미터를 읽어옴
    for (size_t i = 0; i < 4; ++i) {
      std::string prefix = "cameras." + std::to_string(i) + ".";
      
      CameraConfig config;
      
      // 파라미터가 존재하는지 확인 후 가져오기
      if (this->has_parameter(prefix + "id")) {
        try {
          config.id = this->get_parameter(prefix + "id").as_int();
          config.device = this->get_parameter(prefix + "device").as_string();
          config.width = this->get_parameter(prefix + "width").as_int();
          config.height = this->get_parameter(prefix + "height").as_int();
          config.fps = this->get_parameter(prefix + "fps").as_int();
          config.namespace_ = this->get_parameter(prefix + "namespace").as_string();
          config.camera_type = this->get_parameter(prefix + "camera_type").as_string();
          config.gstreamer_pipeline = this->get_parameter(prefix + "gstreamer_pipeline").as_string();
          
          camera_configs_.push_back(config);
          RCLCPP_INFO(this->get_logger(), "카메라 %d 설정 로드: %s, %dx%d, %d FPS",
                     config.id, config.device.c_str(), config.width, config.height, config.fps);
        } catch (const std::exception& e) {
          RCLCPP_WARN(this->get_logger(), "카메라 %zu 파라미터 읽기 오류: %s. 기본값 사용", i, e.what());
          // 기본값 사용
          config.id = static_cast<int>(i);
          config.device = "/dev/video" + std::to_string(i);
          config.width = 1920;
          config.height = 1536;
          config.fps = 30;
          config.namespace_ = "camera" + std::to_string(i);
          config.camera_type = "ISX031";
          config.gstreamer_pipeline = "";
          camera_configs_.push_back(config);
        }
      } else {
        // 파라미터가 없으면 기본값 사용
        config.id = static_cast<int>(i);
        config.device = "/dev/video" + std::to_string(i);
        config.width = 1920;
        config.height = 1536;
        config.fps = 30;
        config.namespace_ = "camera" + std::to_string(i);
        config.camera_type = "ISX031";
        config.gstreamer_pipeline = "";
        camera_configs_.push_back(config);
        RCLCPP_INFO(this->get_logger(), "카메라 %d 기본 설정 사용: %s, %dx%d, %d FPS",
                   config.id, config.device.c_str(), config.width, config.height, config.fps);
      }
    }

    if (camera_configs_.empty()) {
      RCLCPP_WARN(this->get_logger(), "카메라 설정이 없습니다. 기본 설정을 사용합니다.");
      loadDefaultConfigs();
    }
  }

  void loadDefaultConfigs()
  {
    // 기본 설정: 4대의 ISX031 카메라
    for (int i = 0; i < 4; ++i) {
      CameraConfig config;
      config.id = i;
      config.device = "/dev/video" + std::to_string(i);
      config.width = 1920;
      config.height = 1536;
      config.fps = 30;
      config.namespace_ = "camera" + std::to_string(i);
      config.camera_type = "ISX031";
      config.gstreamer_pipeline = "";
      camera_configs_.push_back(config);
    }
  }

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
