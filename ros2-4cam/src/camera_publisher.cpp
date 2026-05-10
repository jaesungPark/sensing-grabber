#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <cv_bridge/cv_bridge.h>
#include <image_transport/image_transport.hpp>
#include <std_msgs/msg/header.hpp>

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
#include <queue>

class CameraPublisher : public rclcpp::Node
{
public:
  CameraPublisher()
    : Node("camera_publisher")
    {
      // 파라미터 선언
      this->declare_parameter<int>("camera_id", 0);
      this->declare_parameter<int>("fps", 30);
      this->declare_parameter<int>("width", 1920);
      this->declare_parameter<int>("height", 1080);  // IMX390 기본 해상도: 1920x1080 (ISX031는 1536)
      this->declare_parameter<std::string>("gstreamer_pipeline", "");

      // 파라미터 가져오기
      camera_id_ = this->get_parameter("camera_id").as_int();
      fps_ = this->get_parameter("fps").as_int();
      width_ = this->get_parameter("width").as_int();
      height_ = this->get_parameter("height").as_int();
      gstreamer_pipeline_ = this->get_parameter("gstreamer_pipeline").as_string();

      // QoS 설정 (BEST_EFFORT로 지연 최소화)
      rclcpp::QoS qos(1);
      qos.best_effort();
      qos.durability_volatile();

      // Image publisher 생성
      image_pub_ = image_transport::create_publisher(this, "/camera/image_raw", qos.get_rmw_qos_profile());

      // GStreamer 초기화
      if (!initGStreamer()) {
        RCLCPP_ERROR(this->get_logger(), "GStreamer 초기화 실패");
        return;
      }

      // 캡처 스레드 시작
      running_ = true;
      capture_thread_ = std::thread(&CameraPublisher::captureThread, this);

      RCLCPP_INFO(this->get_logger(), "Camera publisher 시작됨");
      RCLCPP_INFO(this->get_logger(), "카메라 ID: %d, 설정 해상도: %dx%d, FPS: %d", 
                  camera_id_, width_, height_, fps_);
    }

  ~CameraPublisher()
    {
      running_ = false;
      frame_cv_.notify_all();  // 대기 중인 스레드 깨우기
      if (capture_thread_.joinable()) {
        capture_thread_.join();
      }
      cleanupGStreamer();
    }

private:
  bool initGStreamer()
    {
      // GStreamer 초기화
      gst_init(nullptr, nullptr);

      // 파이프라인 문자열 생성
      std::string pipeline_str;
      if (gstreamer_pipeline_.empty()) {
        // 기본 파이프라인 (Jetson용)
        pipeline_str = 
          "nvarguscamerasrc sensor-id=" + std::to_string(camera_id_) +
          " ! video/x-raw(memory:NVMM),format=NV12,width=" + std::to_string(width_) +
          ",height=" + std::to_string(height_) +
          ",framerate=" + std::to_string(fps_) + "/1" +
          " ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! appsink";
      } else {
        pipeline_str = gstreamer_pipeline_;
      }

      RCLCPP_INFO(this->get_logger(), "GStreamer 파이프라인: %s", pipeline_str.c_str());

      // 파이프라인 생성
      pipeline_ = gst_parse_launch(pipeline_str.c_str(), nullptr);
      if (!pipeline_) {
        RCLCPP_ERROR(this->get_logger(), "파이프라인 생성 실패");
        return false;
      }

      // appsink 찾기
      GstElement* appsink = gst_bin_get_by_name(GST_BIN(pipeline_), "appsink0");
      if (!appsink) {
        // appsink 이름이 다른 경우 시도
        GstIterator* it = gst_bin_iterate_sinks(GST_BIN(pipeline_));
        GValue value = G_VALUE_INIT;
        if (gst_iterator_next(it, &value) == GST_ITERATOR_OK) {
          appsink = GST_ELEMENT(g_value_get_object(&value));
          g_value_unset(&value);
        }
        gst_iterator_free(it);
      }

      if (!appsink) {
        RCLCPP_ERROR(this->get_logger(), "appsink를 찾을 수 없습니다");
        gst_object_unref(pipeline_);
        return false;
      }

      // appsink 설정 (성능 최적화)
      g_object_set(appsink,
                   "emit-signals", TRUE,
                   "max-buffers", 2,        // 버퍼 2개로 증가 (안정성)
                   "drop", TRUE,            // 오래된 프레임 자동 드롭
                   "sync", FALSE,           // 동기화 비활성화로 지연 최소화
                   nullptr);

      // 신호 연결
      g_signal_connect(appsink, "new-sample", G_CALLBACK(onNewSample), this);

      gst_object_unref(appsink);

      // 파이프라인 시작
      GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
      if (ret == GST_STATE_CHANGE_FAILURE) {
        RCLCPP_ERROR(this->get_logger(), "파이프라인 시작 실패");
        gst_object_unref(pipeline_);
        return false;
      }

      return true;
    }

  static GstFlowReturn onNewSample(GstAppSink* appsink, gpointer user_data)
    {
      CameraPublisher* self = static_cast<CameraPublisher*>(user_data);
      
      GstSample* sample = gst_app_sink_pull_sample(appsink);
      if (!sample) {
        return GST_FLOW_ERROR;
      }

      GstBuffer* buffer = gst_sample_get_buffer(sample);
      GstCaps* caps = gst_sample_get_caps(sample);
      if (!caps) {
        gst_sample_unref(sample);
        return GST_FLOW_ERROR;
      }

      GstStructure* structure = gst_caps_get_structure(caps, 0);
      if (!structure) {
        gst_sample_unref(sample);
        return GST_FLOW_ERROR;
      }

      gint width, height;
      if (!gst_structure_get_int(structure, "width", &width) ||
          !gst_structure_get_int(structure, "height", &height)) {
        gst_sample_unref(sample);
        return GST_FLOW_ERROR;
      }

      // 버퍼 맵핑
      GstMapInfo map;
      if (gst_buffer_map(buffer, &map, GST_MAP_READ)) {
        // OpenCV Mat 생성
        size_t expected_size = width * height * 3;
        if (map.size >= expected_size) {
          cv::Mat frame(height, width, CV_8UC3, (void*)map.data);
          cv::Mat frame_copy = frame.clone();

          gst_buffer_unmap(buffer, &map);

          // 프레임 큐에 추가 (조건 변수로 통지)
          {
            std::lock_guard<std::mutex> lock(self->frame_mutex_);
            
            // 큐가 가득 차면 오래된 프레임 제거
            if (self->frame_queue_.size() >= 2) {
              self->frame_queue_.pop();
              self->dropped_frames_++;
            }
            
            self->frame_queue_.push(std::move(frame_copy));
            self->total_frames_++;
          }
          self->frame_cv_.notify_one();  // 대기 중인 스레드 깨우기
          
        } else {
          RCLCPP_WARN_THROTTLE(self->get_logger(), *self->get_clock(), 1000,
                              "버퍼 크기가 예상보다 작습니다: %zu < %zu", map.size, expected_size);
          gst_buffer_unmap(buffer, &map);
        }
      }

      gst_sample_unref(sample);
      return GST_FLOW_OK;
    }

  void captureThread()
    {
      // 초기화 대기
      RCLCPP_INFO(this->get_logger(), "카메라 초기화 대기 중...");
      
      {
        std::unique_lock<std::mutex> lock(frame_mutex_);
        auto timeout = std::chrono::seconds(5);
        
        if (frame_cv_.wait_for(lock, timeout, [this] { 
          return !frame_queue_.empty() || !running_; 
        })) {
          RCLCPP_INFO(this->get_logger(), "카메라 초기화 완료");
        } else {
          RCLCPP_WARN(this->get_logger(), "카메라 초기화 시간 초과");
        }
      }
      
      auto last_stats_time = std::chrono::steady_clock::now();
      
      while (rclcpp::ok() && running_) {
        cv::Mat frame;
        
        // 프레임 대기 (조건 변수 사용)
        {
          std::unique_lock<std::mutex> lock(frame_mutex_);
          
          // 최대 100ms 대기 (FPS의 3배 여유)
          auto timeout = std::chrono::milliseconds(100);
          
          if (frame_cv_.wait_for(lock, timeout, [this] { 
            return !frame_queue_.empty() || !running_; 
          })) {
            if (!frame_queue_.empty()) {
              frame = std::move(frame_queue_.front());
              frame_queue_.pop();
            }
          }
        }

        if (!frame.empty()) {
          publishImage(frame);
        }
        
        // 10초마다 통계 출력
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_stats_time).count();
        if (elapsed >= 10) {  // 10초마다
          std::lock_guard<std::mutex> lock(frame_mutex_);
          int64_t total = total_frames_.load();
          int64_t dropped = dropped_frames_.load();
          int64_t published = published_frames_.load();
          double drop_rate = total > 0 ? (100.0 * dropped / total) : 0.0;
          RCLCPP_INFO(this->get_logger(), 
                     "프레임 통계 - 총: %ld, 발행: %ld, 드롭: %ld (%.1f%%)",
                     total, published, dropped, drop_rate);
          last_stats_time = now;
        }
      }
    }

  void publishImage(const cv::Mat& frame)
    {
      try {
        // 첫 프레임에서 실제 크기 로그
        static bool first_frame = true;
        if (first_frame) {
          RCLCPP_INFO(this->get_logger(), "실제 프레임 크기: %dx%d", 
                     frame.cols, frame.rows);
          first_frame = false;
        }
        
        // cv_bridge를 사용하여 ROS 메시지로 변환
        std_msgs::msg::Header header;
        header.stamp = this->now();
        header.frame_id = "camera_frame";

        sensor_msgs::msg::Image::SharedPtr img_msg = 
          cv_bridge::CvImage(header, "bgr8", frame).toImageMsg();

        // Publish
        image_pub_.publish(img_msg);
        published_frames_++;
        
      } catch (cv_bridge::Exception& e) {
        RCLCPP_ERROR(this->get_logger(), "cv_bridge 예외: %s", e.what());
      }
    }

  void cleanupGStreamer()
    {
      if (pipeline_) {
        gst_element_set_state(pipeline_, GST_STATE_NULL);
        gst_object_unref(pipeline_);
        pipeline_ = nullptr;
      }
    }

  // 파라미터
  int camera_id_;
  int fps_;
  int width_;
  int height_;
  std::string gstreamer_pipeline_;

  // GStreamer
  GstElement* pipeline_ = nullptr;

  // ROS2
  image_transport::Publisher image_pub_;

  // 스레드 및 동기화
  std::thread capture_thread_;
  std::atomic<bool> running_{false};
  std::mutex frame_mutex_;
  std::condition_variable frame_cv_;  // 조건 변수 추가
  std::queue<cv::Mat> frame_queue_;   // 큐로 변경
  
  // 통계
  std::atomic<int64_t> total_frames_{0};
  std::atomic<int64_t> dropped_frames_{0};
  std::atomic<int64_t> published_frames_{0};
};

int main(int argc, char** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<CameraPublisher>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
