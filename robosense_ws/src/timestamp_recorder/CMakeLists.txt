cmake_minimum_required(VERSION 3.8)
project(timestamp_recorder)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_msgs REQUIRED)

add_executable(timestamp_recorder_node timestamp_recorder_node.cpp)

ament_target_dependencies(timestamp_recorder_node
  builtin_interfaces
  rclcpp
  sensor_msgs
)

add_executable(stamp_sync_forward_node stamp_sync_forward_node.cpp)

ament_target_dependencies(stamp_sync_forward_node
  builtin_interfaces
  rclcpp
  sensor_msgs
  std_msgs
)

add_executable(stamp_offset_image_node stamp_offset_image_node.cpp)

ament_target_dependencies(stamp_offset_image_node
  builtin_interfaces
  rclcpp
  sensor_msgs
)

install(TARGETS
  timestamp_recorder_node
  stamp_sync_forward_node
  stamp_offset_image_node
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
