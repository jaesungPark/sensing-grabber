#!/usr/bin/env python3
# 카메라 영상 실시간 출력 스크립트

import cv2
import sys
import os

# OpenCV 경고 무시
os.environ["OPENCV_VIDEOIO_V4L2_WARN_NON_DEFAULT"] = "0"

def view_camera(device="/dev/video0", width=1920, height=1536):
    """카메라 영상을 실시간으로 표시"""
    print(f"=== 카메라 영상 출력: {device} ===")
    print(f"해상도: {width}x{height}")
    print("종료하려면 'q' 키를 누르세요")
    print()
    
    # V4L2 백엔드로 열기
    cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
    
    if not cap.isOpened():
        print(f"❌ 오류: {device}를 열 수 없습니다.")
        return False
    
    # 포맷 및 해상도 설정
    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, height)
    
    # 실제 설정 확인
    actual_width = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    actual_height = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    fps = cap.get(cv2.CAP_PROP_FPS)
    
    print(f"✅ 디바이스 열기 성공")
    print(f"   실제 해상도: {actual_width}x{actual_height}")
    print(f"   프레임레이트: {fps} FPS")
    print()
    
    frame_count = 0
    
    while True:
        ret, frame = cap.read()
        
        if not ret:
            print("❌ 프레임을 읽을 수 없습니다.")
            break
        
        frame_count += 1
        
        # 프레임에 정보 표시
        info_text = f"Frame: {frame_count} | {actual_width}x{actual_height} | {fps} FPS"
        cv2.putText(frame, info_text, (10, 30), 
                   cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 255, 0), 2)
        
        # 창 크기 조정 (화면에 맞게)
        display_width = min(actual_width, 1280)
        display_height = int(actual_height * (display_width / actual_width))
        display_frame = cv2.resize(frame, (display_width, display_height))
        
        # 영상 표시
        cv2.imshow(f"Camera {device}", display_frame)
        
        # 'q' 키를 누르면 종료
        if cv2.waitKey(1) & 0xFF == ord('q'):
            print(f"\n✅ 총 {frame_count} 프레임 수신 완료")
            break
    
    cap.release()
    cv2.destroyAllWindows()
    return True

if __name__ == "__main__":
    # 기본값: video0, 1920x1536
    device = sys.argv[1] if len(sys.argv) > 1 else "/dev/video0"
    width = int(sys.argv[2]) if len(sys.argv) > 2 else 1920
    height = int(sys.argv[3]) if len(sys.argv) > 3 else 1536
    
    success = view_camera(device, width, height)
    sys.exit(0 if success else 1)





