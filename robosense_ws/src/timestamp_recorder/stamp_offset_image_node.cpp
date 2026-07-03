// SPDX-License-Identifier: Apache-2.0
/** Image in -> Image out with header.stamp += stamp_offset_sec (C++, Python republisher 대체). */
#include <cmath>
#include <cstdint>
#include <memory>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>

namespace {

builtin_interfaces::msg::Time stamp_add_sec(const builtin_interfaces::msg::Time& t,
                                            double delta_sec) {
  const int64_t total_ns =
      static_cast<int64_t>(t.sec) * 1'000'000'000LL + static_cast<int64_t>(t.nanosec) +
      static_cast<int64_t>(std::llround(delta_sec * 1e9));
  builtin_interfaces::msg::Time out;
  const int64_t sec = total_ns / 1'000'000'000LL;
  const int64_t nsec = total_ns % 1'000'000'000LL;
  out.sec = static_cast<int32_t>(sec);
  out.nanosec = static_cast<uint32_t>(nsec);
  return out;
}

}  // namespace

class StampOffsetImage : public rclcpp::Node {
 public:
  StampOffsetImage() : Node("stamp_offset_image") {
    declare_parameter("stamp_offset_sec", 0.0);
    declare_parameter("image_input", "/camera0/image_raw");
    declare_parameter("image_output", "/camera0/image_raw_stamp_adj");

    const double offset = get_parameter("stamp_offset_sec").as_double();
    const std::string tin = get_parameter("image_input").as_string();
    const std::string tout = get_parameter("image_output").as_string();

    rclcpp::QoS qos{rclcpp::KeepLast{10}};
    qos.best_effort();

    pub_ = create_publisher<sensor_msgs::msg::Image>(tout, qos);
    sub_ = create_subscription<sensor_msgs::msg::Image>(
        tin, qos, [this, offset](const sensor_msgs::msg::Image::SharedPtr msg) {
          sensor_msgs::msg::Image out = *msg;
          out.header.stamp = stamp_add_sec(msg->header.stamp, offset);
          pub_->publish(out);
        });

    RCLCPP_INFO(get_logger(), "stamp_offset_image: %s -> %s, stamp_offset_sec=%.9f",
                tin.c_str(), tout.c_str(), offset);
  }

 private:
  rclcpp::Publisher<sensor_msgs::msg::Image>::SharedPtr pub_;
  rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr sub_;
};

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<StampOffsetImage>());
  rclcpp::shutdown();
  return 0;
}
