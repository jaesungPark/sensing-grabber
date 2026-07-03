#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
공간 퓨전 통합 launch: 카메라 + 라이다 + GPS + TF + spatial_fusion + RViz.
정본: docs/fusion-launch-topic-spec.md

  export ROS_DOMAIN_ID=0
  ros2 launch ros2_camera fusion_spatial.launch.py

개별만:
  ros2 launch ros2_camera gps_bridge.launch.py
  ros2 launch ros2_camera static_tf.launch.py
  ros2 launch spatial_fusion spatial_fusion.launch.py
"""
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration, PythonExpression
from launch_ros.actions import Node


def generate_launch_description():
    ros2_camera_share = get_package_share_directory("ros2_camera")
    cameras_default = os.path.join(ros2_camera_share, "config", "cameras_fusion_4cam.yaml")
    calib_default = os.path.join(ros2_camera_share, "config", "camera0_calibration.yaml")
    rviz_default = os.path.join(ros2_camera_share, "rviz", "fusion_spatial.rviz")

    params_file_arg = DeclareLaunchArgument(
        "params_file",
        default_value=cameras_default,
    )
    rviz_config_arg = DeclareLaunchArgument(
        "rviz_config",
        default_value=rviz_default,
    )
    launch_rviz_arg = DeclareLaunchArgument("launch_rviz", default_value="true")
    launch_camera_arg = DeclareLaunchArgument("launch_camera", default_value="true")
    launch_lidar_arg = DeclareLaunchArgument("launch_lidar", default_value="true")
    launch_gps_arg = DeclareLaunchArgument("launch_gps", default_value="true")
    gps_source_arg = DeclareLaunchArgument(
        "gps_source",
        default_value="gpsd",
        description="gpsd=gps_bridge (Pi), serial=GGA USB direct (NUVO)",
    )
    gps_serial_port_arg = DeclareLaunchArgument(
        "gps_serial_port",
        default_value=(
            "/dev/serial/by-id/usb-u-blox_AG_-_www.u-blox.com_u-blox_GNSS_receiver-if00"
        ),
    )
    launch_tf_arg = DeclareLaunchArgument("launch_tf", default_value="true")
    launch_spatial_arg = DeclareLaunchArgument("launch_spatial", default_value="true")

    multi_camera_node = Node(
        package="ros2_camera",
        executable="multi_camera_publisher",
        name="multi_camera_publisher",
        parameters=[
            LaunchConfiguration("params_file"),
            {"cameras.0.calibration_file": calib_default},
        ],
        output="screen",
        condition=IfCondition(LaunchConfiguration("launch_camera")),
    )

    rslidar_node = Node(
        namespace="rslidar_sdk",
        package="rslidar_sdk",
        executable="rslidar_sdk_node",
        output="screen",
        condition=IfCondition(LaunchConfiguration("launch_lidar")),
    )

    gps_bridge = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(ros2_camera_share, "launch", "gps_bridge.launch.py")
        ),
        condition=IfCondition(
            PythonExpression(
                [
                    "'",
                    LaunchConfiguration("launch_gps"),
                    "' == 'true' and '",
                    LaunchConfiguration("gps_source"),
                    "' == 'gpsd'",
                ]
            )
        ),
    )

    gps_nmea_serial = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(ros2_camera_share, "launch", "gps_nmea_serial.launch.py")
        ),
        launch_arguments={
            "serial_port": LaunchConfiguration("gps_serial_port"),
        }.items(),
        condition=IfCondition(
            PythonExpression(
                [
                    "'",
                    LaunchConfiguration("launch_gps"),
                    "' == 'true' and '",
                    LaunchConfiguration("gps_source"),
                    "' == 'serial'",
                ]
            )
        ),
    )

    static_tf = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(ros2_camera_share, "launch", "static_tf.launch.py")
        ),
        condition=IfCondition(LaunchConfiguration("launch_tf")),
    )

    spatial_fusion = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(
                get_package_share_directory("spatial_fusion"),
                "launch",
                "spatial_fusion.launch.py",
            )
        ),
        condition=IfCondition(LaunchConfiguration("launch_spatial")),
    )

    rviz_node = Node(
        namespace="rviz2",
        package="rviz2",
        executable="rviz2",
        arguments=["-d", LaunchConfiguration("rviz_config")],
        output="screen",
        condition=IfCondition(LaunchConfiguration("launch_rviz")),
    )

    return LaunchDescription(
        [
            params_file_arg,
            rviz_config_arg,
            launch_rviz_arg,
            launch_camera_arg,
            launch_lidar_arg,
            launch_gps_arg,
            gps_source_arg,
            gps_serial_port_arg,
            launch_tf_arg,
            launch_spatial_arg,
            multi_camera_node,
            rslidar_node,
            gps_bridge,
            gps_nmea_serial,
            static_tf,
            spatial_fusion,
            rviz_node,
        ]
    )
