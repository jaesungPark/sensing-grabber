#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <sensor_msgs/msg/nav_sat_fix.hpp>
#include <sensor_msgs/msg/nav_sat_status.hpp>
#include "ros2_camera/msg/sync_status.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

using ros2_camera::msg::SyncStatus;

class FusionSyncMonitorNode : public rclcpp::Node
{
public:
  FusionSyncMonitorNode()
  : Node("fusion_sync_monitor_node")
  {
    declare_parameter<double>("update_rate", 1.0);
    declare_parameter<std::string>("output_topic", "/fusion/sync_status");
    declare_parameter<std::string>("camera_topic", "/camera0/image_raw");
    declare_parameter<std::string>("lidar_topic", "/rslidar_points");
    declare_parameter<std::string>("gps_topic", "/gps/fix");
    declare_parameter<double>("baseline_delta_ms", 3.117);
    declare_parameter<double>("baseline_tol_ms", 10.0);
    declare_parameter<double>("expected_cam_hz", 10.0);
    declare_parameter<double>("expected_lidar_hz", 10.0);
    declare_parameter<double>("min_cam_hz", 8.0);
    declare_parameter<double>("min_lidar_hz", 8.0);
    declare_parameter<double>("min_gps_hz", 0.5);
    declare_parameter<double>("stale_timeout_sec", 2.0);
    declare_parameter<bool>("check_gps", true);
    // Δt only: add to camera header.stamp (Hz uses message arrival on camera_topic).
    declare_parameter<double>("camera_stamp_offset_sec", 0.0);

    update_rate_ = get_parameter("update_rate").as_double();
    baseline_delta_ms_ = get_parameter("baseline_delta_ms").as_double();
    baseline_tol_ms_ = get_parameter("baseline_tol_ms").as_double();
    expected_cam_hz_ = get_parameter("expected_cam_hz").as_double();
    expected_lidar_hz_ = get_parameter("expected_lidar_hz").as_double();
    min_cam_hz_ = get_parameter("min_cam_hz").as_double();
    min_lidar_hz_ = get_parameter("min_lidar_hz").as_double();
    min_gps_hz_ = get_parameter("min_gps_hz").as_double();
    stale_timeout_sec_ = get_parameter("stale_timeout_sec").as_double();
    check_gps_ = get_parameter("check_gps").as_bool();
    camera_stamp_offset_sec_ = get_parameter("camera_stamp_offset_sec").as_double();

    const double cam_gap_ms = (expected_cam_hz_ > 0.0) ? (1000.0 / expected_cam_hz_) * 1.5 : 150.0;
    const double lidar_gap_ms = (expected_lidar_hz_ > 0.0) ? (1000.0 / expected_lidar_hz_) * 1.5 : 150.0;
    cam_drop_gap_ms_ = cam_gap_ms;
    lidar_drop_gap_ms_ = lidar_gap_ms;

    rclcpp::QoS qos(100);
    qos.best_effort();
    qos.durability_volatile();

    const auto camera_topic = get_parameter("camera_topic").as_string();
    const auto lidar_topic = get_parameter("lidar_topic").as_string();
    const auto gps_topic = get_parameter("gps_topic").as_string();
    const auto output_topic = get_parameter("output_topic").as_string();

    pub_ = create_publisher<SyncStatus>(output_topic, 10);

    cam_sub_ = create_subscription<sensor_msgs::msg::Image>(
      camera_topic, qos,
      [this](const sensor_msgs::msg::Image::SharedPtr msg) { onCamera(msg); });

    lidar_sub_ = create_subscription<sensor_msgs::msg::PointCloud2>(
      lidar_topic, qos,
      [this](const sensor_msgs::msg::PointCloud2::SharedPtr msg) { onLidar(msg); });

    if (check_gps_) {
      gps_sub_ = create_subscription<sensor_msgs::msg::NavSatFix>(
        gps_topic, qos,
        [this](const sensor_msgs::msg::NavSatFix::SharedPtr msg) { onGps(msg); });
    }

    const int period_ms = static_cast<int>(1000.0 / std::max(update_rate_, 0.1));
    timer_ = create_wall_timer(
      std::chrono::milliseconds(period_ms),
      [this]() { publishStatus(); });

    RCLCPP_INFO(
      get_logger(),
      "fusion_sync_monitor: %.1f Hz -> %s (camera=%s, stamp_offset=%.6f s, delta=nearest, baseline=%.3f ms +/- %.1f ms)",
      update_rate_, output_topic.c_str(), camera_topic.c_str(), camera_stamp_offset_sec_,
      baseline_delta_ms_, baseline_tol_ms_);
  }

private:
  struct StreamStats
  {
    std::vector<std::chrono::steady_clock::time_point> frame_times;
    std::chrono::steady_clock::time_point last_arrival{};
    bool initialized{false};
    double hz{0.0};
    bool drop_recent{false};
    rclcpp::Time last_stamp{0, 0, RCL_ROS_TIME};
    bool have_stamp{false};
    int64_t total_count{0};
  };

  static double stampToMs(const rclcpp::Time & t)
  {
    return static_cast<double>(t.nanoseconds()) / 1e6;
  }

  void updateStreamStats(StreamStats & stats, const rclcpp::Time & stamp, double drop_gap_ms)
  {
    const auto now = std::chrono::steady_clock::now();
    if (!stats.initialized) {
      stats.initialized = true;
      stats.last_arrival = now;
    } else {
      const auto gap_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - stats.last_arrival).count();
      if (gap_ms > static_cast<int64_t>(drop_gap_ms) && stats.total_count > 0) {
        stats.drop_recent = true;
      }
      stats.last_arrival = now;
    }

    stats.frame_times.push_back(now);
    stats.last_stamp = stamp;
    stats.have_stamp = true;
    stats.total_count++;

    const auto window = std::chrono::seconds(1);
    while (!stats.frame_times.empty() &&
      (now - stats.frame_times.front()) > window)
    {
      stats.frame_times.erase(stats.frame_times.begin());
    }

    if (stats.frame_times.size() > 1) {
      const auto span_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        stats.frame_times.back() - stats.frame_times.front()).count();
      if (span_ms > 0) {
        const double window_hz =
          (static_cast<double>(stats.frame_times.size()) - 1.0) * 1000.0 /
          static_cast<double>(span_ms);
        const double alpha = 0.3;
        stats.hz = (stats.hz <= 0.0) ? window_hz : (alpha * window_hz + (1.0 - alpha) * stats.hz);
      }
    }
  }

  rclcpp::Time adjustedCameraStamp(const sensor_msgs::msg::Image::SharedPtr & msg) const
  {
    rclcpp::Time stamp(msg->header.stamp);
    if (camera_stamp_offset_sec_ != 0.0) {
      const int64_t offset_ns = static_cast<int64_t>(
        std::llround(camera_stamp_offset_sec_ * 1e9));
      stamp = rclcpp::Time(stamp.nanoseconds() + offset_ns, RCL_ROS_TIME);
    }
    return stamp;
  }

  int64_t stampNs(const rclcpp::Time & t) const
  {
    return t.nanoseconds();
  }

  bool nearestLidarStampNs(int64_t cam_ns, int64_t & out_lidar_ns) const
  {
    if (lidar_stamp_ns_.empty()) {
      return false;
    }
    int64_t best = lidar_stamp_ns_.front();
    int64_t best_abs = std::llabs(cam_ns - best);
    for (const int64_t lid_ns : lidar_stamp_ns_) {
      const int64_t abs_delta = std::llabs(cam_ns - lid_ns);
      if (abs_delta < best_abs) {
        best_abs = abs_delta;
        best = lid_ns;
      }
    }
    out_lidar_ns = best;
    return true;
  }

  void recordNearestDelta(const rclcpp::Time & cam_stamp)
  {
    int64_t nearest_lidar_ns = 0;
    if (!nearestLidarStampNs(stampNs(cam_stamp), nearest_lidar_ns)) {
      return;
    }
    const double delta_ms =
      (static_cast<double>(stampNs(cam_stamp) - nearest_lidar_ns)) / 1e6;
    recent_nearest_delta_ms_.push_back(delta_ms);
    matched_lidar_stamp_ = rclcpp::Time(nearest_lidar_ns, RCL_ROS_TIME);
    have_matched_lidar_stamp_ = true;
    while (recent_nearest_delta_ms_.size() > kDeltaWindow) {
      recent_nearest_delta_ms_.pop_front();
    }
  }

  double medianNearestDeltaMs() const
  {
    if (recent_nearest_delta_ms_.empty()) {
      return 0.0;
    }
    std::vector<double> sorted(recent_nearest_delta_ms_.begin(), recent_nearest_delta_ms_.end());
    std::sort(sorted.begin(), sorted.end());
    const size_t mid = sorted.size() / 2;
    if (sorted.size() % 2 == 1) {
      return sorted[mid];
    }
    return 0.5 * (sorted[mid - 1] + sorted[mid]);
  }

  void onCamera(const sensor_msgs::msg::Image::SharedPtr msg)
  {
    const rclcpp::Time adj = adjustedCameraStamp(msg);
    updateStreamStats(cam_, adj, cam_drop_gap_ms_);
    recordNearestDelta(adj);
  }

  void onLidar(const sensor_msgs::msg::PointCloud2::SharedPtr msg)
  {
    const rclcpp::Time stamp(msg->header.stamp);
    updateStreamStats(lidar_, stamp, lidar_drop_gap_ms_);
    lidar_stamp_ns_.push_back(stampNs(stamp));
    while (lidar_stamp_ns_.size() > kLidarStampWindow) {
      lidar_stamp_ns_.pop_front();
    }
  }

  void onGps(const sensor_msgs::msg::NavSatFix::SharedPtr msg)
  {
    updateStreamStats(gps_, rclcpp::Time(msg->header.stamp), 2000.0);
    gps_fix_status_ = msg->status.status;
  }

  bool isStale(const StreamStats & stats) const
  {
    if (!stats.initialized) {
      return true;
    }
    const auto now = std::chrono::steady_clock::now();
    const auto age_sec = std::chrono::duration<double>(now - stats.last_arrival).count();
    return age_sec > stale_timeout_sec_;
  }

  static builtin_interfaces::msg::Time toMsgTime(const rclcpp::Time & t)
  {
    builtin_interfaces::msg::Time out;
    const int64_t ns = t.nanoseconds();
    out.sec = static_cast<int32_t>(ns / 1000000000LL);
    out.nanosec = static_cast<uint32_t>(ns % 1000000000LL);
    return out;
  }

  void publishStatus()
  {
    SyncStatus msg;
    msg.header.stamp = now();
    msg.header.frame_id = "fusion_sync_monitor";

    msg.camera_hz = static_cast<float>(cam_.hz);
    msg.lidar_hz = static_cast<float>(lidar_.hz);
    msg.gps_hz = check_gps_ ? static_cast<float>(gps_.hz) : 0.0f;

    msg.baseline_delta_ms = baseline_delta_ms_;
    msg.cam_lidar_delta_ms = 0.0;
    if (!recent_nearest_delta_ms_.empty()) {
      // bag_header_stamp_sync nearest p50 과 동일 개념 (카메라 stamp ↔ 가장 가까운 라이다 stamp)
      msg.cam_lidar_delta_ms = medianNearestDeltaMs();
    } else if (cam_.have_stamp && lidar_.have_stamp) {
      int64_t nearest_lidar_ns = 0;
      if (nearestLidarStampNs(stampNs(cam_.last_stamp), nearest_lidar_ns)) {
        msg.cam_lidar_delta_ms =
          (static_cast<double>(stampNs(cam_.last_stamp) - nearest_lidar_ns)) / 1e6;
      }
    }
    msg.delta_vs_baseline_ms = msg.cam_lidar_delta_ms - baseline_delta_ms_;

    const bool cam_stale = isStale(cam_);
    const bool lidar_stale = isStale(lidar_);
    const bool gps_stale = check_gps_ && isStale(gps_);

    msg.camera_ok = cam_.initialized && !cam_stale && cam_.hz >= min_cam_hz_;
    msg.lidar_ok = lidar_.initialized && !lidar_stale && lidar_.hz >= min_lidar_hz_;
    if (check_gps_) {
      msg.gps_ok = gps_.initialized && !gps_stale && gps_.hz >= min_gps_hz_;
    } else {
      msg.gps_ok = true;
    }

    msg.camera_drop = cam_.drop_recent;
    msg.lidar_drop = lidar_.drop_recent;
    cam_.drop_recent = false;
    lidar_.drop_recent = false;

    msg.sync_ok = msg.camera_ok && msg.lidar_ok &&
      (std::abs(msg.delta_vs_baseline_ms) <= baseline_tol_ms_);

    if (cam_.have_stamp) {
      msg.last_camera_stamp = toMsgTime(cam_.last_stamp);
    }
    if (have_matched_lidar_stamp_) {
      msg.last_lidar_stamp = toMsgTime(matched_lidar_stamp_);
    } else if (lidar_.have_stamp) {
      msg.last_lidar_stamp = toMsgTime(lidar_.last_stamp);
    }
    if (check_gps_ && gps_.have_stamp) {
      msg.last_gps_stamp = toMsgTime(gps_.last_stamp);
    }
    msg.gps_fix_status = check_gps_ ?
      static_cast<uint8_t>(gps_fix_status_) :
      static_cast<uint8_t>(sensor_msgs::msg::NavSatStatus::STATUS_NO_FIX);

    std::string note;
    if (cam_stale) {
      note += "camera_stale ";
    }
    if (lidar_stale) {
      note += "lidar_stale ";
    }
    if (check_gps_ && gps_stale) {
      note += "gps_stale ";
    }
    if (!msg.camera_ok && !cam_stale && cam_.hz < min_cam_hz_) {
      note += "camera_hz_low ";
    }
    if (!msg.lidar_ok && !lidar_stale && lidar_.hz < min_lidar_hz_) {
      note += "lidar_hz_low ";
    }
    if (!msg.sync_ok && msg.camera_ok && msg.lidar_ok) {
      note += "delta_off_baseline ";
    }
    msg.note = note;

    pub_->publish(msg);
  }

  double update_rate_{1.0};
  double baseline_delta_ms_{3.117};
  double baseline_tol_ms_{10.0};
  double expected_cam_hz_{10.0};
  double expected_lidar_hz_{10.0};
  double min_cam_hz_{8.0};
  double min_lidar_hz_{8.0};
  double min_gps_hz_{0.5};
  double stale_timeout_sec_{2.0};
  double cam_drop_gap_ms_{150.0};
  double lidar_drop_gap_ms_{150.0};
  double camera_stamp_offset_sec_{0.0};
  bool check_gps_{true};
  int8_t gps_fix_status_{sensor_msgs::msg::NavSatStatus::STATUS_NO_FIX};

  static constexpr size_t kLidarStampWindow = 64;
  static constexpr size_t kDeltaWindow = 10;

  StreamStats cam_;
  StreamStats lidar_;
  StreamStats gps_;
  std::deque<int64_t> lidar_stamp_ns_;
  std::deque<double> recent_nearest_delta_ms_;
  rclcpp::Time matched_lidar_stamp_{0, 0, RCL_ROS_TIME};
  bool have_matched_lidar_stamp_{false};

  rclcpp::Publisher<SyncStatus>::SharedPtr pub_;
  rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr cam_sub_;
  rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr lidar_sub_;
  rclcpp::Subscription<sensor_msgs::msg::NavSatFix>::SharedPtr gps_sub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<FusionSyncMonitorNode>());
  rclcpp::shutdown();
  return 0;
}
