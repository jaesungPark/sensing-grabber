cmake_minimum_required(VERSION 3.8)
project(timestamp_recorder)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)

add_executable(timestamp_recorder_node timestamp_recorder_node.cpp)

ament_target_dependencies(timestamp_recorder_node
  rclcpp
  sensor_msgs
)

install(TARGETS
  timestamp_recorder_node
  DESTINATION lib/${PROJECT_NAME}
)

install(PROGRAMS
  timestamp_recorder_node
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
