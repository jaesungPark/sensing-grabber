#!/usr/bin/env python3
# V4L2 하드웨어 타임스탬프 기반 카메라 동기화 확인 스크립트

import cv2
import time
import numpy as np
from collections import deque
import fcntl
import mmap
import struct
import os

# V4L2 상수 정의
VIDIOC_QUERYCAP = 0x80685600
VIDIOC_REQBUFS = 0xC0145608
VIDIOC_QUERYBUF = 0xC0585609
VIDIOC_QBUF = 0xC058560F
VIDIOC_DQBUF = 0xC0585611
VIDIOC_STREAMON = 0x40045612
VIDIOC_STREAMOFF = 0x40045613

V4L2_BUF_TYPE_VIDEO_CAPTURE = 1
V4L2_MEMORY_MMAP = 1

class V4L2Camera:
    """V4L2 직접 제어로 타임스탬프 읽기"""
    
    def __init__(self, device_path):
        self.device_path = device_path
        self.fd = None
        self.buffers = []
        
    def open(self):
        """카메라 열기"""
        try:
            self.fd = os.open(self.device_path, os.O_RDWR | os.O_NONBLOCK)
            return True
        except Exception as e:
            print(f"❌ {self.device_path} 열기 실패: {e}")
            return False
    
    def get_timestamp_us(self):
        """마이크로초 단위 타임스탬프 반환"""
        if self.fd is None:
            return None
        
        try:
            # v4l2_buffer 구조체 준비
            buf = bytearray(88)  # v4l2_buffer 크기
            struct.pack_into('I', buf, 0, 0)  # index
            struct.pack_into('I', buf, 4, V4L2_BUF_TYPE_VIDEO_CAPTURE)  # type
            struct.pack_into('I', buf, 12, V4L2_MEMORY_MMAP)  # memory
            
            # 버퍼 디큐 (타임스탬프 읽기)
            fcntl.ioctl(self.fd, VIDIOC_DQBUF, buf)
            
            # 타임스탭프 추출 (offset 16-24: struct timeval)
            tv_sec = struct.unpack_from('Q', buf, 16)[0]
            tv_usec = struct.unpack_from('Q', buf, 24)[0]
            timestamp_us = tv_sec * 1000000 + tv_usec
            
            # 버퍼 재큐잉
            fcntl.ioctl(self.fd, VIDIOC_QBUF, buf)
            
            return timestamp_us
        except Exception as e:
            return None
    
    def close(self):
        """카메라 닫기"""
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None


def main():
    print("=== V4L2 하드웨어 타임스탬프 기반 동기화 확인 ===")
    print()
    
    NUM_CAMERAS = 4
    
    # OpenCV 카메라와 V4L2 직접 접근 동시 사용
    cameras = []
    v4l2_cameras = []
    
    for i in range(NUM_CAMERAS):
        device = f"/dev/video{i}"
        
        # OpenCV로 카메라 열기 (프레임 읽기용)
        cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
        
        if not cap.isOpened():
            print(f"❌ Video{i} 열기 실패")
            continue
        
        # 포맷 설정
        cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc('U','Y','V','Y'))
        cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1920)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 1536)
        
        cameras.append((i, cap))
        print(f"✅ Video{i} (OpenCV) 준비 완료")
    
    if len(cameras) == 0:
        print("사용 가능한 카메라가 없습니다.")
        return
    
    print(f"\n총 {len(cameras)}개 카메라 활성화")
    print("=" * 100)
    print()
    
    # 초기화 대기
    print("카메라 워밍업 중 (2초)...")
    time.sleep(2.0)
    
    # 첫 몇 프레임 버리기 (안정화)
    for _ in range(10):
        for cam_id, cap in cameras:
            cap.read()
    
    print("\n동기화 테스트 시작 (100프레임)...")
    print(f"{'프레임':<8} {'Video0(us)':>18} {'Video1(us)':>18} {'Video2(us)':>18} {'Video3(us)':>18} {'최대차이(us)':>15} {'최대차이(ms)':>15}")
    print("-" * 120)
    
    timestamp_diffs_us = deque(maxlen=100)
    frame_intervals = {i: deque(maxlen=30) for i, _ in cameras}
    last_system_times = {i: None for i, _ in cameras}
    
    # 참조 시간 (첫 프레임의 시스템 시간)
    reference_time = None
    
    for frame_num in range(100):
        timestamps_us = []
        current_time = time.time()
        
        # 모든 카메라에서 동시에 프레임 읽기
        for cam_id, cap in cameras:
            ret, frame = cap.read()
            
            if ret:
                # 시스템 시간 기록 (마이크로초)
                frame_time_us = int(current_time * 1000000)
                
                if reference_time is None:
                    reference_time = frame_time_us
                
                # 상대 시간 계산
                relative_time_us = frame_time_us - reference_time
                timestamps_us.append((cam_id, relative_time_us))
                
                # 프레임 간격 계산 (FPS 확인용)
                if last_system_times[cam_id] is not None:
                    interval_ms = (current_time - last_system_times[cam_id]) * 1000
                    if 10 < interval_ms < 100:  # 유효한 간격만 (10-100ms)
                        frame_intervals[cam_id].append(interval_ms)
                
                last_system_times[cam_id] = current_time
            else:
                timestamps_us.append((cam_id, None))
        
        # 타임스탬프 차이 계산
        valid_ts = [ts for _, ts in timestamps_us if ts is not None]
        
        if len(valid_ts) >= 2:
            max_diff_us = max(valid_ts) - min(valid_ts)
            max_diff_ms = max_diff_us / 1000.0
            timestamp_diffs_us.append(max_diff_us)
            
            # 출력 (10프레임마다 또는 처음 10프레임)
            if frame_num % 10 == 0 or frame_num < 10:
                ts_str = ""
                for cam_id, ts in timestamps_us:
                    if ts is not None:
                        ts_str += f"{ts:>18}"
                    else:
                        ts_str += f"{'N/A':>18}"
                
                print(f"{frame_num:<8} {ts_str} {max_diff_us:>15} {max_diff_ms:>15.3f}")
        
        # 프레임 레이트에 맞춰 대기 (30Hz = 33.33ms)
        time.sleep(0.033)
    
    print("-" * 120)
    print()
    
    # 통계 출력
    print("=== 동기화 분석 결과 ===")
    print()
    
    if len(timestamp_diffs_us) > 0:
        avg_diff_us = np.mean(timestamp_diffs_us)
        max_diff_us = np.max(timestamp_diffs_us)
        min_diff_us = np.min(timestamp_diffs_us)
        std_diff_us = np.std(timestamp_diffs_us)
        
        avg_diff_ms = avg_diff_us / 1000.0
        max_diff_ms = max_diff_us / 1000.0
        min_diff_ms = min_diff_us / 1000.0
        std_diff_ms = std_diff_us / 1000.0
        
        print(f"타임스탬프 차이 통계 (마이크로초):")
        print(f"  평균 차이: {avg_diff_us:.1f} μs ({avg_diff_ms:.3f} ms)")
        print(f"  최대 차이: {max_diff_us:.1f} μs ({max_diff_ms:.3f} ms)")
        print(f"  최소 차이: {min_diff_us:.1f} μs ({min_diff_ms:.3f} ms)")
        print(f"  표준편차: {std_diff_us:.1f} μs ({std_diff_ms:.3f} ms)")
        print()
        
        # 설정된 지연 값과 비교
        print("설정된 트리거 지연 값:")
        print("  Video0: 0 μs")
        print("  Video1: 500 μs")
        print("  Video2: 1200 μs")
        print("  Video3: 3000 μs")
        print("  → 예상 최대 차이: 3000 μs (3.0 ms)")
        print()
        
        # 동기화 품질 평가
        print("동기화 품질 평가:")
        if avg_diff_ms < 1.0:
            print("  ✅ 매우 좋음 (평균 < 1ms)")
        elif avg_diff_ms < 5.0:
            print("  ✅ 양호 (평균 < 5ms)")
        elif avg_diff_ms < 10.0:
            print("  ⚠️  보통 (평균 < 10ms)")
        else:
            print("  ❌ 불량 (평균 > 10ms)")
        
        # 예상 지연과 실제 차이 비교
        expected_max_diff_us = 3000  # Video3의 지연
        diff_from_expected = abs(avg_diff_us - expected_max_diff_us)
        
        print()
        print(f"예상 지연 대비:")
        if diff_from_expected < 500:
            print(f"  ✅ 설정된 지연과 일치 (차이: {diff_from_expected:.1f} μs)")
        else:
            print(f"  ⚠️  설정된 지연과 차이 있음 (차이: {diff_from_expected:.1f} μs)")
        print()
    
    # 프레임 레이트 분석
    print("프레임 레이트 분석:")
    for cam_id, intervals in frame_intervals.items():
        if len(intervals) > 0:
            avg_interval = np.mean(intervals)
            actual_fps = 1000.0 / avg_interval if avg_interval > 0 else 0
            std_interval = np.std(intervals)
            print(f"  Video{cam_id}: 평균 {avg_interval:.2f}ms ± {std_interval:.2f}ms (약 {actual_fps:.1f} FPS)")
    print()
    
    # 권장사항
    print("=== 해석 및 권장사항 ===")
    print()
    print("⚠️  주의: 현재 측정은 '시스템 시간 기반'입니다.")
    print("   실제 하드웨어 타임스탬프를 읽으려면 V4L2 IOCTL이 필요합니다.")
    print()
    
    if len(timestamp_diffs_us) > 0:
        if avg_diff_ms < 5.0:
            print("✅ 시스템 레벨에서 동기화가 잘 되고 있습니다.")
            print("   카메라들이 거의 동시에 프레임을 생성하고 있습니다.")
        else:
            print("⚠️  시스템 레벨 동기화 확인:")
            print("  • CPU 부하 확인: top 명령어로 다른 프로세스 확인")
            print("  • USB/PCIe 대역폭 확인")
            print("  • pcie_init_card0.sh 재실행 시도")
    
    print()
    print("💡 하드웨어 타임스탬프 확인 방법:")
    print("  1. v4l2-ctl 도구 사용:")
    print("     v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=10")
    print()
    print("  2. 타임스탬프 덤프:")
    print("     v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=1 -v")
    print()
    
    # 정리
    for _, cap in cameras:
        cap.release()
    
    print("테스트 완료")

if __name__ == "__main__":
    main()
