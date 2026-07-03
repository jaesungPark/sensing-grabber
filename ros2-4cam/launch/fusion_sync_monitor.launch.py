#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""WBS §3 NO1: fusion sync monitor — /fusion/sync_status at 1 Hz."""
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument("update_rate", default_value="1.0"),
        DeclareLaunchArgument("output_topic", default_value="/fusion/sync_status"),
        DeclareLaunchArgument("camera_topic", default_value="/camera0/image_raw"),
        DeclareLaunchArgument("lidar_topic", default_value="/rslidar_points"),
        DeclareLaunchArgument("gps_topic", default_value="/gps/fix"),
        DeclareLaunchArgument("baseline_delta_ms", default_value="3.117"),
        DeclareLaunchArgument("baseline_tol_ms", default_value="10.0"),
        DeclareLaunchArgument("expected_cam_hz", default_value="10.0"),
        DeclareLaunchArgument("expected_lidar_hz", default_value="10.0"),
        DeclareLaunchArgument("min_cam_hz", default_value="8.0"),
        DeclareLaunchArgument("min_lidar_hz", default_value="8.0"),
        DeclareLaunchArgument("min_gps_hz", default_value="0.5"),
        DeclareLaunchArgument("stale_timeout_sec", default_value="2.0"),
        DeclareLaunchArgument("check_gps", default_value="true"),
        DeclareLaunchArgument("camera_stamp_offset_sec", default_value="0.0"),
        Node(
            package="ros2_camera",
            executable="fusion_sync_monitor_node",
            name="fusion_sync_monitor_node",
            output="screen",
            parameters=[{
                "update_rate": LaunchConfiguration("update_rate"),
                "output_topic": LaunchConfiguration("output_topic"),
                "camera_topic": LaunchConfiguration("camera_topic"),
                "lidar_topic": LaunchConfiguration("lidar_topic"),
                "gps_topic": LaunchConfiguration("gps_topic"),
                "baseline_delta_ms": LaunchConfiguration("baseline_delta_ms"),
                "baseline_tol_ms": LaunchConfiguration("baseline_tol_ms"),
                "expected_cam_hz": LaunchConfiguration("expected_cam_hz"),
                "expected_lidar_hz": LaunchConfiguration("expected_lidar_hz"),
                "min_cam_hz": LaunchConfiguration("min_cam_hz"),
                "min_lidar_hz": LaunchConfiguration("min_lidar_hz"),
                "min_gps_hz": LaunchConfiguration("min_gps_hz"),
                "stale_timeout_sec": LaunchConfiguration("stale_timeout_sec"),
                "check_gps": LaunchConfiguration("check_gps"),
                "camera_stamp_offset_sec": LaunchConfiguration("camera_stamp_offset_sec"),
            }],
        ),
    ])
