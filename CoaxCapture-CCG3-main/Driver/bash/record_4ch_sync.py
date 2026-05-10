#!/usr/bin/env python3
# 4채널 동시 녹화 + 영상 미리보기 (화면 녹화용)
# 사용법:
#   python3 record_4ch_sync.py --preview-only        → 3채널 미리보기 (Video0,1,2만)
#   python3 record_4ch_sync.py --preview-only 4      → 4채널 미리보기
#   python3 record_4ch_sync.py [출력디렉터리] [초] [채널수]  → 채널별 파일 (cam0.avi, ...)
#   python3 record_4ch_sync.py --combined [출력디렉터리] [초] [채널수]  → 전체화면 통합 1개 파일 (combined.avi)

import cv2
import numpy as np
import sys
import os
import time
import select

os.environ["OPENCV_VIDEOIO_V4L2_WARN_NON_DEFAULT"] = "0"

def stdin_ready():
    if select.select([sys.stdin], [], [], 0)[0]:
        return sys.stdin.readline().strip().lower() == 'q'
    return False

WIDTH = 1920
HEIGHT = 1536
FPS = 30

def open_camera(device):
    cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
    if not cap.isOpened():
        return None
    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U', 'Y', 'V', 'Y'))
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, WIDTH)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, HEIGHT)
    return cap

def frame_to_bgr(frame):
    if frame is None:
        return None
    if len(frame.shape) == 2:
        frame = cv2.cvtColor(frame, cv2.COLOR_GRAY2BGR)
    elif frame.shape[2] == 2:
        frame = cv2.cvtColor(frame, cv2.COLOR_YUV2BGR_UYVY)
    if frame.shape[0] != HEIGHT or frame.shape[1] != WIDTH:
        frame = cv2.resize(frame, (WIDTH, HEIGHT))
    return frame

def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    preview_only = "--preview-only" in sys.argv
    combined_mode = "--combined" in sys.argv and not preview_only
    if preview_only:
        num_channels = int(args[0]) if len(args) >= 1 and args[0].isdigit() else 3
        out_dir = "."
        duration_sec = None
    else:
        out_dir = args[0] if len(args) >= 1 else "."
        try:
            duration_sec = float(args[1]) if len(args) >= 2 else None
        except ValueError:
            duration_sec = None
        num_channels = int(args[2]) if len(args) >= 3 and args[2].isdigit() else 4
    num_channels = max(1, min(8, num_channels))
    cols = 2
    rows = (num_channels + 1) // 2
    PREVIEW_W = 960
    PREVIEW_H = 768

    if not preview_only:
        os.makedirs(out_dir, exist_ok=True)

    print("=== 다채널 영상 출력 ===")
    print(f"채널 수: {num_channels} (Video0 ~ Video{num_channels - 1})")
    if preview_only:
        print("모드: 미리보기만 (파일 저장 없음). 이 창을 화면 녹화/캡처하세요.")
    else:
        print(f"출력 디렉터리: {os.path.abspath(out_dir)}")
        if combined_mode:
            print("모드: 전체화면 통합 1개 파일 (combined.avi)")
    print(f"해상도: {WIDTH}x{HEIGHT}, {FPS} fps")
    print("종료: 창에서 'q' 키 누르기")
    print()

    caps = []
    writers = [] if not preview_only else []
    for i in range(num_channels):
        dev = f"/dev/video{i}"
        cap = open_camera(dev)
        if cap is None:
            print(f"❌ {dev} 열기 실패")
            sys.exit(1)
        caps.append(cap)
        if not preview_only and not combined_mode:
            out_path = os.path.join(out_dir, f"cam{i}.avi")
            fourcc = cv2.VideoWriter_fourcc(*'MJPG')
            wr = cv2.VideoWriter(out_path, fourcc, FPS, (WIDTH, HEIGHT))
            if not wr.isOpened():
                print(f"❌ {out_path} 쓰기 실패")
                for c in caps:
                    c.release()
                sys.exit(1)
            writers.append(wr)
            print(f"  Video{i} -> {out_path}")

    if not preview_only and combined_mode:
        out_path = os.path.join(out_dir, "combined.avi")
        fourcc = cv2.VideoWriter_fourcc(*'MJPG')
        grid_w = PREVIEW_W * cols
        grid_h = PREVIEW_H * rows
        wr = cv2.VideoWriter(out_path, fourcc, FPS, (grid_w, grid_h))
        if not wr.isOpened():
            print(f"❌ {out_path} 쓰기 실패")
            for c in caps:
                c.release()
            sys.exit(1)
        writers.append(wr)
        print(f"  통합 그리드 -> {out_path}")

    # 미리보기용 (2열 그리드)
    window_name = f"{num_channels}ch Preview (q: quit)"
    cv2.namedWindow(window_name, cv2.WINDOW_NORMAL)
    cv2.resizeWindow(window_name, PREVIEW_W * cols, PREVIEW_H * rows)

    start_time = time.time()
    frame_count = 0

    try:
        while True:
            frames = []
            all_ok = True
            for cap in caps:
                ret, frame = cap.read()
                if not ret or frame is None:
                    all_ok = False
                    break
                frames.append(frame_to_bgr(frame))

            if not all_ok or len(frames) != num_channels:
                print("\n⚠️ 프레임 읽기 실패")
                break

            # 2열 그리드 구성 (미리보기 및 통합 녹화용)
            small = [cv2.resize(f, (PREVIEW_W, PREVIEW_H)) for f in frames]
            if num_channels == 1:
                grid = small[0].copy()
            else:
                row_list = []
                for r in range(rows):
                    start = r * cols
                    end = min(start + cols, num_channels)
                    row_frames = small[start:end]
                    if len(row_frames) < cols:
                        row_frames += [np.zeros((PREVIEW_H, PREVIEW_W, 3), dtype=np.uint8)] * (cols - len(row_frames))
                    row_list.append(np.hstack(row_frames))
                grid = np.vstack(row_list).copy()
            for i in range(num_channels):
                x = (i % cols) * PREVIEW_W
                y = (i // cols) * PREVIEW_H
                cv2.putText(grid, f"Video{i}", (x + 10, y + 40),
                            cv2.FONT_HERSHEY_SIMPLEX, 1.2, (0, 255, 0), 2)

            if not preview_only:
                if combined_mode:
                    writers[0].write(grid)
                else:
                    for i, wr in enumerate(writers):
                        wr.write(frames[i])

            frame_count += 1
            cv2.imshow(window_name, grid)

            if duration_sec is not None and (time.time() - start_time) >= duration_sec:
                print(f"\n{duration_sec}초 도달, 종료")
                break

            if duration_sec is None and stdin_ready():
                print("\n'q' 입력, 종료")
                break

            key = cv2.waitKey(1) & 0xFF
            if key == ord('q'):
                print("\n'q' 키로 종료")
                break
    except KeyboardInterrupt:
        print("\nCtrl+C, 종료")

    for cap in caps:
        cap.release()
    for wr in writers:
        wr.release()
    cv2.destroyAllWindows()

    elapsed = time.time() - start_time
    print(f"\n✅ 완료: {frame_count} 프레임, 약 {elapsed:.1f}초")
    if not preview_only:
        if combined_mode:
            print(f"   파일: {out_dir}/combined.avi")
        else:
            print(f"   파일: {out_dir}/cam0.avi ~ cam{num_channels - 1}.avi")

if __name__ == "__main__":
    main()
