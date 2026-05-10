#!/usr/bin/env python3
# 모든 카메라 영상을 한 화면에 표시하는 스크립트

import cv2
import sys
import os
import threading
import numpy as np
import time

# OpenCV 경고 무시
os.environ["OPENCV_VIDEOIO_V4L2_WARN_NON_DEFAULT"] = "0"

# 카메라 설정
WIDTH = 1920
HEIGHT = 1536
# 전체 화면 크기에 맞게 조정 (화면 해상도에 따라 조정 가능)
# 좌측 2x2 블록: Video0,1,2,3 / 우측 2x2 블록: Video4,5,6,7
DISPLAY_WIDTH = 640  # 각 화면에 표시할 크기 (더 크게)
DISPLAY_HEIGHT = 480

class CameraThread(threading.Thread):
    def __init__(self, device, position, display_width=640, display_height=480):
        threading.Thread.__init__(self)
        self.device = device
        self.position = position  # (x, y)
        self.frame = None
        self.running = True
        self.cap = None
        self.display_width = display_width
        self.display_height = display_height
        
    def run(self):
        """카메라에서 프레임 읽기"""
        self.cap = cv2.VideoCapture(self.device, cv2.CAP_V4L2)
        
        if not self.cap.isOpened():
            print(f"❌ {self.device}를 열 수 없습니다.")
            return
        
        # 포맷 및 해상도 설정
        self.cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
        self.cap.set(cv2.CAP_PROP_FRAME_WIDTH, WIDTH)
        self.cap.set(cv2.CAP_PROP_FRAME_HEIGHT, HEIGHT)
        
        while self.running:
            ret, frame = self.cap.read()
            if ret:
                # 표시용 크기로 조정
                self.frame = cv2.resize(frame, (self.display_width, self.display_height))
        
        if self.cap:
            self.cap.release()
    
    def stop(self):
        """스레드 종료"""
        self.running = False

def main():
    print("=== CCG3-8H 모든 카메라 영상 표시 ===")
    print("종료하려면 'q' 키를 누르세요")
    print()
    
    # 화면 해상도 가져오기 (전체 화면 크기)
    try:
        import tkinter as tk
        root = tk.Tk()
        screen_width = root.winfo_screenwidth()
        screen_height = root.winfo_screenheight()
        root.destroy()
    except:
        # 기본값 사용
        screen_width = 1920
        screen_height = 1080
    
    # 전체 화면에 맞게 각 카메라 크기 조정
    # 좌우 2블록, 상하 2행
    display_width = screen_width // 4
    display_height = screen_height // 2
    
    print(f"화면 해상도: {screen_width}x{screen_height}")
    print(f"각 카메라 크기: {display_width}x{display_height}")
    print()
    
    # 8개 카메라 스레드 생성
    cameras = []
    for i in range(8):
        device = f"/dev/video{i}"
        camera = CameraThread(device, (0, 0), display_width, display_height)
        cameras.append(camera)
        camera.start()
    
    # 카메라 초기화 대기
    print("카메라 초기화 중...")
    time.sleep(1.0)
    
    # 메인 화면 생성
    # 좌측 블록: Video0,1,2,3 (2x2)
    # 우측 블록: Video4,5,6,7 (2x2)
    canvas_width = display_width * 4  # 좌우 2블록씩
    canvas_height = display_height * 2  # 상하 2행
    canvas = np.zeros((canvas_height, canvas_width, 3), dtype=np.uint8)
    
    window_name = "CCG3-8H All Cameras"
    
    # 창 생성 (전체 화면)
    cv2.namedWindow(window_name, cv2.WINDOW_NORMAL)
    cv2.resizeWindow(window_name, screen_width, screen_height)
    cv2.setWindowProperty(window_name, cv2.WND_PROP_FULLSCREEN, cv2.WINDOW_FULLSCREEN)
    
    
    print("카메라 영상을 표시 중...")
    
    frame_count = 0
    
    try:
        while True:
            # 모든 카메라 프레임을 캔버스에 배치
            # 좌측 블록: Video0(0,0), Video1(1,0), Video2(0,1), Video3(1,1)
            # 우측 블록: Video4(2,0), Video5(3,0), Video6(2,1), Video7(3,1)
            for i, camera in enumerate(cameras):
                if camera.frame is not None:
                    if i < 4:
                        # 좌측 블록 (Video0-3)
                        x = (i % 2) * display_width
                        y = (i // 2) * display_height
                    else:
                        # 우측 블록 (Video4-7)
                        x = ((i - 4) % 2) * display_width + display_width * 2
                        y = ((i - 4) // 2) * display_height
                    
                    canvas[y:y+display_height, x:x+display_width] = camera.frame
                    
                    # 카메라 번호 표시 (크기 조정)
                    font_scale = max(1.5, screen_width / 1280)  # 화면 크기에 비례
                    thickness = max(2, int(screen_width / 640))
                    cv2.putText(canvas, f"Video{i}", (x+20, y+50),
                               cv2.FONT_HERSHEY_SIMPLEX, font_scale, (0, 255, 0), thickness)
            
            # 화면에 표시
            cv2.imshow(window_name, canvas)
            frame_count += 1
            
            # 키 입력 대기 (30ms)
            key = cv2.waitKey(30) & 0xFF
            
            # 'q' 키를 누르면 종료
            if key == ord('q'):
                print(f"\n'q' 키로 종료합니다. (총 {frame_count} 프레임 표시)")
                break
            
            # X 버튼 인식 부분 일시 비활성화
            # 일부 환경에서 getWindowProperty가 잘못된 값을 반환하여
            # 불필요한 종료를 유발할 수 있음
            # if frame_count % 10 == 0:
            #     try:
            #         prop = cv2.getWindowProperty(window_name, cv2.WND_PROP_VISIBLE)
            #         if prop != 1:
            #             print(f"\n창이 닫혔습니다. (총 {frame_count} 프레임 표시)")
            #             break
            #     except cv2.error:
            #         print(f"\n창이 닫혔습니다. (총 {frame_count} 프레임 표시)")
            #         break
    except KeyboardInterrupt:
        print("\n사용자에 의해 중단되었습니다.")
    except Exception as e:
        print(f"오류 발생: {e}")
    
    # 모든 스레드 종료
    print("\n카메라 종료 중...")
    for camera in cameras:
        camera.stop()
    
    # 스레드 종료 대기
    for camera in cameras:
        camera.join(timeout=1.0)
    
    cv2.destroyAllWindows()
    print("✅ 모든 카메라 종료 완료")

if __name__ == "__main__":
    main()

