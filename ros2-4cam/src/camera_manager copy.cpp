#include "ros2_camera/camera_manager.hpp"
#include <mutex>

namespace ros2_camera
{

CameraManager::CameraManager(rclcpp::Node::SharedPtr parent_node, const CameraConfig& config)
: config_(config),
  parent_node_(parent_node)
{
  // QoS 설정 (BEST_EFFORT로 지연 최소화)
  rclcpp::QoS qos(1);
  qos.best_effort();
  qos.durability_volatile();

  // Image publisher 생성 (네임스페이스 기반)
  std::string topic_name = "/" + config.namespace_ + "/image_raw";
  image_pub_ = image_transport::create_publisher(parent_node.get(), topic_name, qos.get_rmw_qos_profile());

  // GStreamer 초기화
  if (!initGStreamer()) {
    RCLCPP_ERROR(parent_node_->get_logger(), "GStreamer 초기화 실패 (Camera %d)", config_.id);
    return;
  }

  // 캡처 스레드 시작
  running_ = true;
  capture_thread_ = std::thread(&CameraManager::captureThread, this);

  RCLCPP_INFO(parent_node_->get_logger(), "Camera %d publisher 시작됨", config_.id);
  RCLCPP_INFO(parent_node_->get_logger(), "카메라 ID: %d, 장치: %s, 해상도: %dx%d, FPS: %d, 타입: %s",
              config_.id, config_.device.c_str(), config_.width, config_.height,
              config_.fps, config_.camera_type.c_str());
}

CameraManager::~CameraManager()
{
  running_ = false;
  frame_cv_.notify_all();
  if (capture_thread_.joinable()) {
    capture_thread_.join();
  }
  cleanupGStreamer();
}

std::string CameraManager::buildDefaultPipeline() const
{
  // ISX031 센싱 카메라용 기본 파이프라인 (GMSL2) - 검증된 파이프라인
  if (config_.camera_type == "ISX031") {
    // 검증된 GPU 가속 파이프라인 (문서 기준)
    // UYVY -> BGRx (GPU) -> BGR (CPU)
    return "v4l2src device=" + config_.device +
           " ! video/x-raw,format=UYVY,width=" + std::to_string(config_.width) +
           ",height=" + std::to_string(config_.height) +
           ",framerate=" + std::to_string(config_.fps) + "/1" +
           " ! nvvidconv ! video/x-raw,format=BGRx" +
           " ! videoconvert ! video/x-raw,format=BGR ! appsink name=appsink0";
  } else {
    // 기본 Jetson Argus 카메라 파이프라인
    return "nvarguscamerasrc sensor-id=" + std::to_string(config_.id) +
           " ! video/x-raw(memory:NVMM),format=NV12,width=" + std::to_string(config_.width) +
           ",height=" + std::to_string(config_.height) +
           ",framerate=" + std::to_string(config_.fps) + "/1" +
           " ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! appsink name=appsink0";
  }
}

bool CameraManager::initGStreamer()
{
  // GStreamer 초기화 (한 번만)
  static std::once_flag gst_init_flag;
  std::call_once(gst_init_flag, []() {
    gst_init(nullptr, nullptr);
  });

  // 파이프라인 문자열 생성
  std::string pipeline_str;
  if (config_.gstreamer_pipeline.empty()) {
    pipeline_str = buildDefaultPipeline();
  } else {
    pipeline_str = config_.gstreamer_pipeline;
  }

  RCLCPP_INFO(parent_node_->get_logger(), "GStreamer 파이프라인 (Camera %d): %s", config_.id, pipeline_str.c_str());

  // 파이프라인 생성
  pipeline_ = gst_parse_launch(pipeline_str.c_str(), nullptr);
  if (!pipeline_) {
    RCLCPP_ERROR(parent_node_->get_logger(), "파이프라인 생성 실패 (Camera %d)", config_.id);
    return false;
  }

  // appsink 찾기
  GstElement* appsink = nullptr;
  
  // 먼저 이름으로 찾기 시도
  appsink = gst_bin_get_by_name(GST_BIN(pipeline_), "appsink0");
  
  if (!appsink) {
    // appsink 이름이 다른 경우 iterator로 찾기
    GstIterator* it = gst_bin_iterate_sinks(GST_BIN(pipeline_));
    GValue value = G_VALUE_INIT;
    GstIteratorResult result = gst_iterator_next(it, &value);
    
    if (result == GST_ITERATOR_OK) {
      GstElement* element = GST_ELEMENT(g_value_get_object(&value));
      if (element && GST_IS_ELEMENT(element)) {
        // 참조 카운트 증가 (gst_bin_get_by_name과 동일하게)
        appsink = GST_ELEMENT(gst_object_ref(element));
      }
      g_value_unset(&value);
    }
    gst_iterator_free(it);
  }

  if (!appsink || !GST_IS_ELEMENT(appsink)) {
    RCLCPP_ERROR(parent_node_->get_logger(), "appsink를 찾을 수 없습니다 (Camera %d)", config_.id);
    if (pipeline_) {
      gst_element_set_state(pipeline_, GST_STATE_NULL);
      gst_object_unref(pipeline_);
      pipeline_ = nullptr;
    }
    return false;
  }

  // appsink 설정 (성능 최적화)
  g_object_set(appsink,
               "emit-signals", TRUE,
               "max-buffers", 2,
               "drop", TRUE,
               "sync", FALSE,
               nullptr);

  // 신호 연결
  g_signal_connect(appsink, "new-sample", G_CALLBACK(onNewSample), this);

  // appsink 참조 해제
  gst_object_unref(appsink);
  appsink = nullptr;

  // 파이프라인 시작
  GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
  
  // 파이프라인 상태 변경 대기 (비동기인 경우)
  if (ret == GST_STATE_CHANGE_ASYNC) {
    GstState state;
    GstState pending;
    ret = gst_element_get_state(pipeline_, &state, &pending, GST_CLOCK_TIME_NONE);
  }
  
  if (ret == GST_STATE_CHANGE_FAILURE) {
    RCLCPP_ERROR(parent_node_->get_logger(), "파이프라인 시작 실패 (Camera %d)", config_.id);
    // GStreamer 오류 메시지 출력
    GstBus* bus = gst_element_get_bus(pipeline_);
    if (bus) {
      GstMessage* msg = gst_bus_poll(bus, GST_MESSAGE_ERROR, 0);
      if (msg) {
        GError* err = nullptr;
        gchar* debug = nullptr;
        gst_message_parse_error(msg, &err, &debug);
        if (err) {
          RCLCPP_ERROR(parent_node_->get_logger(), "GStreamer 오류 (Camera %d): %s", config_.id, err->message);
          if (debug) {
            RCLCPP_ERROR(parent_node_->get_logger(), "디버그 정보: %s", debug);
          }
          g_error_free(err);
          g_free(debug);
        }
        gst_message_unref(msg);
      }
      gst_object_unref(bus);
    }
    if (pipeline_) {
      gst_element_set_state(pipeline_, GST_STATE_NULL);
      gst_object_unref(pipeline_);
      pipeline_ = nullptr;
    }
    return false;
  }

  return true;
}

GstFlowReturn CameraManager::onNewSample(GstAppSink* appsink, gpointer user_data)
{
  CameraManager* self = static_cast<CameraManager*>(user_data);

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

  // 버퍼 맵핑 (zero-copy 최적화)
  GstMapInfo map;
  if (gst_buffer_map(buffer, &map, GST_MAP_READ)) {
    // OpenCV Mat 생성 (메모리 복사 최소화)
    size_t expected_size = width * height * 3;
    if (map.size >= expected_size) {
      // 직접 메모리 참조 (복사 없음)
      cv::Mat frame(height, width, CV_8UC3, (void*)map.data);
      
      // 큐에 추가하기 전에만 복사 (필요시에만)
      cv::Mat frame_copy;
      {
        std::lock_guard<std::mutex> lock(self->frame_mutex_);
        
        // 큐가 비어있으면 복사, 가득 차면 스킵
        if (self->frame_queue_.empty()) {
          frame_copy = frame.clone();
        } else {
          // 큐가 있으면 오래된 프레임 제거하고 새 프레임 추가
          self->frame_queue_.pop();
          self->dropped_frames_++;
          frame_copy = frame.clone();
        }
        
        gst_buffer_unmap(buffer, &map);
        
        self->frame_queue_.push(std::move(frame_copy));
        self->total_frames_++;
      }
      self->frame_cv_.notify_one();

    } else {
      RCLCPP_WARN_THROTTLE(self->parent_node_->get_logger(), *self->parent_node_->get_clock(), 1000,
                          "버퍼 크기가 예상보다 작습니다: %zu < %zu (Camera %d)",
                          map.size, expected_size, self->config_.id);
      gst_buffer_unmap(buffer, &map);
    }
  }

  gst_sample_unref(sample);
  return GST_FLOW_OK;
}

void CameraManager::captureThread()
{
  // 초기화 대기
  RCLCPP_INFO(parent_node_->get_logger(), "카메라 %d 초기화 대기 중...", config_.id);

  {
    std::unique_lock<std::mutex> lock(frame_mutex_);
    auto timeout = std::chrono::seconds(5);

    if (frame_cv_.wait_for(lock, timeout, [this] {
      return !frame_queue_.empty() || !running_;
    })) {
      RCLCPP_INFO(parent_node_->get_logger(), "카메라 %d 초기화 완료", config_.id);
    } else {
      RCLCPP_WARN(parent_node_->get_logger(), "카메라 %d 초기화 시간 초과", config_.id);
    }
  }

  auto last_stats_time = std::chrono::steady_clock::now();

  while (rclcpp::ok() && running_) {
    cv::Mat frame;

    // 프레임 대기
    {
      std::unique_lock<std::mutex> lock(frame_mutex_);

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
    if (elapsed >= 10) {
      std::lock_guard<std::mutex> lock(frame_mutex_);
      int64_t total = total_frames_.load();
      int64_t dropped = dropped_frames_.load();
      int64_t published = published_frames_.load();
      double drop_rate = total > 0 ? (100.0 * dropped / total) : 0.0;
      RCLCPP_INFO(parent_node_->get_logger(),
                 "카메라 %d 통계 - 총: %ld, 발행: %ld, 드롭: %ld (%.1f%%)",
                 config_.id, total, published, dropped, drop_rate);
      last_stats_time = now;
    }
  }
}

void CameraManager::publishImage(const cv::Mat& frame)
{
  try {
    // 첫 프레임에서 실제 크기 로그
    static bool first_frame = true;
    if (first_frame) {
      RCLCPP_INFO(parent_node_->get_logger(), "카메라 %d 실제 프레임 크기: %dx%d",
                 config_.id, frame.cols, frame.rows);
      first_frame = false;
    }

    // cv_bridge를 사용하여 ROS 메시지로 변환
    std_msgs::msg::Header header;
    header.stamp = parent_node_->now();
    header.frame_id = "camera" + std::to_string(config_.id) + "_frame";

    sensor_msgs::msg::Image::SharedPtr img_msg =
      cv_bridge::CvImage(header, "bgr8", frame).toImageMsg();

    // Publish
    image_pub_.publish(img_msg);
    published_frames_++;

  } catch (cv_bridge::Exception& e) {
    RCLCPP_ERROR(parent_node_->get_logger(), "cv_bridge 예외 (Camera %d): %s", config_.id, e.what());
  }
}

void CameraManager::cleanupGStreamer()
{
  if (pipeline_ && GST_IS_ELEMENT(pipeline_)) {
    // 파이프라인 정지
    GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_NULL);
    if (ret == GST_STATE_CHANGE_ASYNC) {
      // 비동기 상태 변경 대기
      gst_element_get_state(pipeline_, nullptr, nullptr, GST_CLOCK_TIME_NONE);
    }
    
    // 참조 해제
    gst_object_unref(pipeline_);
    pipeline_ = nullptr;
  }
}

}  // namespace ros2_camera
