#!/usr/bin/env python3
"""
OpenCV CPU vs CUDA resize 마이크로벤치 (venv에서 실험하기 좋음).

  python3 -m venv .venv && . .venv/bin/activate
  pip install numpy opencv-python          # CPU 전용
  # CUDA OpenCV는 별도 빌드 휠 또는 소스 빌드 후 같은 venv에 설치해야 함.

예:
  ./scripts/microbench_opencv_resize.py --iterations 200
  ./scripts/microbench_opencv_resize.py --width 1920 --height 1536 --out-w 960 --out-h 544
"""
from __future__ import annotations

import argparse
import sys
import time


def main() -> int:
    p = argparse.ArgumentParser(description="OpenCV resize CPU vs CUDA microbenchmark")
    p.add_argument("--width", type=int, default=1920)
    p.add_argument("--height", type=int, default=1536)
    p.add_argument("--out-w", type=int, default=960)
    p.add_argument("--out-h", type=int, default=544)
    p.add_argument("--iterations", type=int, default=100)
    args = p.parse_args()

    try:
        import cv2
        import numpy as np
    except ImportError:
        print("opencv-python 및 numpy가 필요합니다.", file=sys.stderr)
        return 1

    rng = np.random.default_rng(0)
    frame = rng.integers(0, 256, size=(args.height, args.width, 3), dtype=np.uint8)
    out_size = (args.out_w, args.out_h)

    # --- CPU ---
    t0 = time.perf_counter()
    for _ in range(args.iterations):
        cv2.resize(frame, out_size, interpolation=cv2.INTER_LINEAR)
    cpu_sec = time.perf_counter() - t0
    cpu_ms = 1000.0 * cpu_sec / args.iterations

    print(f"OpenCV {cv2.__version__}")
    print(f"입력 {args.width}x{args.height} -> 출력 {args.out_w}x{args.out_h}, iterations={args.iterations}")
    print(f"CPU cv2.resize (INTER_LINEAR): {cpu_ms:.3f} ms/iter ({args.iterations / cpu_sec:.1f} iter/s)")

    # --- CUDA (모듈 있을 때만) ---
    if not hasattr(cv2, "cuda") or not cv2.cuda.getCudaEnabledDeviceCount():
        print("CUDA OpenCV 없음: cv2.cuda 미가용 (venv에 CUDA 빌드 OpenCV 설치 시 재실행)")
        return 0

    stream = cv2.cuda.Stream()
    g_src = cv2.cuda_GpuMat()
    g_dst = cv2.cuda_GpuMat()
    g_src.upload(frame, stream=stream)
    stream.waitForCompletion()

    # 워밍업
    for _ in range(10):
        cv2.cuda.resize(g_src, out_size, dst=g_dst, interpolation=cv2.INTER_LINEAR, stream=stream)
    stream.waitForCompletion()

    t0 = time.perf_counter()
    for _ in range(args.iterations):
        cv2.cuda.resize(g_src, out_size, dst=g_dst, interpolation=cv2.INTER_LINEAR, stream=stream)
    stream.waitForCompletion()
    cuda_resize_sec = time.perf_counter() - t0

    out_cpu = np.empty((args.out_h, args.out_w, 3), dtype=np.uint8)
    t0 = time.perf_counter()
    for _ in range(args.iterations):
        g_dst.download(out_cpu, stream=stream)
    stream.waitForCompletion()
    download_sec = time.perf_counter() - t0

    r_ms = 1000.0 * cuda_resize_sec / args.iterations
    d_ms = 1000.0 * download_sec / args.iterations
    print(f"CUDA resize only:           {r_ms:.3f} ms/iter")
    print(f"CUDA download(GpuMat->CPU): {d_ms:.3f} ms/iter")
    print(f"CUDA resize+download:       {r_ms + d_ms:.3f} ms/iter (ROS BGR 발행 시 유사 비용 참고)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
