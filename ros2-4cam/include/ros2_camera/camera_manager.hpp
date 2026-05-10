#ifndef ROS2_CAMERA__CAMERA_MANAGER_HPP_
#define ROS2_CAMERA__CAMERA_MANAGER_HPP_

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/camera_info.hpp>
#include <cv_bridge/cv_bridge.h>
#include <image_transport/image_transport.hpp>
#include <std_msgs/msg/header.hpp>
#include <std_srvs/srv/empty.hpp>

#include <gst/gst.h>
#include <gst/app/gstappsink.h>
#include <opencv2/opencv.hpp>

#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <memory>
#include <string>
#include <chrono>
#include <cstdint>
#include <queue>

namespace ros2_camera
{

struct CameraConfig
{
  int id;
  std::string device;
  int width;
  int height;
  int fps;
  std::string namespace_;
  std::string camera_type;
  std::string gstreamer_pipeline;
  /** GPU 스케일 출력 크기. 0이면 스케일 없음. 설정 시 nvvidconv에서 리사이즈해 GPU 사용 증가·CPU 부하 감소 */
  int scale_width{0};
  int scale_height{0};
  /** true면 GStreamer v4l2src 대신 OpenCV VideoCapture(V4L2)로 캡처. CCG3 등 버퍼 미지원 드라이버에서 검은 화면 방지 */
  bool use_opencv_capture{false};
  /** true면 Image와 동일 frame_id/stamp로 CameraInfo 발행 (캘리브레이션·image_geometry용). usb_cam 호환. */
  bool publish_camera_info{true};
  /**
   * true면 Image/CameraInfo header.stamp를 발행 시각이 아니라 캡처 시각 기반으로 둠.
   * - use_v4l2_buffer_timestamp=on, OpenCV 경로: V4L2 MMAP·DQBUF의 v4l2_buffer.timestamp(단조 시각)을 wall-clock(ROS)으로 변환.
   * - use_v4l2_buffer_timestamp=off, OpenCV 경로: cap.read 직후 ROS now().
   * GStreamer: 샘플 수신 직후 now().
   */
  bool use_hardware_timestamp{false};
  /** use_opencv_capture= true일 때: true면 V4L2 MMAP으로 읽고 header.stamp에 V4L2 buf.timestamp( wall-clock 대응 ) 사용. false면 기존 cap.read+now(또는 use_hardware_timestamp와 동일 규칙) */
  bool use_v4l2_buffer_timestamp{true};
  /** true면 cap.read / 색변환·resize / GStreamer 콜백 / publish 구간 ns를 10초마다 로그 */
  bool profile_pipeline_timings{false};
};

class CameraManager
{
public:
  explicit CameraManager(rclcpp::Node::SharedPtr parent_node, const CameraConfig& config);
  ~CameraManager();

  bool isRunning() const { return running_.load(); }
  int64_t getTotalFrames() const { return total_frames_.load(); }
  int64_t getDroppedFrames() const { return dropped_frames_.load(); }
  int64_t getPublishedFrames() const { return published_frames_.load(); }
  const CameraConfig& getConfig() const { return config_; }

private:
  bool initGStreamer();
  void opencvCaptureLoop();
  void v4l2MmapCaptureLoop();
  void opencvReadLoop();
  static GstFlowReturn onNewSample(GstAppSink* appsink, gpointer user_data);
  void captureThread();
  /** @param stamp_ros V4L2 MMAP·DQBUF 스탬프, cap.read 직후 now, 또는 GStreamer 콜백 직후 now (use_capture_stamp·경로에 따름) */
  void publishImage(const cv::Mat& frame, bool use_capture_stamp, const rclcpp::Time& stamp_ros);
  void cleanupGStreamer();
  std::string buildDefaultPipeline() const;
  void onStartCapture(const std::shared_ptr<std_srvs::srv::Empty::Request>,
                      std::shared_ptr<std_srvs::srv::Empty::Response>);
  void onStopCapture(const std::shared_ptr<std_srvs::srv::Empty::Request>,
                     std::shared_ptr<std_srvs::srv::Empty::Response>);

  CameraConfig config_;
  rclcpp::Node::SharedPtr parent_node_;

  // GStreamer
  GstElement* pipeline_ = nullptr;

  // ROS2
  image_transport::Publisher image_pub_;
  rclcpp::Publisher<sensor_msgs::msg::CameraInfo>::SharedPtr camera_info_pub_;
  rclcpp::Service<std_srvs::srv::Empty>::SharedPtr start_capture_srv_;
  rclcpp::Service<std_srvs::srv::Empty>::SharedPtr stop_capture_srv_;

  /** false면 캡처는 유지하되 발행만 중단 (start/stop_capture 서비스용). */
  std::atomic<bool> capturing_enabled_{true};

  // Threading
  std::thread capture_thread_;
  std::thread opencv_capture_thread_;
  std::atomic<bool> running_{false};
  std::mutex frame_mutex_;
  std::condition_variable frame_cv_;
  struct ImageSlot
  {
    cv::Mat mat;
    rclcpp::Time stamp_ros{};
    bool use_capture_stamp{false};
  };
  std::queue<ImageSlot> frame_queue_;

  // Statistics
  std::atomic<int64_t> total_frames_{0};
  std::atomic<int64_t> dropped_frames_{0};
  std::atomic<int64_t> published_frames_{0};

  // Optional pipeline profiling (10초 통계 구간에서 집계·리셋)
  std::mutex prof_mutex_;
  uint64_t prof_read_ns_sum_{0};
  uint64_t prof_process_ns_sum_{0};
  uint64_t prof_gst_cb_ns_sum_{0};
  uint64_t prof_publish_ns_sum_{0};
  uint64_t prof_capture_samples_{0};
  uint64_t prof_publish_samples_{0};

  bool first_frame_logged_{false};
};

}  // namespace ros2_camera

#endif  // ROS2_CAMERA__CAMERA_MANAGER_HPP_
