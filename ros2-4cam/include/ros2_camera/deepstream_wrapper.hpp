#ifndef ROS2_CAMERA__DEEPSTREAM_WRAPPER_HPP_
#define ROS2_CAMERA__DEEPSTREAM_WRAPPER_HPP_

#include <gst/gst.h>
#include <gst/video/video.h>
#include <memory>
#include <string>
#include <vector>
#include <functional>

// DeepStream 헤더는 조건부 포함 (DeepStream SDK가 설치되지 않은 경우 대비)
#ifdef DEEPSTREAM_SDK_AVAILABLE
#include <gst/nvdsmeta.h>
#endif
// Message types will be included where needed

namespace ros2_camera
{

struct Detection
{
  float x_min;
  float y_min;
  float x_max;
  float y_max;
  std::string class_label;
  float confidence;
  int32_t class_id;
};

class DeepStreamWrapper
{
public:
  using DetectionCallback = std::function<void(const std::vector<Detection>&)>;

  DeepStreamWrapper();
  ~DeepStreamWrapper();

  bool initialize(const std::string& config_file_path);
  bool createPipeline(const std::string& pipeline_str);
  void setDetectionCallback(DetectionCallback callback);
  bool start();
  void stop();
  bool isRunning() const { return running_; }

  // GStreamer callback
  static GstPadProbeReturn padProbeCallback(GstPad* pad, GstPadProbeInfo* info, gpointer user_data);

private:
  bool parseNvDsMeta(GstBuffer* buffer, std::vector<Detection>& detections);
  void processDetections(const std::vector<Detection>& detections);

  GstElement* pipeline_ = nullptr;
  bool running_ = false;
  DetectionCallback detection_callback_;
  std::string config_file_path_;
};

}  // namespace ros2_camera

#endif  // ROS2_CAMERA__DEEPSTREAM_WRAPPER_HPP_
