#!/usr/bin/env python3
# 간단한 카메라 테스트 스크립트
# 카메라 연결 상태와 기본 정보 확인

import cv2
import sys

def test_camera(device="/dev/video0", width=1920, height=1080):
    """카메라 연결 및 기본 정보 확인"""
    print(f"=== 카메라 테스트: {device} ===")
    print(f"설정 해상도: {width}x{height}")
    print()
    
    # V4L2 백엔드로 열기
    cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
    
    if not cap.isOpened():
        print(f"❌ 오류: {device}를 열 수 없습니다.")
        print("   - 카메라가 연결되어 있는지 확인하세요")
        print("   - pcie_init_card0.sh를 실행했는지 확인하세요")
        return False
    
    # 포맷 설정
    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, height)
    
    # 실제 설정된 값 확인
    actual_width = cap.get(cv2.CAP_PROP_FRAME_WIDTH)
    actual_height = cap.get(cv2.CAP_PROP_FRAME_HEIGHT)
    fps = cap.get(cv2.CAP_PROP_FPS)
    
    print(f"✅ 디바이스 열기 성공")
    print(f"   실제 해상도: {actual_width}x{actual_height}")
    print(f"   프레임레이트: {fps}")
    print()
    
    # 프레임 읽기 시도
    print("프레임 읽기 시도 중...")
    ret, frame = cap.read()
    
    if ret:
        print(f"✅ 프레임 캡처 성공!")
        print(f"   프레임 크기: {frame.shape}")
        print(f"   프레임 타입: {frame.dtype}")
        print()
        print("카메라가 정상적으로 작동합니다!")
        cap.release()
        return True
    else:
        print("❌ 프레임을 읽을 수 없습니다.")
        print("   - 카메라가 실제로 연결되어 있는지 확인하세요")
        print("   - 카메라 전원이 공급되고 있는지 확인하세요")
        print("   - pcie_init_card0.sh에서 설정한 해상도가 카메라와 일치하는지 확인하세요")
        print("   - 펌웨어가 YUV 모드인지 확인하세요")
        cap.release()
        return False

if __name__ == "__main__":
    # 기본값: video0, 1920x1080
    device = sys.argv[1] if len(sys.argv) > 1 else "/dev/video0"
    width = int(sys.argv[2]) if len(sys.argv) > 2 else 1920
    height = int(sys.argv[3]) if len(sys.argv) > 3 else 1080
    
    success = test_camera(device, width, height)
    sys.exit(0 if success else 1)






