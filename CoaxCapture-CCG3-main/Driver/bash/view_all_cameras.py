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
        self.is_active = False  # 실제로 프레임을 읽고 있는지 추적
        self.last_success_time = 0  # 마지막 성공한 프레임 읽기 시간
        self.consecutive_failures = 0  # 연속 실패 횟수
        
    def run(self):
        """카메라에서 프레임 읽기"""
        retry_count = 0
        max_retries = 3
        error_count = 0
        last_error_time = 0
        
        while self.running:
            try:
                # 카메라 열기 또는 재연결
                if self.cap is None or not self.cap.isOpened():
                    self.cap = cv2.VideoCapture(self.device, cv2.CAP_V4L2)
                    
                    if not self.cap.isOpened():
                        if retry_count < max_retries:
                            retry_count += 1
                            time.sleep(0.5)
                            continue
                        else:
                            # 카메라를 열 수 없으면 검은 화면 유지
                            self.frame = np.zeros((self.display_height, self.display_width, 3), dtype=np.uint8)
                            self.is_active = False
                            time.sleep(1.0)
                            retry_count = 0
                            continue
                    
                    # 포맷 및 해상도 설정
                    self.cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
                    self.cap.set(cv2.CAP_PROP_FRAME_WIDTH, WIDTH)
                    self.cap.set(cv2.CAP_PROP_FRAME_HEIGHT, HEIGHT)
                    retry_count = 0
                
                # 프레임 읽기
                ret, frame = self.cap.read()
                
                if ret:
                    # 표시용 크기로 조정
                    self.frame = cv2.resize(frame, (self.display_width, self.display_height))
                    self.is_active = True
                    self.last_success_time = time.time()
                    self.consecutive_failures = 0
                    error_count = 0
                else:
                    error_count += 1
                    self.consecutive_failures += 1
                    current_time = time.time()
                    
                    # 연속 실패가 3회 이상이거나, 마지막 성공 후 3초 이상 지났으면 비활성으로 표시
                    if self.consecutive_failures >= 3 or (self.last_success_time > 0 and current_time - self.last_success_time > 3.0):
                        self.is_active = False
                    
                    # 오류가 지속되면 재연결 시도 (10회 실패 후)
                    if error_count > 10:
                        if current_time - last_error_time > 2.0:  # 2초마다 한 번씩
                            if self.cap:
                                self.cap.release()
                            self.cap = None
                            last_error_time = current_time
                            error_count = 0
                            time.sleep(0.5)
                        else:
                            # 오류 발생 시 마지막 프레임 유지 또는 검은 화면
                            if self.frame is None:
                                self.frame = np.zeros((self.display_height, self.display_width, 3), dtype=np.uint8)
                            time.sleep(0.01)  # CPU 사용량 감소
                    else:
                        # 초기 오류는 마지막 프레임 유지
                        if self.frame is None:
                            self.frame = np.zeros((self.display_height, self.display_width, 3), dtype=np.uint8)
                        time.sleep(0.01)
                    
            except Exception as e:
                # 예외 발생 시 재연결
                if self.cap:
                    self.cap.release()
                    self.cap = None
                if self.frame is None:
                    self.frame = np.zeros((self.display_height, self.display_width, 3), dtype=np.uint8)
                time.sleep(1.0)
        
        # 정리
        if self.cap:
            self.cap.release()
    
    def stop(self):
        """스레드 종료"""
        self.running = False

def main():
    # 채널 수: 환경변수 NUM_CAMERAS 또는 첫 번째 인자 (기본 8)
    num_cameras = 8
    if os.environ.get("NUM_CAMERAS", "").isdigit():
        num_cameras = int(os.environ.get("NUM_CAMERAS"))
    if len(sys.argv) >= 2 and sys.argv[1].isdigit():
        num_cameras = int(sys.argv[1])
    num_cameras = max(1, min(8, num_cameras))

    print("=== CCG3 카메라 영상 표시 ===")
    print(f"채널 수: {num_cameras} (Video0 ~ Video{num_cameras - 1})")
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

    # 그리드: 최대 4열, 필요한 행 수 계산
    cols = min(num_cameras, 4)
    rows = (num_cameras + cols - 1) // cols
    display_width = screen_width // cols
    display_height = screen_height // rows

    print(f"화면 해상도: {screen_width}x{screen_height}")
    print(f"채널 배치: {cols}열 x {rows}행, 각 카메라 크기: {display_width}x{display_height}")
    print()

    # 카메라 스레드 생성 (Video0 ~ Video(num_cameras-1)만 사용)
    cameras = []
    for i in range(num_cameras):
        device = f"/dev/video{i}"
        camera = CameraThread(device, (0, 0), display_width, display_height)
        cameras.append(camera)
        camera.start()

    # 카메라 초기화 대기
    print("카메라 초기화 중...")
    time.sleep(1.0)

    # 메인 화면 생성 (채널 수에 맞는 그리드)
    canvas_width = display_width * cols
    canvas_height = display_height * rows
    canvas = np.zeros((canvas_height, canvas_width, 3), dtype=np.uint8)

    window_name = f"CCG3 All Cameras ({num_cameras}ch)"
    
    # 창 생성 (전체 화면)
    cv2.namedWindow(window_name, cv2.WINDOW_NORMAL)
    cv2.resizeWindow(window_name, screen_width, screen_height)
    cv2.setWindowProperty(window_name, cv2.WND_PROP_FULLSCREEN, cv2.WINDOW_FULLSCREEN)
    
    
    print("카메라 영상을 표시 중...")
    print()
    
    frame_count = 0
    last_status_time = time.time()
    
    try:
        while True:
            # 캔버스 초기화 (매 프레임마다)
            canvas.fill(0)
            
            # 모든 카메라 프레임을 캔버스에 배치 (cols x rows 그리드)
            for i, camera in enumerate(cameras):
                col = i % cols
                row = i // cols
                x = col * display_width
                y = row * display_height
                
                if camera.frame is not None:
                    canvas[y:y+display_height, x:x+display_width] = camera.frame
                    
                    # 프레임이 실제로 유효한지 확인
                    if camera.is_active:
                        status_color = (0, 255, 0)  # 녹색: 정상
                        status_text = f"Video{i}"
                    else:
                        status_color = (0, 0, 255)  # 빨간색: 오류
                        status_text = f"Video{i} ERROR"
                else:
                    status_color = (0, 0, 255)  # 빨간색: 오류
                    status_text = f"Video{i} ERROR"
                
                # 카메라 상태 표시
                font_scale = max(1.0, screen_width / 1920)
                thickness = max(2, int(screen_width / 960))
                cv2.putText(canvas, status_text, (x+20, y+50),
                           cv2.FONT_HERSHEY_SIMPLEX, font_scale, status_color, thickness)
            
            # 화면에 표시
            cv2.imshow(window_name, canvas)
            frame_count += 1
            
            # 상태 출력 (5초마다)
            current_time = time.time()
            if current_time - last_status_time > 5.0:
                active_count = sum(1 for c in cameras if c.is_active)
                print(f"프레임: {frame_count}, 활성 카메라: {active_count}/{num_cameras}")
                last_status_time = current_time
            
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
        import traceback
        traceback.print_exc()
    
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

