cmake_minimum_required(VERSION 3.8)
project(ros2_camera)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(cv_bridge REQUIRED)
find_package(image_transport REQUIRED)
find_package(std_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(rosidl_default_generators REQUIRED)

# Find OpenCV (VideoCapture 등 직접 사용)
find_package(OpenCV REQUIRED)

# Find GStreamer
find_package(PkgConfig REQUIRED)
pkg_check_modules(GSTREAMER REQUIRED gstreamer-1.0)
pkg_check_modules(GSTREAMER_APP REQUIRED gstreamer-app-1.0)
pkg_check_modules(GSTREAMER_VIDEO REQUIRED gstreamer-video-1.0)

# Check for DeepStream SDK (optional)
find_path(DEEPSTREAM_INCLUDE_DIR
  NAMES gst/nvdsmeta.h
  PATHS
    /opt/nvidia/deepstream/deepstream/sources/includes
    /usr/include
  NO_DEFAULT_PATH
)

if(DEEPSTREAM_INCLUDE_DIR)
  message(STATUS "DeepStream SDK found at: ${DEEPSTREAM_INCLUDE_DIR}")
  add_definitions(-DDEEPSTREAM_SDK_AVAILABLE)
  include_directories(${DEEPSTREAM_INCLUDE_DIR})
else()
  message(WARNING "DeepStream SDK not found. DeepStream features will be disabled.")
endif()

# Include directories
include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${OpenCV_INCLUDE_DIRS}
  ${GSTREAMER_INCLUDE_DIRS}
  ${GSTREAMER_APP_INCLUDE_DIRS}
  ${GSTREAMER_VIDEO_INCLUDE_DIRS}
)

# Source files
set(SOURCES
  src/camera_publisher.cpp
  src/camera_manager.cpp
  src/multi_camera_publisher.cpp
)

# Executable - single camera
add_executable(camera_publisher src/camera_publisher.cpp)

# Executable - multi camera
add_executable(multi_camera_publisher
  src/multi_camera_publisher.cpp
  src/camera_manager.cpp
  src/v4l2_mmap_capture.cpp)

# Executable - DeepStream inference (will be linked after message generation)
# Check if deepstream_wrapper.cpp exists
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/deepstream_wrapper.cpp")
  add_executable(deepstream_inference_node src/deepstream_inference_node.cpp src/deepstream_wrapper.cpp)
else()
  message(WARNING "deepstream_wrapper.cpp not found. Skipping deepstream_inference_node build.")
endif()

# Message generation (must be before executables that use messages)
rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/Detection.msg"
  "msg/DetectionArray.msg"
  "msg/PerformanceMetrics.msg"
  "msg/SyncStatus.msg"
  DEPENDENCIES std_msgs builtin_interfaces
)

# Get typesupport target for messages
rosidl_get_typesupport_target(cpp_typesupport_target
  ${PROJECT_NAME} rosidl_typesupport_cpp)

# Executable - Visualization
add_executable(visualization_node src/visualization_node.cpp)

# Executable - Performance Monitor
add_executable(performance_monitor_node src/performance_monitor_node.cpp)

# Executable - Fusion sync monitor (WBS §3 NO1)
add_executable(fusion_sync_monitor_node src/fusion_sync_monitor_node.cpp)

# Link libraries
ament_target_dependencies(camera_publisher
  rclcpp
  sensor_msgs
  cv_bridge
  image_transport
  std_msgs
)

target_link_libraries(camera_publisher
  ${GSTREAMER_LIBRARIES}
  ${GSTREAMER_APP_LIBRARIES}
)

# Link libraries for multi_camera_publisher
ament_target_dependencies(multi_camera_publisher
  rclcpp
  sensor_msgs
  cv_bridge
  image_transport
  std_msgs
  std_srvs
)

target_link_libraries(multi_camera_publisher
  ${OpenCV_LIBS}
  ${GSTREAMER_LIBRARIES}
  ${GSTREAMER_APP_LIBRARIES}
  ${GSTREAMER_VIDEO_LIBRARIES}
)

# Link libraries for deepstream_inference_node
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/deepstream_wrapper.cpp")
  ament_target_dependencies(deepstream_inference_node
    rclcpp
    sensor_msgs
    cv_bridge
    image_transport
    std_msgs
  )

  target_link_libraries(deepstream_inference_node
    ${GSTREAMER_LIBRARIES}
    ${GSTREAMER_APP_LIBRARIES}
  )
endif()

# Link libraries for visualization_node
ament_target_dependencies(visualization_node
  rclcpp
  sensor_msgs
  cv_bridge
  image_transport
  std_msgs
)

# Link libraries for performance_monitor_node
ament_target_dependencies(performance_monitor_node
  rclcpp
  sensor_msgs
  std_msgs
)

ament_target_dependencies(fusion_sync_monitor_node
  rclcpp
  sensor_msgs
  std_msgs
)

# Link message typesupport to executables that need it (after typesupport target is created)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/deepstream_wrapper.cpp")
  target_link_libraries(deepstream_inference_node "${cpp_typesupport_target}")
endif()
target_link_libraries(visualization_node "${cpp_typesupport_target}")
target_link_libraries(performance_monitor_node "${cpp_typesupport_target}")
target_link_libraries(fusion_sync_monitor_node "${cpp_typesupport_target}")

# Install
set(INSTALL_TARGETS
  camera_publisher
  multi_camera_publisher
  visualization_node
  performance_monitor_node
  fusion_sync_monitor_node
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/deepstream_wrapper.cpp")
  list(APPEND INSTALL_TARGETS deepstream_inference_node)
endif()

install(TARGETS ${INSTALL_TARGETS}
  DESTINATION lib/${PROJECT_NAME}
)

# Install headers
install(DIRECTORY include/
  DESTINATION include
)

# Install config files (preserve config/ subdir for launch file paths)
install(DIRECTORY config/
  DESTINATION share/${PROJECT_NAME}/config
)

install(DIRECTORY scripts/
  DESTINATION share/${PROJECT_NAME}/scripts
  USE_SOURCE_PERMISSIONS
)

# Install web dashboard
install(DIRECTORY web_dashboard/
  DESTINATION share/${PROJECT_NAME}/
  USE_SOURCE_PERMISSIONS
)

# Install launch files if any
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launch")
  install(DIRECTORY launch/
    DESTINATION share/${PROJECT_NAME}/launch
    FILES_MATCHING PATTERN "*.launch.py"
  )
endif()

# RViz layouts (fusion preview)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/rviz")
  install(DIRECTORY rviz/
    DESTINATION share/${PROJECT_NAME}/rviz
    FILES_MATCHING PATTERN "*.rviz"
  )
endif()

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
