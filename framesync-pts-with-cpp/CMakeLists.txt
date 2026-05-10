cmake_minimum_required(VERSION 3.10)
project(framesync_pts_cpp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# GStreamer 찾기
find_package(PkgConfig REQUIRED)
pkg_check_modules(GSTREAMER REQUIRED gstreamer-1.0)
pkg_check_modules(GSTREAMER_APP REQUIRED gstreamer-app-1.0)

# 실행 파일 생성
add_executable(framesync_pts_cpp main.cpp)

# GStreamer 라이브러리 링크
target_include_directories(framesync_pts_cpp PRIVATE
    ${GSTREAMER_INCLUDE_DIRS}
    ${GSTREAMER_APP_INCLUDE_DIRS}
)

target_link_directories(framesync_pts_cpp PRIVATE
    ${GSTREAMER_LIBRARY_DIRS}
    ${GSTREAMER_APP_LIBRARY_DIRS}
)

target_link_libraries(framesync_pts_cpp
    ${GSTREAMER_LIBRARIES}
    ${GSTREAMER_APP_LIBRARIES}
    pthread
)

# 컴파일 플래그
target_compile_options(framesync_pts_cpp PRIVATE
    ${GSTREAMER_CFLAGS_OTHER}
    ${GSTREAMER_APP_CFLAGS_OTHER}
)
