#!/usr/bin/env python3
"""
런타임: Image / PointCloud2 의 header.stamp 에 동일 초 단위 오프셋을 더해 재발행한다.

용도: 카메라·라이다 `header` 정의 차이로 생긴 **고정(또는 근사 고정)** 시차를,
      퓨전 노드 수정 없이 **보정 토픽**으로 검증할 때.

  source /opt/ros/humble/setup.bash
  python3 stamp_offset_republisher.py --ros-args \\
    -p stamp_offset_sec:=0.021 \\
    -p republish_image:=true \\
    -p image_input:=/camera0/image_raw \\
    -p image_output:=/camera0/image_raw_stamp_adj

  # 라이다만 (선택)
  -p republish_cloud:=true \\
  -p cloud_input:=/rslidar_points \\
  -p cloud_output:=/rslidar_points_stamp_adj

부호: `new_stamp = old_stamp + stamp_offset_sec` (builtin_interfaces Time 산술).
      bag에서 추정한 값은 `estimate_stamp_offset_from_bag.py` 출력을 따른다.
"""
from __future__ import annotations

import sys

import rclpy
from rclpy.node import Node
from rclpy.qos import DurabilityPolicy, HistoryPolicy, QoSProfile, ReliabilityPolicy
from sensor_msgs.msg import Image, PointCloud2


def stamp_add_sec(sec: int, nanosec: int, delta_sec: float) -> tuple[int, int]:
    """Return (sec, nanosec) after adding delta_sec (may be negative)."""
    total_ns = int(sec) * 1_000_000_000 + int(nanosec) + int(round(delta_sec * 1_000_000_000))
    return (total_ns // 1_000_000_000, total_ns % 1_000_000_000)


class StampOffsetRepublisher(Node):
    def __init__(self) -> None:
        super().__init__("stamp_offset_republisher")
        self.declare_parameter("stamp_offset_sec", 0.0)
        self.declare_parameter("republish_image", True)
        self.declare_parameter("image_input", "/camera0/image_raw")
        self.declare_parameter("image_output", "/camera0/image_raw_stamp_adj")
        self.declare_parameter("republish_cloud", False)
        self.declare_parameter("cloud_input", "/rslidar_points")
        self.declare_parameter("cloud_output", "/rslidar_points_stamp_adj")

        self._delta = float(self.get_parameter("stamp_offset_sec").value)
        rep_img = bool(self.get_parameter("republish_image").value)
        rep_cloud = bool(self.get_parameter("republish_cloud").value)

        qos = QoSProfile(
            history=HistoryPolicy.KEEP_LAST,
            depth=10,
            reliability=ReliabilityPolicy.BEST_EFFORT,
            durability=DurabilityPolicy.VOLATILE,
        )

        self._pub_img = None
        self._sub_img = None
        if rep_img:
            tin = self.get_parameter("image_input").value
            tout = self.get_parameter("image_output").value
            self._pub_img = self.create_publisher(Image, str(tout), qos.get_rmw_qos_profile())
            self._sub_img = self.create_subscription(
                Image,
                str(tin),
                self._on_image,
                qos.get_rmw_qos_profile(),
            )
            self.get_logger().info(
                f"Image: {tin} -> {tout}, stamp_offset_sec={self._delta}"
            )

        self._pub_cloud = None
        self._sub_cloud = None
        if rep_cloud:
            cin = self.get_parameter("cloud_input").value
            cout = self.get_parameter("cloud_output").value
            self._pub_cloud = self.create_publisher(
                PointCloud2, str(cout), qos.get_rmw_qos_profile()
            )
            self._sub_cloud = self.create_subscription(
                PointCloud2,
                str(cin),
                self._on_cloud,
                qos.get_rmw_qos_profile(),
            )
            self.get_logger().info(
                f"PointCloud2: {cin} -> {cout}, stamp_offset_sec={self._delta}"
            )

        if not rep_img and not rep_cloud:
            self.get_logger().error(
                "republish_image 와 republish_cloud 가 모두 false 입니다. 종료합니다."
            )
            sys.exit(2)

    def _apply(self, stamp) -> None:
        s, ns = stamp_add_sec(int(stamp.sec), int(stamp.nanosec), self._delta)
        stamp.sec = s
        stamp.nanosec = ns

    def _on_image(self, msg: Image) -> None:
        out = Image()
        out.header = msg.header
        self._apply(out.header.stamp)
        out.header.frame_id = msg.header.frame_id
        out.height = msg.height
        out.width = msg.width
        out.encoding = msg.encoding
        out.is_bigendian = msg.is_bigendian
        out.step = msg.step
        out.data = msg.data
        self._pub_img.publish(out)

    def _on_cloud(self, msg: PointCloud2) -> None:
        out = PointCloud2()
        out.header = msg.header
        self._apply(out.header.stamp)
        out.header.frame_id = msg.header.frame_id
        out.height = msg.height
        out.width = msg.width
        out.fields = msg.fields
        out.is_bigendian = msg.is_bigendian
        out.point_step = msg.point_step
        out.row_step = msg.row_step
        out.is_dense = msg.is_dense
        out.data = msg.data
        self._pub_cloud.publish(out)


def main() -> None:
    rclpy.init()
    node = StampOffsetRepublisher()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == "__main__":
    main()
