from launch import LaunchDescription
from launch_ros.actions import Node
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
import os
from ament_index_python.packages import get_package_share_directory


def generate_launch_description():
    # 패키지 디렉토리 가져오기
    package_dir = get_package_share_directory('ros2_camera')
    
    # 파라미터 파일 경로
    config_file = os.path.join(package_dir, 'config', 'cameras.yaml')
    
    # Launch 인자 선언
    params_file_arg = DeclareLaunchArgument(
        'params_file',
        default_value=config_file,
        description='Path to the YAML parameter file'
    )
    
    # Multi Camera Publisher 노드 (카메라만)
    multi_camera_node = Node(
        package='ros2_camera',
        executable='multi_camera_publisher',
        name='multi_camera_publisher',
        parameters=[LaunchConfiguration('params_file')],
        output='screen'
    )
    
    return LaunchDescription([
        params_file_arg,
        multi_camera_node,
    ])
