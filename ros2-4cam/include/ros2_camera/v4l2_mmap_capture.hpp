#ifndef ROS2_CAMERA__V4L2_MMAP_CAPTURE_HPP_
#define ROS2_CAMERA__V4L2_MMAP_CAPTURE_HPP_

#include <rclcpp/rclcpp.hpp>
#include <opencv2/opencv.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace ros2_camera
{

/**
 * V4L2 MMAP(VIDEO_CAPTURE) UYVY 읽기, DQBUF의 v4l2_buffer.timestamp(커널/드라이버, 보통 MONOTONIC)를
 * wall-clock(ROS time 축)으로 변환한 stamp를 돌려준다. OpenCV VideoCapture는 V4L2 buf timestamp에 접근 못 함.
 */
class V4l2MmapCapture
{
public:
  V4l2MmapCapture() = default;
  V4l2MmapCapture(const V4l2MmapCapture&) = delete;
  V4l2MmapCapture& operator=(const V4l2MmapCapture&) = delete;

  V4l2MmapCapture(V4l2MmapCapture&&) = delete;
  V4l2MmapCapture& operator=(V4l2MmapCapture&&) = delete;

  ~V4l2MmapCapture();

  /** UYVX 캡처, 해상·포맷 협상. false면 rclcpp 로그에 사유(한 번) 남기고 open 안 된 상태. */
  bool open(rclcpp::Logger logger, const std::string& device, int width, int height, int buffer_count = 4);
  void close();
  bool isOpen() const { return fd_ >= 0; }

  int width() const { return width_; }
  int height() const { return height_; }

  /**
   * 한 프레임: UYVY → BGR(옵션 scale), use_hardware_timestamp false면 stamp는 0(호출 측에서 now 사용).
   * @return true 성공(비어 있지 않은 bgr, stamp는 use_hw일 때만 유효)
   */
  bool readFrameBgr(
    rclcpp::Logger logger, cv::Mat& bgr_out, rclcpp::Time& stamp_ros, bool use_hardware_timestamp,
    int scale_w, int scale_h);

private:
  int fd_{-1};
  int width_{0};
  int height_{0};
  uint32_t bytesperline_{0};

  struct BufferMmap
  {
    void* start{nullptr};
    size_t length{0};
  };
  std::vector<BufferMmap> bufs_{};
};

}  // namespace ros2_camera

#endif  // ROS2_CAMERA__V4L2_MMAP_CAPTURE_HPP_
