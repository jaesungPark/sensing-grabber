#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <cv_bridge/cv_bridge.h>
#include <image_transport/image_transport.hpp>
#include "ros2_camera/msg/detection_array.hpp"
#include <opencv2/opencv.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace ros2_camera::msg;

class VisualizationNode : public rclcpp::Node
{
public:
  VisualizationNode()
  : Node("visualization_node")
  {
    // 파라미터 선언
    this->declare_parameter<std::string>("image_topic", "/camera0/image_raw");
    this->declare_parameter<std::string>("detection_topic", "/camera0/detections");
    this->declare_parameter<std::string>("output_topic", "/camera0/visualization");
    this->declare_parameter<int>("num_cameras", 4);

    // 파라미터 가져오기
    std::string image_topic = this->get_parameter("image_topic").as_string();
    std::string detection_topic = this->get_parameter("detection_topic").as_string();
    std::string output_topic = this->get_parameter("output_topic").as_string();
    // int num_cameras = this->get_parameter("num_cameras").as_int();  // Not used currently

    // QoS 설정
    rclcpp::QoS qos(1);
    qos.best_effort();
    qos.durability_volatile();

    // Subscriber 생성
    image_sub_ = image_transport::create_subscription(
      this,
      image_topic,
      [this](const sensor_msgs::msg::Image::ConstSharedPtr& msg) {
        current_image_ = msg;
        // 이미지를 받으면 즉시 visualization 발행 (detections는 선택사항)
        visualize();
      },
      "raw",
      qos.get_rmw_qos_profile()
    );

    detection_sub_ = this->create_subscription<DetectionArray>(
      detection_topic,
      qos,
      [this](const DetectionArray::SharedPtr msg) {
        current_detections_ = msg;
        // detections를 받으면 현재 이미지가 있을 때 visualization 업데이트
        if (current_image_) {
          visualize();
        }
      }
    );

    // Publisher 생성
    vis_pub_ = image_transport::create_publisher(this, output_topic, qos.get_rmw_qos_profile());

    RCLCPP_INFO(this->get_logger(), "시각화 노드 시작됨");
    RCLCPP_INFO(this->get_logger(), "이미지 토픽: %s, 검출 토픽: %s, 출력 토픽: %s",
                image_topic.c_str(), detection_topic.c_str(), output_topic.c_str());
  }

private:
  void visualize()
  {
    // 이미지가 없으면 발행하지 않음
    if (!current_image_) {
      return;
    }

    try {
      // OpenCV Mat로 변환
      cv_bridge::CvImagePtr cv_ptr = cv_bridge::toCvCopy(current_image_, "bgr8");
      cv::Mat image = cv_ptr->image;

      // 검출 결과가 있으면 그리기
      if (current_detections_) {
        for (const auto& det : current_detections_->detections) {
          // 바운딩 박스 그리기
          cv::Point pt1(static_cast<int>(det.x_min), static_cast<int>(det.y_min));
          cv::Point pt2(static_cast<int>(det.x_max), static_cast<int>(det.y_max));
          cv::Scalar color(0, 255, 0);  // 녹색
          cv::rectangle(image, pt1, pt2, color, 2);

          // 라벨 및 신뢰도 표시
          std::string label = det.class_label + ": " + std::to_string(det.confidence).substr(0, 4);
          cv::Point text_pt(pt1.x, pt1.y - 10);
          cv::putText(image, label, text_pt, cv::FONT_HERSHEY_SIMPLEX, 0.5, color, 2);
        }
      }

      // ROS 메시지로 변환 및 발행
      std_msgs::msg::Header header;
      header.stamp = this->now();
      header.frame_id = current_image_->header.frame_id;

      sensor_msgs::msg::Image::SharedPtr vis_msg =
        cv_bridge::CvImage(header, "bgr8", image).toImageMsg();

      vis_pub_.publish(vis_msg);

    } catch (cv_bridge::Exception& e) {
      RCLCPP_ERROR(this->get_logger(), "cv_bridge 예외: %s", e.what());
    }
  }

  sensor_msgs::msg::Image::ConstSharedPtr current_image_;
  DetectionArray::SharedPtr current_detections_;
  image_transport::Subscriber image_sub_;
  rclcpp::Subscription<DetectionArray>::SharedPtr detection_sub_;
  image_transport::Publisher vis_pub_;
};

int main(int argc, char** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<VisualizationNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
