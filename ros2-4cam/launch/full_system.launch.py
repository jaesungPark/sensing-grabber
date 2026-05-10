from launch import LaunchDescription
from launch_ros.actions import Node
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
import os
from ament_index_python.packages import get_package_share_directory


def generate_launch_description():
    # 패키지 디렉토리 가져오기
    package_dir = get_package_share_directory('ros2_camera')
    
    # 파라미터 파일 경로 (config 디렉토리가 없으면 루트에서 찾기)
    cameras_config_file = os.path.join(package_dir, 'cameras.yaml')
    deepstream_config_file = os.path.join(package_dir, 'deepstream_config.txt')
    
    # config 디렉토리가 있으면 사용
    config_dir = os.path.join(package_dir, 'config')
    if os.path.exists(os.path.join(config_dir, 'cameras.yaml')):
        cameras_config_file = os.path.join(config_dir, 'cameras.yaml')
    if os.path.exists(os.path.join(config_dir, 'deepstream_config.txt')):
        deepstream_config_file = os.path.join(config_dir, 'deepstream_config.txt')
    
    # Launch 인자 선언
    cameras_params_file_arg = DeclareLaunchArgument(
        'cameras_params_file',
        default_value=cameras_config_file,
        description='Path to the cameras YAML parameter file'
    )
    
    deepstream_config_arg = DeclareLaunchArgument(
        'deepstream_config',
        default_value=deepstream_config_file,
        description='Path to the DeepStream config file'
    )
    
    # Multi Camera Publisher 노드
    multi_camera_node = Node(
        package='ros2_camera',
        executable='multi_camera_publisher',
        name='multi_camera_publisher',
        parameters=[LaunchConfiguration('cameras_params_file')],
        output='screen'
    )
    
    # DeepStream Inference 노드들 (각 카메라마다)
    deepstream_nodes = []
    for i in range(4):
        deepstream_node = Node(
            package='ros2_camera',
            executable='deepstream_inference_node',
            name=f'deepstream_inference_node_{i}',
            parameters=[{
                'config_file': LaunchConfiguration('deepstream_config'),
                'input_topic': f'/camera{i}/image_raw',
                'output_topic': f'/camera{i}/detections',
                'camera_namespace': f'camera{i}',
                'camera_id': i,
                'width': 1920,
                'height': 1536,
                'fps': 30,
                'use_direct_camera': False
            }],
            output='screen'
        )
        deepstream_nodes.append(deepstream_node)
    
    # Visualization 노드들 (각 카메라마다)
    visualization_nodes = []
    for i in range(4):
        vis_node = Node(
            package='ros2_camera',
            executable='visualization_node',
            name=f'visualization_node_{i}',
            parameters=[{
                'image_topic': f'/camera{i}/image_raw',
                'detection_topic': f'/camera{i}/detections',
                'output_topic': f'/camera{i}/visualization',
                'num_cameras': 4
            }],
            output='screen'
        )
        visualization_nodes.append(vis_node)
    
    # Performance Monitor 노드
    performance_monitor_node = Node(
        package='ros2_camera',
        executable='performance_monitor_node',
        name='performance_monitor_node',
        parameters=[{
            'num_cameras': 4,
            'update_rate': 1.0,
            'output_topic': '/performance/metrics'
        }],
        output='screen'
    )
    
    return LaunchDescription([
        cameras_params_file_arg,
        deepstream_config_arg,
        multi_camera_node,
        *deepstream_nodes,
        *visualization_nodes,
        performance_monitor_node,
    ])
