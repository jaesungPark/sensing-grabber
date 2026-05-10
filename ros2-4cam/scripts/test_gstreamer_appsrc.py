#!/usr/bin/env python3
# test_gstreamer_appsrc.py (개선 버전)
#
# OpenCV(V4L2)로 프레임을 읽고 GStreamer appsrc로 전달하는 방식.
# CCG3-8H처럼 V4L2 ioctl(VIDIOC_REQBUFS 등)을 완전히 구현하지 않은 드라이버에서
# GStreamer v4l2src가 "buffer size not recommended"로 실패할 때 이 방식으로 우회 가능.
#
# 원본: CoaxCapture-CCG3-main/Driver/bash/test_gstreamer_appsrc.py

import cv2
import gi
gi.require_version('Gst', '1.0')
from gi.repository import Gst, GLib
import sys
import signal
import time
import os
import glob

# 전역 변수
cap = None
pipeline = None

def signal_handler(sig, frame):
    """Ctrl+C 처리"""
    print('\n프로그램 종료 중...')
    cleanup()
    sys.exit(0)

def cleanup():
    """리소스 정리"""
    global cap, pipeline
    
    if pipeline:
        try:
            appsrc = pipeline.get_by_name('source')
            if appsrc:
                appsrc.emit('end-of-stream')
            pipeline.set_state(Gst.State.NULL)
        except:
            pass
    
    if cap and cap.isOpened():
        cap.release()
    
    print("리소스 정리 완료")

# Ctrl+C 핸들러 등록
signal.signal(signal.SIGINT, signal_handler)

# GStreamer 초기화
Gst.init(None)

# V4L2 카메라 열기 (재시도 + 진단 + 백엔드 폴백)
print("카메라 연결 시도 중...")
max_retries = 3
retry_delay = 2

# 진단: /dev/video* 목록
video_devs = sorted(glob.glob("/dev/video*"))
if not video_devs:
    print("진단: /dev/video* 장치가 없습니다.")
    print("  → CCG3 사용 시 먼저 다음을 실행하세요:")
    print("     cd CoaxCapture-CCG3-main/Driver/bash")
    print("     sudo ./load_modules.sh")
    print("     sudo ./pcie_init_card0.sh")
else:
    print(f"진단: 발견된 비디오 장치: {' '.join(video_devs)}")

# 열기 시도: /dev/video0 + CAP_V4L2 → /dev/video0만 → index 0
open_tries = [
    ("/dev/video0", cv2.CAP_V4L2),
    ("/dev/video0", cv2.CAP_ANY),
    (0, cv2.CAP_V4L2),
    (0, cv2.CAP_ANY),
]
cap = None
for device, backend in open_tries:
    for attempt in range(max_retries):
        cap = cv2.VideoCapture(device, backend)
        if cap.isOpened():
            print(f"열기 성공: device={device}, backend={backend}")
            break
        if cap:
            cap.release()
            cap = None
        print(f"  열기 실패 (시도 {attempt + 1}/{max_retries}): device={device}, backend={backend}")
        if attempt < max_retries - 1:
            time.sleep(retry_delay)
    if cap and cap.isOpened():
        break

if not cap or not cap.isOpened():
    print("\n오류: 카메라를 열 수 없습니다!")
    print("\n해결 방법:")
    print("0. 이 스크립트 실행 전에 CCG3 초기화 스크립트 실행:")
    print("   sudo ./load_modules.sh && sudo ./pcie_init_card0.sh")
    print("1. 드라이버 확인: lsmod | grep xdma")
    print("2. 비디오 장치 확인: ls -l /dev/video*")
    print("3. 다른 프로세스 점유 확인: sudo lsof /dev/video0")
    print("4. 권한 확인: sudo usermod -aG video $USER 후 로그아웃/재로그인")
    print("5. 필요 시: sudo python3 test_gstreamer_appsrc.py")
    sys.exit(1)

# 카메라 설정
cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1920)
cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 1536)

print("카메라 오픈 성공!")
print(f"해상도: {int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))}x{int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))}")

# GStreamer 파이프라인 생성
pipeline_str = (
    'appsrc name=source is-live=true format=time '
    'caps=video/x-raw,format=BGR,width=1920,height=1536,framerate=30/1 ! '
    'videoconvert ! '
    'autovideosink sync=false'
)

try:
    pipeline = Gst.parse_launch(pipeline_str)
    appsrc = pipeline.get_by_name('source')
    if appsrc:
        appsrc.set_property('block', False)  # 싱크 지연 시 프레임 드롭 (블로킹 방지)
    pipeline.set_state(Gst.State.PLAYING)
    print("파이프라인 시작됨")
except Exception as e:
    print(f"파이프라인 생성 실패: {e}")
    cleanup()
    sys.exit(1)

frame_count = 0
error_count = 0
max_errors = 10

print("영상 표시 중... (Ctrl+C로 종료)")

try:
    while True:
        ret, frame = cap.read()
        
        if not ret:
            error_count += 1
            print(f"프레임 읽기 실패 ({error_count}/{max_errors})")
            
            if error_count >= max_errors:
                print("연속 에러 발생, 프로그램 종료")
                break
            
            time.sleep(0.1)
            continue
        
        # 에러 카운트 리셋
        error_count = 0
        
        # OpenCV가 UYVY를 (H,W,2)로 반환하는 경우 BGR로 변환 (백엔드에 따라 이미 BGR일 수 있음)
        if frame.ndim == 3 and frame.shape[2] == 2:
            frame = cv2.cvtColor(frame, cv2.COLOR_YUV2BGR_UYVY)
        elif frame.ndim != 3 or frame.shape[2] != 3:
            continue  # 예상 외 포맷 스킵
        
        # numpy array를 GStreamer 버퍼로 변환 (BGR, 1920x1536x3)
        data = frame.tobytes()
        buf = Gst.Buffer.new_allocate(None, len(data), None)
        buf.fill(0, data)
        
        # 버퍼를 appsrc로 push
        retval = appsrc.emit('push-buffer', buf)
        
        if retval != Gst.FlowReturn.OK:
            print(f"push-buffer 실패: {retval}")
            break
        
        frame_count += 1
        if frame_count % 30 == 0:
            print(f"프레임 {frame_count} 처리됨")
        
except KeyboardInterrupt:
    print("\n사용자 중지")
except Exception as e:
    print(f"\n에러 발생: {e}")
finally:
    cleanup()
    print(f"총 {frame_count} 프레임 처리됨")
