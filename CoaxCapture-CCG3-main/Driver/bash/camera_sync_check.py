#!/usr/bin/env python3
# 카메라 타임스탬프 기반 동기화 확인 스크립트

import cv2
import time
import numpy as np
from collections import deque

# 카메라 설정
WIDTH = 1920
HEIGHT = 1536
NUM_CAMERAS = 3  # 연결된 카메라 수 (Video0,1,2만 사용 시 3)

def get_frame_timestamp(cap):
    """프레임의 타임스탬프를 가져옴 (마이크로초 단위)"""
    # V4L2 타임스탬프 읽기 시도
    timestamp = cap.get(cv2.CAP_PROP_POS_MSEC)
    return timestamp

def main():
    print("=== 카메라 동기화 확인 테스트 ===")
    print(f"테스트 카메라 수: {NUM_CAMERAS}")
    print()
    
    # 카메라 열기
    cameras = []
    for i in range(NUM_CAMERAS):
        device = f"/dev/video{i}"
        cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
        
        if not cap.isOpened():
            print(f"❌ Video{i} 열기 실패")
            continue
        
        # 포맷 설정
        cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
        cap.set(cv2.CAP_PROP_FRAME_WIDTH, WIDTH)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT, HEIGHT)
        
        cameras.append((i, cap))
        print(f"✅ Video{i} 준비 완료")
    
    if len(cameras) == 0:
        print("사용 가능한 카메라가 없습니다.")
        return
    
    print(f"\n총 {len(cameras)}개 카메라 활성화")
    print("=" * 70)
    print()
    
    # 초기화 대기
    time.sleep(1.0)
    
    # 동기화 테스트 (100프레임)
    print("동기화 테스트 시작 (100프레임)...")
    header_parts = [f"{'프레임':<8}"] + [f"{'Video'+str(i):>15}" for i in range(NUM_CAMERAS)] + [f"{'최대차이(ms)':>15}"]
    print(" ".join(header_parts))
    print("-" * (8 + (15 + 1) * (NUM_CAMERAS + 1)))
    
    timestamp_diffs = deque(maxlen=100)
    frame_intervals = {i: deque(maxlen=30) for i, _ in cameras}
    last_timestamps = {i: None for i, _ in cameras}
    
    for frame_num in range(100):
        timestamps = []
        system_time = time.time() * 1000  # ms
        
        # 모든 카메라에서 프레임 읽기
        for cam_id, cap in cameras:
            ret, frame = cap.read()
            if ret:
                # 타임스탬프 가져오기
                ts = cap.get(cv2.CAP_PROP_POS_MSEC)
                timestamps.append((cam_id, ts))
                
                # 프레임 간격 계산
                if last_timestamps[cam_id] is not None:
                    interval = ts - last_timestamps[cam_id]
                    if interval > 0:  # 유효한 간격만
                        frame_intervals[cam_id].append(interval)
                last_timestamps[cam_id] = ts
            else:
                timestamps.append((cam_id, None))
        
        # 타임스탬프 차이 계산
        valid_ts = [ts for _, ts in timestamps if ts is not None]
        
        if len(valid_ts) >= 2:
            max_diff = max(valid_ts) - min(valid_ts)
            timestamp_diffs.append(max_diff)
            
            # 출력 (10프레임마다)
            if frame_num % 10 == 0 or frame_num < 10:
                ts_str = ""
                for cam_id, ts in timestamps:
                    if ts is not None:
                        ts_str += f"{ts:>15.3f}"
                    else:
                        ts_str += f"{'N/A':>15}"
                
                print(f"{frame_num:<8} {ts_str} {max_diff:>15.3f}")
        
        # 30Hz 기준으로 대기
        time.sleep(0.033)
    
    print("-" * 90)
    print()
    
    # 통계 출력
    print("=== 동기화 분석 결과 ===")
    print()
    
    if len(timestamp_diffs) > 0:
        avg_diff = np.mean(timestamp_diffs)
        max_diff = np.max(timestamp_diffs)
        min_diff = np.min(timestamp_diffs)
        std_diff = np.std(timestamp_diffs)
        
        print(f"타임스탬프 차이 통계:")
        print(f"  평균 차이: {avg_diff:.3f} ms")
        print(f"  최대 차이: {max_diff:.3f} ms")
        print(f"  최소 차이: {min_diff:.3f} ms")
        print(f"  표준편차: {std_diff:.3f} ms")
        print()
        
        # 동기화 품질 평가
        if avg_diff < 1.0:
            print("✅ 동기화 상태: 매우 좋음 (< 1ms)")
        elif avg_diff < 5.0:
            print("✅ 동기화 상태: 양호 (< 5ms)")
        elif avg_diff < 10.0:
            print("⚠️  동기화 상태: 보통 (< 10ms)")
        else:
            print("❌ 동기화 상태: 불량 (> 10ms)")
        print()
    
    # 프레임 레이트 분석
    print("프레임 간격 분석 (실제 FPS):")
    for cam_id, intervals in frame_intervals.items():
        if len(intervals) > 0:
            avg_interval = np.mean(intervals)
            actual_fps = 1000.0 / avg_interval if avg_interval > 0 else 0
            print(f"  Video{cam_id}: 평균 {avg_interval:.2f}ms 간격 (약 {actual_fps:.1f} FPS)")
    print()
    
    # 권장사항
    print("=== 권장사항 ===")
    if len(timestamp_diffs) > 0 and avg_diff > 5.0:
        print("⚠️  타임스탬프 차이가 큽니다. 다음을 확인하세요:")
        print("  1. pcie_init_card0.sh에서 camera_inner_output_fps 설정 확인")
        print("  2. 모든 카메라의 해상도가 동일한지 확인")
        print("  3. camera_triger_delay 값으로 미세 조정 고려")
        print("  4. 시스템 부하가 높지 않은지 확인 (top 명령어)")
    else:
        print("✅ 동기화가 잘 되고 있습니다!")
    
    # 정리
    for _, cap in cameras:
        cap.release()
    
    print("\n테스트 완료")

if __name__ == "__main__":
    main()
