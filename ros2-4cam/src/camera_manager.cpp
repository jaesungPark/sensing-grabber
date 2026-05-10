#include "ros2_camera/camera_manager.hpp"
#include "ros2_camera/v4l2_mmap_capture.hpp"
#include <functional>
#include <mutex>
#include <fstream>
#include <cstdlib>
#include <gst/video/video.h>

namespace ros2_camera
{

CameraManager::CameraManager(rclcpp::Node::SharedPtr parent_node, const CameraConfig& config)
: config_(config),
  parent_node_(parent_node)
{
  // x86 + ISX031(CCG3): 파라미터와 무관하게 OpenCV 캡처 강제 (v4l2src 검은 화면/버퍼 오류 방지)
  static bool is_jetson = []() {
    if (std::getenv("JETSON_MODEL") != nullptr) return true;
    std::ifstream f("/etc/nv_tegra_release");
    return f.good();
  }();
  if (!is_jetson && config_.camera_type == "ISX031") {
    config_.use_opencv_capture = true;
  }

  // QoS 설정 (BEST_EFFORT로 지연 최소화)
  rclcpp::QoS qos(1);
  qos.best_effort();
  qos.durability_volatile();

  // Image publisher 생성 (네임스페이스 기반)
  std::string topic_name = "/" + config.namespace_ + "/image_raw";
  image_pub_ = image_transport::create_publisher(parent_node.get(), topic_name, qos.get_rmw_qos_profile());

  if (config_.publish_camera_info) {
    camera_info_pub_ = parent_node->create_publisher<sensor_msgs::msg::CameraInfo>(
      "/" + config_.namespace_ + "/camera_info", 1);
  }

  start_capture_srv_ = parent_node->create_service<std_srvs::srv::Empty>(
    "/" + config_.namespace_ + "/start_capture",
    std::bind(&CameraManager::onStartCapture, this, std::placeholders::_1, std::placeholders::_2));
  stop_capture_srv_ = parent_node->create_service<std_srvs::srv::Empty>(
    "/" + config_.namespace_ + "/stop_capture",
    std::bind(&CameraManager::onStopCapture, this, std::placeholders::_1, std::placeholders::_2));

  running_ = true;

  if (config_.use_opencv_capture) {
    // OpenCV(V4L2) 캡처: CCG3 등 v4l2src 버퍼 미지원 시 검은 화면 방지
    RCLCPP_INFO(parent_node_->get_logger(), "Camera %d: OpenCV 캡처 사용 (use_opencv_capture)", config_.id);
    opencv_capture_thread_ = std::thread(&CameraManager::opencvCaptureLoop, this);
  } else {
    if (!initGStreamer()) {
      RCLCPP_ERROR(parent_node_->get_logger(), "GStreamer 초기화 실패 (Camera %d)", config_.id);
      running_ = false;
      return;
    }
  }

  // 발행 스레드 시작 (frame_queue_에서 꺼내 publish)
  capture_thread_ = std::thread(&CameraManager::captureThread, this);

  RCLCPP_INFO(parent_node_->get_logger(), "Camera %d publisher 시작됨", config_.id);
  RCLCPP_INFO(parent_node_->get_logger(), "카메라 ID: %d, 장치: %s, 해상도: %dx%d, FPS: %d, 타입: %s",
              config_.id, config_.device.c_str(), config_.width, config_.height,
              config_.fps, config_.camera_type.c_str());
  if (config_.profile_pipeline_timings) {
    RCLCPP_WARN(parent_node_->get_logger(),
                "Camera %d: profile_pipeline_timings=on (10초마다 cap/read·처리·publish 평균 μs 로그, 약간의 오버헤드)",
                config_.id);
  }
  if (config_.use_v4l2_buffer_timestamp) {
    RCLCPP_INFO(parent_node_->get_logger(),
                "Camera %d: use_v4l2_buffer_timestamp=on (OpenCV 경로: V4L2 MMAP·DQBUF timestamp -> header.stamp)", config_.id);
  } else if (config_.use_hardware_timestamp) {
    RCLCPP_INFO(parent_node_->get_logger(),
                "Camera %d: use_v4l2 off: header.stamp = cap.read/GST 직후 ROS now() (V4L2 buf.ts 미사용)", config_.id);
  }
}

CameraManager::~CameraManager()
{
  running_ = false;
  frame_cv_.notify_all();
  if (capture_thread_.joinable()) {
    capture_thread_.join();
  }
  if (opencv_capture_thread_.joinable()) {
    opencv_capture_thread_.join();
  }
  cleanupGStreamer();
}

std::string CameraManager::buildDefaultPipeline() const
{
  // 플랫폼 감지: Jetson은 JETSON_MODEL 또는 /etc/nv_tegra_release 존재
  static bool isJetson = []() {
    if (std::getenv("JETSON_MODEL") != nullptr) {
      return true;
    }
    std::ifstream f("/etc/nv_tegra_release");
    return f.good();
  }();

  if (isJetson) {
    RCLCPP_INFO_ONCE(parent_node_->get_logger(), "GStreamer: Jetson 파이프라인 사용 (nvvidconv)");
  } else {
    RCLCPP_INFO_ONCE(parent_node_->get_logger(), "GStreamer: x86 파이프라인 사용 (videoconvert)");
  }

  // ISX031 센싱 카메라용 기본 파이프라인 (GMSL2)
  if (config_.camera_type == "ISX031") {
    if (isJetson) {
      // Jetson: nvvidconv로 GPU 변환/리사이즈
      std::string nvvidconv_caps = "video/x-raw,format=BGRx";
      if (config_.scale_width > 0 && config_.scale_height > 0) {
        nvvidconv_caps += ",width=" + std::to_string(config_.scale_width) +
                          ",height=" + std::to_string(config_.scale_height);
      }
      return "v4l2src device=" + config_.device +
             " ! queue" +
             " ! video/x-raw,format=UYVY,width=" + std::to_string(config_.width) +
             ",height=" + std::to_string(config_.height) +
             ",framerate=" + std::to_string(config_.fps) + "/1" +
             " ! nvvidconv ! " + nvvidconv_caps +
             " ! videoconvert ! video/x-raw,format=BGR ! appsink name=appsink0";
    } else {
      // x86: videoconvert만 사용 (scale 시 videoscale)
      // io-mode=1(RW): Coax CCG3 드라이버가 buffer size를 제안하지 않을 때 할당 협상 회피
      std::string pipe = "v4l2src device=" + config_.device + " io-mode=1" +
                         " ! queue" +
                         " ! video/x-raw,format=UYVY,width=" + std::to_string(config_.width) +
                         ",height=" + std::to_string(config_.height) +
                         ",framerate=" + std::to_string(config_.fps) + "/1" +
                         " ! videoconvert ! video/x-raw,format=BGR";
      if (config_.scale_width > 0 && config_.scale_height > 0) {
        pipe += " ! videoscale ! video/x-raw,width=" + std::to_string(config_.scale_width) +
                ",height=" + std::to_string(config_.scale_height);
      }
      pipe += " ! appsink name=appsink0";
      return pipe;
    }
  }

  // 그 외 카메라 타입
  if (isJetson) {
    // Jetson Argus 카메라 파이프라인
    return "nvarguscamerasrc sensor-id=" + std::to_string(config_.id) +
           " ! video/x-raw(memory:NVMM),format=NV12,width=" + std::to_string(config_.width) +
           ",height=" + std::to_string(config_.height) +
           ",framerate=" + std::to_string(config_.fps) + "/1" +
           " ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! appsink name=appsink0";
  } else {
    // x86 폴백: V4L2 동일 파이프라인, io-mode=1(RW)로 할당 협상 회피
    std::string pipe = "v4l2src device=" + config_.device + " io-mode=1" +
                       " ! queue" +
                       " ! video/x-raw,format=UYVY,width=" + std::to_string(config_.width) +
                       ",height=" + std::to_string(config_.height) +
                       ",framerate=" + std::to_string(config_.fps) + "/1" +
                       " ! videoconvert ! video/x-raw,format=BGR";
    if (config_.scale_width > 0 && config_.scale_height > 0) {
      pipe += " ! videoscale ! video/x-raw,width=" + std::to_string(config_.scale_width) +
              ",height=" + std::to_string(config_.scale_height);
    }
    pipe += " ! appsink name=appsink0";
    return pipe;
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
  const auto prof_t0 = std::chrono::steady_clock::now();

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
    // row stride: Meta 또는 caps에서 읽기 (io-mode=1 등에서 패딩 있으면 검은 화면 방지)
    size_t row_stride = static_cast<size_t>(width) * 3;
    GstVideoMeta* video_meta = gst_buffer_get_video_meta(buffer);
    if (video_meta && video_meta->n_planes > 0) {
      row_stride = video_meta->stride[0];
    } else {
      GstVideoInfo vinfo;
      gst_video_info_init(&vinfo);
      if (gst_video_info_from_caps(&vinfo, caps) && vinfo.stride[0] > 0) {
        row_stride = static_cast<size_t>(vinfo.stride[0]);
      }
    }
    if (row_stride < static_cast<size_t>(width) * 3) {
      row_stride = static_cast<size_t>(width) * 3;
    }
    size_t expected_size = row_stride * static_cast<size_t>(height);
    if (map.size >= expected_size) {
      // stride 반영하여 Mat 생성 (stride 없으면 검은 화면/깨짐 가능)
      cv::Mat frame(height, width, CV_8UC3, (void*)map.data, static_cast<size_t>(row_stride));
      // 연속 메모리로 복사 후 발행 (cv_bridge/ROS는 연속 데이터 기대)
      cv::Mat frame_copy = frame.clone();
      const rclcpp::Time capture_stamp = self->config_.use_hardware_timestamp
        ? self->parent_node_->get_clock()->now()
        : rclcpp::Time();

      {
        std::lock_guard<std::mutex> lock(self->frame_mutex_);
        if (!self->frame_queue_.empty()) {
          self->frame_queue_.pop();
          self->dropped_frames_++;
        }
        gst_buffer_unmap(buffer, &map);
        ImageSlot slot;
        slot.mat = std::move(frame_copy);
        slot.use_capture_stamp = self->config_.use_hardware_timestamp;
        slot.stamp_ros = capture_stamp;
        self->frame_queue_.push(std::move(slot));
        self->total_frames_++;
      }
      self->frame_cv_.notify_one();

      if (self->config_.profile_pipeline_timings) {
        const uint64_t ns = static_cast<uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - prof_t0).count());
        std::lock_guard<std::mutex> plk(self->prof_mutex_);
        self->prof_gst_cb_ns_sum_ += ns;
        self->prof_capture_samples_++;
      }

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

void CameraManager::opencvCaptureLoop()
{
  if (config_.use_v4l2_buffer_timestamp) {
    v4l2MmapCaptureLoop();
    return;
  }
  opencvReadLoop();
}

void CameraManager::v4l2MmapCaptureLoop()
{
  V4l2MmapCapture v4l2;
  if (!v4l2.open(parent_node_->get_logger(), config_.device, config_.width, config_.height, 4)) {
    RCLCPP_WARN(
      parent_node_->get_logger(),
      "Camera %d: V4L2 MMAP open 실패 — OpenCV VideoCapture로 폴백 (buf.timestamp 기반 header.stamp 사용 불가)", config_.id);
    opencvReadLoop();
    return;
  }

  const int out_w = config_.scale_width > 0 ? config_.scale_width : v4l2.width();
  const int out_h = config_.scale_height > 0 ? config_.scale_height : v4l2.height();
  RCLCPP_INFO(
    parent_node_->get_logger(), "카메라 %d V4L2 MMAP 캡처: %dx%d -> %dx%d", config_.id, v4l2.width(), v4l2.height(), out_w,
    out_h);

  while (rclcpp::ok() && running_) {
    cv::Mat frame;
    rclcpp::Time stamp;
    const auto t_read0 = std::chrono::steady_clock::now();
    if (!v4l2.readFrameBgr(
          parent_node_->get_logger(), frame, stamp, config_.use_hardware_timestamp, config_.scale_width, config_.scale_height) ||
        frame.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      continue;
    }
    const auto t_read1 = std::chrono::steady_clock::now();

    if (config_.profile_pipeline_timings) {
      const uint64_t read_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(t_read1 - t_read0).count());
      const uint64_t proc_ns = 0;
      std::lock_guard<std::mutex> plk(prof_mutex_);
      prof_read_ns_sum_ += read_ns;
      prof_process_ns_sum_ += proc_ns;
      prof_capture_samples_++;
    }
    {
      std::lock_guard<std::mutex> lock(frame_mutex_);
      if (frame_queue_.size() >= 2) {
        frame_queue_.pop();
        dropped_frames_++;
      }
      ImageSlot slot;
      slot.mat = std::move(frame);
      slot.use_capture_stamp = config_.use_hardware_timestamp;
      slot.stamp_ros = stamp;
      frame_queue_.push(std::move(slot));
      total_frames_++;
    }
    frame_cv_.notify_one();
  }
}

void CameraManager::opencvReadLoop()
{
  cv::VideoCapture cap(config_.device, cv::CAP_V4L2);
  if (!cap.isOpened()) {
    RCLCPP_ERROR(parent_node_->get_logger(), "OpenCV 카메라 열기 실패 (Camera %d): %s", config_.id, config_.device.c_str());
    return;
  }
  cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('U', 'Y', 'V', 'Y'));
  cap.set(cv::CAP_PROP_FRAME_WIDTH, static_cast<double>(config_.width));
  cap.set(cv::CAP_PROP_FRAME_HEIGHT, static_cast<double>(config_.height));
  cap.set(cv::CAP_PROP_FPS, static_cast<double>(config_.fps));

  int out_w = config_.scale_width > 0 ? config_.scale_width : config_.width;
  int out_h = config_.scale_height > 0 ? config_.scale_height : config_.height;

  RCLCPP_INFO(parent_node_->get_logger(), "카메라 %d OpenCV 캡처 시작: %dx%d -> %dx%d", config_.id, config_.width, config_.height, out_w, out_h);

  while (rclcpp::ok() && running_) {
    cv::Mat frame;
    const auto t_read0 = std::chrono::steady_clock::now();
    if (!cap.read(frame) || frame.empty()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      continue;
    }
    const auto t_read1 = std::chrono::steady_clock::now();
    const rclcpp::Time stamp_after_read =
      config_.use_hardware_timestamp ? parent_node_->get_clock()->now() : rclcpp::Time();
    if (frame.channels() == 2) {
      cv::cvtColor(frame, frame, cv::COLOR_YUV2BGR_UYVY);
    } else if (frame.channels() != 3) {
      continue;
    }
    if (config_.scale_width > 0 && config_.scale_height > 0) {
      cv::Mat resized;
      cv::resize(frame, resized, cv::Size(out_w, out_h));
      frame = std::move(resized);
    }
    const auto t_proc1 = std::chrono::steady_clock::now();
    if (config_.profile_pipeline_timings) {
      const uint64_t read_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(t_read1 - t_read0).count());
      const uint64_t proc_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(t_proc1 - t_read1).count());
      std::lock_guard<std::mutex> plk(prof_mutex_);
      prof_read_ns_sum_ += read_ns;
      prof_process_ns_sum_ += proc_ns;
      prof_capture_samples_++;
    }
    {
      std::lock_guard<std::mutex> lock(frame_mutex_);
      if (frame_queue_.size() >= 2) {
        frame_queue_.pop();
        dropped_frames_++;
      }
      ImageSlot slot;
      slot.mat = std::move(frame);
      slot.use_capture_stamp = config_.use_hardware_timestamp;
      slot.stamp_ros = stamp_after_read;
      frame_queue_.push(std::move(slot));
      total_frames_++;
    }
    frame_cv_.notify_one();
  }
  cap.release();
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
    ImageSlot slot;

    // 프레임 대기
    {
      std::unique_lock<std::mutex> lock(frame_mutex_);

      auto timeout = std::chrono::milliseconds(100);

      if (frame_cv_.wait_for(lock, timeout, [this] {
        return !frame_queue_.empty() || !running_;
      })) {
        if (!frame_queue_.empty()) {
          slot = std::move(frame_queue_.front());
          frame_queue_.pop();
        }
      }
    }

    if (!slot.mat.empty() && capturing_enabled_) {
      publishImage(slot.mat, slot.use_capture_stamp, slot.stamp_ros);
    }

    // 10초마다 통계 출력
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_stats_time).count();
    if (elapsed >= 10) {
      int64_t total = 0;
      int64_t dropped = 0;
      int64_t published = 0;
      {
        std::lock_guard<std::mutex> lock(frame_mutex_);
        total = total_frames_.load();
        dropped = dropped_frames_.load();
        published = published_frames_.load();
      }
      double drop_rate = total > 0 ? (100.0 * dropped / total) : 0.0;
      RCLCPP_INFO(parent_node_->get_logger(),
                 "카메라 %d 통계 - 총: %ld, 발행: %ld, 드롭: %ld (%.1f%%)",
                 config_.id, total, published, dropped, drop_rate);

      if (config_.profile_pipeline_timings) {
        uint64_t cap_s = 0;
        uint64_t pub_s = 0;
        uint64_t rs = 0;
        uint64_t ps = 0;
        uint64_t gs = 0;
        uint64_t pbs = 0;
        {
          std::lock_guard<std::mutex> plk(prof_mutex_);
          cap_s = prof_capture_samples_;
          pub_s = prof_publish_samples_;
          rs = prof_read_ns_sum_;
          ps = prof_process_ns_sum_;
          gs = prof_gst_cb_ns_sum_;
          pbs = prof_publish_ns_sum_;
          prof_capture_samples_ = 0;
          prof_publish_samples_ = 0;
          prof_read_ns_sum_ = 0;
          prof_process_ns_sum_ = 0;
          prof_gst_cb_ns_sum_ = 0;
          prof_publish_ns_sum_ = 0;
        }
        if (cap_s > 0 || pub_s > 0) {
          const double cap_d = static_cast<double>(cap_s > 0 ? cap_s : 1);
          const double pub_d = static_cast<double>(pub_s > 0 ? pub_s : 1);
          const double read_us = cap_s > 0 ? static_cast<double>(rs) / cap_d / 1000.0 : 0.0;
          const double proc_us = cap_s > 0 ? static_cast<double>(ps) / cap_d / 1000.0 : 0.0;
          const double gst_us = cap_s > 0 ? static_cast<double>(gs) / cap_d / 1000.0 : 0.0;
          const double pub_us = pub_s > 0 ? static_cast<double>(pbs) / pub_d / 1000.0 : 0.0;
          RCLCPP_INFO(parent_node_->get_logger(),
                      "카메라 %d 프로파일(10s): OpenCV read_avg=%.1f μs proc(cvt+resize)_avg=%.1f μs | "
                      "GStreamer cb_avg=%.1f μs | publish_avg=%.1f μs (샘플 cap=%lu pub=%lu)",
                      config_.id, read_us, proc_us, gst_us, pub_us,
                      static_cast<unsigned long>(cap_s), static_cast<unsigned long>(pub_s));
        }
      }
      last_stats_time = now;
    }
  }
}

void CameraManager::onStartCapture(
  const std::shared_ptr<std_srvs::srv::Empty::Request>,
  std::shared_ptr<std_srvs::srv::Empty::Response>)
{
  capturing_enabled_ = true;
  RCLCPP_INFO(parent_node_->get_logger(), "Camera %d: start_capture", config_.id);
}

void CameraManager::onStopCapture(
  const std::shared_ptr<std_srvs::srv::Empty::Request>,
  std::shared_ptr<std_srvs::srv::Empty::Response>)
{
  capturing_enabled_ = false;
  RCLCPP_INFO(parent_node_->get_logger(), "Camera %d: stop_capture", config_.id);
}

void CameraManager::publishImage(
  const cv::Mat& frame, bool use_capture_stamp, const rclcpp::Time& stamp_ros)
{
  try {
    if (!first_frame_logged_) {
      RCLCPP_INFO(parent_node_->get_logger(), "카메라 %d 실제 프레임 크기: %dx%d",
                 config_.id, frame.cols, frame.rows);
      first_frame_logged_ = true;
    }

    std_msgs::msg::Header header;
    header.frame_id = "camera" + std::to_string(config_.id) + "_frame";
    // use_capture_stamp: GStreamer/ OpenCV-now, 또는 V4L2 MMAP·DQBUF timestamp( wall-clock 변환 ) 사용
    header.stamp = use_capture_stamp ? stamp_ros : parent_node_->now();

    const auto t_pub0 = std::chrono::steady_clock::now();
    sensor_msgs::msg::Image::SharedPtr img_msg =
      cv_bridge::CvImage(header, "bgr8", frame).toImageMsg();

    image_pub_.publish(img_msg);

    if (camera_info_pub_) {
      sensor_msgs::msg::CameraInfo ci;
      ci.header = header;
      ci.width = static_cast<uint32_t>(frame.cols);
      ci.height = static_cast<uint32_t>(frame.rows);
      ci.distortion_model = "plumb_bob";
      ci.d.resize(5, 0.0);
      ci.k[0] = static_cast<double>(frame.cols);
      ci.k[2] = static_cast<double>(frame.cols) / 2.0;
      ci.k[4] = static_cast<double>(frame.rows);
      ci.k[5] = static_cast<double>(frame.rows) / 2.0;
      ci.k[8] = 1.0;
      ci.r[0] = ci.r[4] = ci.r[8] = 1.0;
      ci.p[0] = ci.k[0];
      ci.p[2] = ci.k[2];
      ci.p[5] = ci.k[4];
      ci.p[6] = ci.k[5];
      ci.p[10] = 1.0;
      camera_info_pub_->publish(ci);
    }

    published_frames_++;

    if (config_.profile_pipeline_timings) {
      const uint64_t pub_ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now() - t_pub0).count());
      std::lock_guard<std::mutex> plk(prof_mutex_);
      prof_publish_ns_sum_ += pub_ns;
      prof_publish_samples_++;
    }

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
