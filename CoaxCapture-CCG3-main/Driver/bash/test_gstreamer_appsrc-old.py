#!/usr/bin/env python3
# test_gstreamer_appsrc.py

import cv2
import numpy as np
import gi
gi.require_version('Gst', '1.0')
from gi.repository import Gst, GLib
import sys

# GStreamer 초기화
Gst.init(None)

# V4L2 카메라 열기
cap = cv2.VideoCapture('/dev/video0')
cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1920)
cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 1536)

if not cap.isOpened():
    print("카메라를 열 수 없습니다!")
    sys.exit(1)

print("카메라 오픈 성공")

# GStreamer 파이프라인 생성
pipeline_str = (
    'appsrc name=source is-live=true format=time '
    'caps=video/x-raw,format=BGR,width=1920,height=1536,framerate=30/1 ! '
    'videoconvert ! '
    'autovideosink sync=false'
)

pipeline = Gst.parse_launch(pipeline_str)
appsrc = pipeline.get_by_name('source')

# 파이프라인 시작
pipeline.set_state(Gst.State.PLAYING)
print("파이프라인 시작됨")

frame_count = 0
try:
    while True:
        ret, frame = cap.read()
        if not ret:
            print("프레임을 읽을 수 없습니다!")
            break
        
        # BGR to RGB 변환 (선택사항)
        # frame = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        
        # numpy array를 GStreamer 버퍼로 변환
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
    print("\n중지됨")
finally:
    # 정리
    appsrc.emit('end-of-stream')
    pipeline.set_state(Gst.State.NULL)
    cap.release()
    print(f"총 {frame_count} 프레임 처리됨")
