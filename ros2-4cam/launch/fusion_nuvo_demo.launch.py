#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""NUVO Step 1 — camera + lidar + GPS/spatial + stamp offset + sync monitor + Web.

  export ROS_DOMAIN_ID=0
  set +u && source ~/works/sensing-grabber/dev/tsync-lab/scripts/source_fusion_ws.bash
  ros2 launch ros2_camera fusion_nuvo_demo.launch.py

정본: docs/fusion-nuvo-demo-runbook.md
"""
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, ExecuteProcess, IncludeLaunchDescription
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def _resolve_web_app(ros2_camera_share: str) -> str:
    """Installed: share/ros2_camera/app.py; dev fallback: ros2-4cam/web_dashboard/app.py."""
    candidates = [
        os.path.join(ros2_camera_share, "app.py"),
        os.path.join(ros2_camera_share, "web_dashboard", "app.py"),
    ]
    src_root = os.path.abspath(
        os.path.join(ros2_camera_share, "..", "..", "..", "..", "..")
    )
    candidates.append(os.path.join(src_root, "ros2-4cam", "web_dashboard", "app.py"))
    for path in candidates:
        if os.path.isfile(path):
            return path
    return candidates[0]


def generate_launch_description():
    ros2_camera_share = get_package_share_directory("ros2_camera")
    cameras_1ch = os.path.join(ros2_camera_share, "config", "cameras.yaml")
    web_app = _resolve_web_app(ros2_camera_share)
    web_cwd = os.path.dirname(web_app)

    launch_rviz_arg = DeclareLaunchArgument("launch_rviz", default_value="false")
    gps_source_arg = DeclareLaunchArgument("gps_source", default_value="gpsd")
    params_file_arg = DeclareLaunchArgument("params_file", default_value=cameras_1ch)

    launch_stamp_offset_arg = DeclareLaunchArgument("launch_stamp_offset", default_value="true")
    stamp_offset_sec_arg = DeclareLaunchArgument("stamp_offset_sec", default_value="0.034465")

    launch_monitor_arg = DeclareLaunchArgument("launch_monitor", default_value="true")
    baseline_delta_ms_arg = DeclareLaunchArgument("baseline_delta_ms", default_value="3.117")
    check_gps_arg = DeclareLaunchArgument("check_gps", default_value="false")
    monitor_camera_topic_arg = DeclareLaunchArgument(
        "monitor_camera_topic",
        default_value="/camera0/image_raw",
    )

    launch_web_arg = DeclareLaunchArgument("launch_web", default_value="true")
    web_port_arg = DeclareLaunchArgument("web_port", default_value="8080")
    camera0_image_topic_arg = DeclareLaunchArgument(
        "camera0_image_topic",
        default_value="/camera0/image_raw",
    )

    fusion_spatial = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(ros2_camera_share, "launch", "fusion_spatial.launch.py")
        ),
        launch_arguments={
            "params_file": LaunchConfiguration("params_file"),
            "launch_rviz": LaunchConfiguration("launch_rviz"),
            "launch_camera": "true",
            "launch_lidar": "true",
            "launch_gps": "true",
            "launch_tf": "true",
            "launch_spatial": "true",
            "gps_source": LaunchConfiguration("gps_source"),
        }.items(),
    )

    stamp_offset_node = Node(
        package="timestamp_recorder",
        executable="stamp_offset_image_node",
        name="stamp_offset_image",
        output="screen",
        parameters=[{
            "stamp_offset_sec": LaunchConfiguration("stamp_offset_sec"),
            "image_input": "/camera0/image_raw",
            "image_output": "/camera0/image_raw_stamp_adj",
        }],
        condition=IfCondition(LaunchConfiguration("launch_stamp_offset")),
    )

    fusion_sync_monitor = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(ros2_camera_share, "launch", "fusion_sync_monitor.launch.py")
        ),
        launch_arguments={
            "camera_topic": LaunchConfiguration("monitor_camera_topic"),
            "camera_stamp_offset_sec": LaunchConfiguration("stamp_offset_sec"),
            "baseline_delta_ms": LaunchConfiguration("baseline_delta_ms"),
            "check_gps": LaunchConfiguration("check_gps"),
        }.items(),
        condition=IfCondition(LaunchConfiguration("launch_monitor")),
    )

    web_dashboard = ExecuteProcess(
        cmd=[
            "python3", web_app,
            "--fusion-mode",
            "--port", LaunchConfiguration("web_port"),
            "--camera0-topic", LaunchConfiguration("camera0_image_topic"),
        ],
        cwd=web_cwd,
        additional_env={
            "FUSION_MODE": "1",
            "ROS_DOMAIN_ID": os.environ.get("ROS_DOMAIN_ID", "0"),
        },
        output="screen",
        condition=IfCondition(LaunchConfiguration("launch_web")),
    )

    return LaunchDescription([
        launch_rviz_arg,
        gps_source_arg,
        params_file_arg,
        launch_stamp_offset_arg,
        stamp_offset_sec_arg,
        launch_monitor_arg,
        baseline_delta_ms_arg,
        check_gps_arg,
        monitor_camera_topic_arg,
        launch_web_arg,
        web_port_arg,
        camera0_image_topic_arg,
        fusion_spatial,
        stamp_offset_node,
        fusion_sync_monitor,
        web_dashboard,
    ])
