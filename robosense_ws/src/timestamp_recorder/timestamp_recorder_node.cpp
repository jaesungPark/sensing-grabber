#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/PointCloud2.hpp>
#include <sensor_msgs/msg/Image.hpp>
#include <fstream>
#include <iomanip>
#include <chrono>

class TimestampRecorder : public rclcpp::Node {
public:
    TimestampRecorder() : Node("timestamp_recorder") {
        // 파라미터 선언
        declare_parameter("output_file", "timestamps.csv");
        declare_parameter("topics", std::vector<std::string>{"/rslidar_points", "/camera0/image_raw"});
        
        // 파라미터 읽기
        output_file_ = get_parameter("output_file").as_string();
        auto topics = get_parameter("topics").as_string_array();
        
        // 파일 열기
        csv_file_.open(output_file_);
        csv_file_ << "timestamp_ns,topic_name,message_type\n";
        
        // 서브스크라이버 생성
        for (const auto& topic : topics) {
            if (topic.find("points") != std::string::npos) {
                points_sub_ = create_subscription<sensor_msgs::msg::PointCloud2>(
                    topic, 10, 
                    [this, topic](const sensor_msgs::msg::PointCloud2::SharedPtr msg) {
                        record_timestamp(msg->header.stamp.nanosec, topic, "PointCloud2");
                    });
            } else if (topic.find("image") != std::string::npos) {
                image_sub_ = create_subscription<sensor_msgs::msg::Image>(
                    topic, 10,
                    [this, topic](const sensor_msgs::msg::Image::SharedPtr msg) {
                        record_timestamp(msg->header.stamp.nanosec, topic, "Image");
                    });
            }
        }
        
        RCLCPP_INFO(get_logger(), "Timestamp recorder started, output: %s", output_file_.c_str());
    }
    
    ~TimestampRecorder() {
        if (csv_file_.is_open()) {
            csv_file_.close();
        }
    }

private:
    void record_timestamp(int64_t timestamp_ns, const std::string& topic, const std::string& type) {
        csv_file_ << timestamp_ns << "," << topic << "," << type << "\n";
        csv_file_.flush();  // 즉시 기록
        
        RCLCPP_DEBUG(get_logger(), "Recorded: %s at %ld", topic.c_str(), timestamp_ns);
    }
    
    rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr points_sub_;
    rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr image_sub_;
    std::ofstream csv_file_;
    std::string output_file_;
};

int main(int argc, char** argv) {
    rclcpp::init(argc, argv);
    auto node = std::make_shared<TimestampRecorder>();
    rclcpp::spin(node);
    rclcpp::shutdown();
    return 0;
}
