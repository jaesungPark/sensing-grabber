#include "ros2_camera/v4l2_mmap_capture.hpp"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <linux/videodev2.h>
#include <poll.h>

#include <rclcpp/rclcpp.hpp>
#include <algorithm>

namespace ros2_camera
{

static int64_t timespecToNs(const struct timespec& t)
{
  return static_cast<int64_t>(t.tv_sec) * 1000000000LL + static_cast<int64_t>(t.tv_nsec);
}

// 드라이버가 monotonic(부팅 이후) 또는 REALTIME(Unix 초)로 timestamp를 다르게 둔다. REALTIME이면
// mono+off 를 또 쓰면 2배로 커져 rclcpp::Time(int32 초)에서 오버플로·음수 예외가 난다.
static int64_t bufferTimevalToEpochNs(
  const struct timeval& ts, int64_t off_mono_to_real, const struct timespec& now_real)
{
  const int64_t raw_ns = static_cast<int64_t>(ts.tv_sec) * 1000000000LL +
    static_cast<int64_t>(ts.tv_usec) * 1000LL;
  if (ts.tv_sec == 0 && ts.tv_usec == 0) {
    return timespecToNs(now_real);
  }
  // tv_sec ≳ 1e9(2001년 이후)이면 V4L2/드라이버가 CLOCK_REALTIME(에포크 ns)에 가깝다고 본다.
  constexpr int64_t kMinUnixTimeSec = 1000000000LL;
  if (ts.tv_sec >= kMinUnixTimeSec) {
    return raw_ns;
  }
  return raw_ns + off_mono_to_real;
}

V4l2MmapCapture::~V4l2MmapCapture()
{
  close();
}

void V4l2MmapCapture::close()
{
  if (fd_ < 0) {
    return;
  }
  enum v4l2_buf_type t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  (void)ioctl(fd_, VIDIOC_STREAMOFF, &t);

  for (auto& b : bufs_) {
    if (b.start && b.length) {
      munmap(b.start, b.length);
    }
    b = {};
  }
  bufs_.clear();

  struct v4l2_requestbuffers req = {};
  req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  req.memory = V4L2_MEMORY_MMAP;
  req.count = 0;
  (void)ioctl(fd_, VIDIOC_REQBUFS, &req);

  ::close(fd_);
  fd_ = -1;
  width_ = height_ = 0;
  bytesperline_ = 0;
}

bool V4l2MmapCapture::open(
  rclcpp::Logger logger, const std::string& device, int width, int height, int buffer_count)
{
  close();

  if (buffer_count < 2) {
    buffer_count = 2;
  }
  if (width <= 0 || height <= 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: 잘못된 해상도");
    return false;
  }

  fd_ = ::open(device.c_str(), O_RDWR | O_NONBLOCK, 0);
  if (fd_ < 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: open %s failed: %s", device.c_str(), strerror(errno));
    return false;
  }

  struct v4l2_capability cap = {};
  if (ioctl(fd_, VIDIOC_QUERYCAP, &cap) < 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: QUERYCAP failed: %s", strerror(errno));
    close();
    return false;
  }
  if ((cap.capabilities & V4L2_CAP_VIDEO_CAPTURE) == 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: VIDEO_CAPTURE 미지원");
    close();
    return false;
  }
  if ((cap.capabilities & V4L2_CAP_STREAMING) == 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: STREAMING(MMAP) 미지원");
    close();
    return false;
  }

  struct v4l2_format fmt = {};
  fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fmt.fmt.pix.width = static_cast<__u32>(width);
  fmt.fmt.pix.height = static_cast<__u32>(height);
  fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_UYVY;
  fmt.fmt.pix.field = V4L2_FIELD_NONE;

  if (ioctl(fd_, VIDIOC_S_FMT, &fmt) < 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: S_FMT UYVY failed: %s", strerror(errno));
    close();
    return false;
  }
  if (fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_UYVY) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: 드라이버가 UYVY를 거부함");
    close();
    return false;
  }

  width_ = static_cast<int>(fmt.fmt.pix.width);
  height_ = static_cast<int>(fmt.fmt.pix.height);
  bytesperline_ = fmt.fmt.pix.bytesperline;
  if (bytesperline_ == 0) {
    bytesperline_ = static_cast<uint32_t>(std::max(0, width_) * 2);
    RCLCPP_INFO(logger, "V4L2 MMAP: bytesperline=0 -> %u (2*width)", static_cast<unsigned>(bytesperline_));
  } else if (bytesperline_ < static_cast<uint32_t>(width_ * 2)) {
    RCLCPP_WARN(logger, "V4L2 MMAP: bytesperline=%u, width*2=%d", bytesperline_, width_ * 2);
  }

  struct v4l2_requestbuffers reqb = {};
  reqb.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  reqb.memory = V4L2_MEMORY_MMAP;
  reqb.count = static_cast<__u32>(buffer_count);
  if (ioctl(fd_, VIDIOC_REQBUFS, &reqb) < 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: REQBUFS failed: %s", strerror(errno));
    close();
    return false;
  }
  if (reqb.count < 2) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: REQBUFS count=%u 부족", static_cast<unsigned>(reqb.count));
    close();
    return false;
  }

  bufs_.assign(reqb.count, {});

  for (unsigned int i = 0; i < bufs_.size(); ++i) {
    struct v4l2_buffer b = {};
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    b.index = i;
    if (ioctl(fd_, VIDIOC_QUERYBUF, &b) < 0) {
      RCLCPP_ERROR(logger, "V4L2 MMAP: QUERYBUF %u failed: %s", i, strerror(errno));
      close();
      return false;
    }
    void* p = mmap(
      nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, static_cast<off_t>(b.m.offset));
    if (p == MAP_FAILED) {
      RCLCPP_ERROR(logger, "V4L2 MMAP: mmap %u failed: %s", i, strerror(errno));
      close();
      return false;
    }
    bufs_[i].start = p;
    bufs_[i].length = b.length;
  }

  for (unsigned int i = 0; i < bufs_.size(); ++i) {
    struct v4l2_buffer b = {};
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    b.index = i;
    if (ioctl(fd_, VIDIOC_QBUF, &b) < 0) {
      RCLCPP_ERROR(logger, "V4L2 MMAP: QBUF %u failed: %s", i, strerror(errno));
      close();
      return false;
    }
  }

  enum v4l2_buf_type tt = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (ioctl(fd_, VIDIOC_STREAMON, &tt) < 0) {
    RCLCPP_ERROR(logger, "V4L2 MMAP: STREAMON failed: %s", strerror(errno));
    close();
    return false;
  }

  RCLCPP_INFO(
    logger, "V4L2 MMAP: %s %dx%d UYVY, bytesperline=%u, bufs=%zu", device.c_str(), width_, height_,
    static_cast<unsigned>(bytesperline_), bufs_.size());
  return true;
}

bool V4l2MmapCapture::readFrameBgr(
  rclcpp::Logger /*logger*/, cv::Mat& bgr_out, rclcpp::Time& stamp_ros, bool use_hardware_timestamp,
  int scale_w, int scale_h)
{
  bgr_out.release();
  stamp_ros = rclcpp::Time(0, 0, RCL_ROS_TIME);

  if (fd_ < 0) {
    return false;
  }

  struct v4l2_buffer buf = {};
  buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  buf.memory = V4L2_MEMORY_MMAP;
  for (;;) {
    if (ioctl(fd_, VIDIOC_DQBUF, &buf) < 0) {
      if (errno == EAGAIN) {
        struct pollfd p = {};
        p.fd = fd_;
        p.events = POLLIN;
        if (poll(&p, 1, 2000) <= 0) {
          return false;
        }
        continue;
      }
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    break;
  }

  struct timespec rt;
  struct timespec mn;
  clock_gettime(CLOCK_REALTIME, &rt);
  clock_gettime(CLOCK_MONOTONIC, &mn);
  const int64_t off_mono_to_real = timespecToNs(rt) - timespecToNs(mn);

  if (static_cast<unsigned>(buf.index) >= bufs_.size() || !bufs_[buf.index].start) {
    (void)ioctl(fd_, VIDIOC_QBUF, &buf);
    return false;
  }

  if (use_hardware_timestamp) {
    int64_t rt_buf_ns = bufferTimevalToEpochNs(buf.timestamp, off_mono_to_real, rt);
    if (rt_buf_ns <= 0) {
      clock_gettime(CLOCK_REALTIME, &rt);
      rt_buf_ns = timespecToNs(rt);
    }
    if (rt_buf_ns > 0) {
      try {
        stamp_ros = rclcpp::Time(rt_buf_ns, RCL_ROS_TIME);
      } catch (const std::exception&) {
        clock_gettime(CLOCK_REALTIME, &rt);
        stamp_ros = rclcpp::Time(timespecToNs(rt), RCL_ROS_TIME);
      }
    } else {
      clock_gettime(CLOCK_REALTIME, &rt);
      stamp_ros = rclcpp::Time(timespecToNs(rt), RCL_ROS_TIME);
    }
  }

  const uint8_t* src = static_cast<const uint8_t*>(bufs_[buf.index].start);
  if (!src) {
    (void)ioctl(fd_, VIDIOC_QBUF, &buf);
    return false;
  }

  cv::Mat uyvy(
    height_, width_, CV_8UC2, const_cast<uint8_t*>(src), static_cast<size_t>(bytesperline_));

  cv::Mat bgr;
  try {
    cv::cvtColor(uyvy, bgr, cv::COLOR_YUV2BGR_UYVY);
  } catch (...) {
    (void)ioctl(fd_, VIDIOC_QBUF, &buf);
    return false;
  }

  if (scale_w > 0 && scale_h > 0) {
    cv::resize(bgr, bgr_out, cv::Size(scale_w, scale_h));
  } else {
    bgr_out = std::move(bgr);
  }

  if (ioctl(fd_, VIDIOC_QBUF, &buf) < 0) {
    return !bgr_out.empty();
  }
  return !bgr_out.empty();
}

}  // namespace ros2_camera
