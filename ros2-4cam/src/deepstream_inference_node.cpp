#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <cv_bridge/cv_bridge.h>
#include <image_transport/image_transport.hpp>
#include "ros2_camera/deepstream_wrapper.hpp"
#include "ros2_camera/msg/detection_array.hpp"
#include "ros2_camera/msg/detection.hpp"
#include <memory>
#include <string>

using namespace ros2_camera;
using namespace ros2_camera::msg;

// Use Detection from deepstream_wrapper namespace
using DeepStreamDetection = ros2_camera::Detection;

class DeepStreamInferenceNode : public rclcpp::Node
{
public:
  DeepStreamInferenceNode()
  : Node("deepstream_inference_node")
  {
    // 파라미터 선언
    this->declare_parameter<std::string>("config_file", "");
    this->declare_parameter<std::string>("input_topic", "/camera0/image_raw");
    this->declare_parameter<std::string>("output_topic", "/camera0/detections");
    this->declare_parameter<std::string>("camera_namespace", "camera0");
    this->declare_parameter<int>("camera_id", 0);
    this->declare_parameter<int>("width", 1920);
    this->declare_parameter<int>("height", 1536);
    this->declare_parameter<int>("fps", 30);
    this->declare_parameter<bool>("use_direct_camera", false);

    // 파라미터 가져오기
    config_file_ = this->get_parameter("config_file").as_string();
    input_topic_ = this->get_parameter("input_topic").as_string();
    output_topic_ = this->get_parameter("output_topic").as_string();
    camera_namespace_ = this->get_parameter("camera_namespace").as_string();
    camera_id_ = this->get_parameter("camera_id").as_int();
    width_ = this->get_parameter("width").as_int();
    height_ = this->get_parameter("height").as_int();
    fps_ = this->get_parameter("fps").as_int();
    use_direct_camera_ = this->get_parameter("use_direct_camera").as_bool();

    // Publisher 생성
    detection_pub_ = this->create_publisher<DetectionArray>(output_topic_, 10);

    if (use_direct_camera_) {
      // 직접 카메라 사용 모드
      initializeDirectCamera();
    } else {
      // ROS2 토픽 구독 모드
      initializeTopicSubscriber();
    }

    RCLCPP_INFO(this->get_logger(), "DeepStream 추론 노드 시작됨");
    RCLCPP_INFO(this->get_logger(), "입력 토픽: %s, 출력 토픽: %s", input_topic_.c_str(), output_topic_.c_str());
  }

  ~DeepStreamInferenceNode()
  {
    if (deepstream_) {
      deepstream_->stop();
    }
  }

private:
  void initializeDirectCamera()
  {
    // DeepStream 래퍼 초기화
    deepstream_ = std::make_unique<DeepStreamWrapper>();
    
    if (!config_file_.empty()) {
      if (!deepstream_->initialize(config_file_)) {
        RCLCPP_ERROR(this->get_logger(), "DeepStream 초기화 실패");
        return;
      }
    }

    // GStreamer 파이프라인 생성 (DeepStream 포함)
    std::string pipeline_str = buildPipeline(camera_id_, width_, height_, fps_, config_file_);
    
    if (!deepstream_->createPipeline(pipeline_str)) {
      RCLCPP_ERROR(this->get_logger(), "DeepStream 파이프라인 생성 실패");
      return;
    }

    // 검출 콜백 설정
    deepstream_->setDetectionCallback(
      [this](const std::vector<DeepStreamDetection>& detections) {
        publishDetections(detections);
      }
    );

    // DeepStream 시작
    if (!deepstream_->start()) {
      RCLCPP_ERROR(this->get_logger(), "DeepStream 시작 실패");
      return;
    }
  }

  void initializeTopicSubscriber()
  {
    // ROS2 이미지 토픽 구독
    image_sub_ = image_transport::create_subscription(
      this,
      input_topic_,
      [this](const sensor_msgs::msg::Image::ConstSharedPtr& msg) {
        processImage(msg);
      },
      "raw",
      rclcpp::QoS(1).best_effort().get_rmw_qos_profile()
    );

    RCLCPP_INFO(this->get_logger(), "ROS2 이미지 토픽 구독 모드: %s", input_topic_.c_str());
    RCLCPP_WARN(this->get_logger(), "토픽 구독 모드는 아직 구현되지 않았습니다. 직접 카메라 모드를 사용하세요.");
  }

  void processImage(const sensor_msgs::msg::Image::ConstSharedPtr& msg)
  {
    // TODO: 이미지를 DeepStream 파이프라인으로 전달
    // 현재는 직접 카메라 모드만 지원
  }

  std::string buildPipeline(int camera_id, int width, int height, int fps, const std::string& config_file)
  {
    // 기본 DeepStream 파이프라인 (설정 파일 사용)
    if (!config_file.empty()) {
      // 설정 파일 기반 파이프라인
      return "nvarguscamerasrc sensor-id=" + std::to_string(camera_id) +
             " ! video/x-raw(memory:NVMM),format=NV12,width=" + std::to_string(width) +
             ",height=" + std::to_string(height) +
             ",framerate=" + std::to_string(fps) + "/1" +
             " ! m.sink_0 nvstreammux name=m batch-size=1 width=" + std::to_string(width) +
             " height=" + std::to_string(height) +
             " ! nvinfer config-file-path=" + config_file +
             " ! nvdsosd ! nvegltransform ! nveglglessink";
    } else {
      // 기본 파이프라인 (설정 파일 없음)
      return "nvarguscamerasrc sensor-id=" + std::to_string(camera_id) +
             " ! video/x-raw(memory:NVMM),format=NV12,width=" + std::to_string(width) +
             ",height=" + std::to_string(height) +
             ",framerate=" + std::to_string(fps) + "/1" +
             " ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! appsink";
    }
  }

  void publishDetections(const std::vector<DeepStreamDetection>& detections)
  {
    auto msg = DetectionArray();
    msg.header.stamp = this->now();
    msg.header.frame_id = "camera_frame";

    for (const auto& det : detections) {
      ros2_camera::msg::Detection detection_msg;
      detection_msg.x_min = det.x_min;
      detection_msg.y_min = det.y_min;
      detection_msg.x_max = det.x_max;
      detection_msg.y_max = det.y_max;
      detection_msg.class_label = det.class_label;
      detection_msg.confidence = det.confidence;
      detection_msg.class_id = det.class_id;
      msg.detections.push_back(detection_msg);
    }

    detection_pub_->publish(msg);
  }

  std::unique_ptr<DeepStreamWrapper> deepstream_;
  rclcpp::Publisher<DetectionArray>::SharedPtr detection_pub_;
  image_transport::Subscriber image_sub_;

  // 파라미터
  std::string config_file_;
  std::string input_topic_;
  std::string output_topic_;
  std::string camera_namespace_;
  int camera_id_;
  int width_;
  int height_;
  int fps_;
  bool use_direct_camera_;
};

int main(int argc, char** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<DeepStreamInferenceNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
