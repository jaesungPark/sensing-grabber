#!/usr/bin/env python3
"""
OpenCV만으로 V4L2 디바이스에서 프레임 1장 읽기 검증.
ROS2 이전 단계에서 드라이버/캡처가 정상인지 확인할 때 사용.
사용법: python3 check_opencv_capture.py [/dev/video0]
"""
import sys
import cv2

def main():
    device = sys.argv[1] if len(sys.argv) > 1 else "/dev/video0"
    cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
    if not cap.isOpened():
        print("OPEN_FAILED")
        print("ret=False, frame=None, mean=N/A")
        return 1
    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*'UYVY'))
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1920)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 1536)
    ret, frame = cap.read()
    cap.release()
    mean_val = float(frame.mean()) if frame is not None else 0.0
    print("ret={}, frame is not None={}, mean={}".format(ret, frame is not None, mean_val))
    if ret and frame is not None and mean_val > 0:
        print("OK: 드라이버/캡처 정상. ROS2 퍼블리셔 쪽 확인.")
        return 0
    print("NG: ret=False 또는 mean=0 → 드라이버/버퍼 문제 가능. 업체 확인 권장.")
    return 1

if __name__ == "__main__":
    sys.exit(main())
