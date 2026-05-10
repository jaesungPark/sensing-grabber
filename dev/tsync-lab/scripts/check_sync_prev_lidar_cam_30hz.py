#!/usr/bin/env python3
"""
ROS2 bag: /rslidar_points, /camera0/image_raw
cam 시각에 대해 **정렬 전체** lidar_times + bisect: prev_lidar, dt_ms = (cam - prev) * 1000.
동일 stamp가 여럿이면 `bisect_right-1`은 그 블록 끝 = 그 시각.

30/10Hz: cam 간격, lidar unique, cam·lidar 범위(첫/끝)·고유 `prev` 개수 요약.
`prev`가 1~2가지만: stamp 중복 또는 time base/동기 이슈 가능.
"""
from __future__ import annotations

import argparse
import bisect
import statistics
from pathlib import Path

from rosbags.highlevel import AnyReader
from rosbags.typesys import Stores, get_typestore


def stamp_to_sec(s) -> float:
    return float(s.sec) + float(s.nanosec) * 1e-9


def cam_inter_frame_ms(cam_times: list[float]) -> dict:
    if len(cam_times) < 2:
        return {}
    d = [(cam_times[i + 1] - cam_times[i]) * 1000.0 for i in range(len(cam_times) - 1)]
    return {
        "n": len(d),
        "min": min(d),
        "max": max(d),
        "median": statistics.median(d),
        "mean": statistics.mean(d),
    }


def main() -> int:
    p = argparse.ArgumentParser(
        description="Per cam: dt_ms = cam - prev_lidar (bisect); 30+10Hz sanity"
    )
    p.add_argument("bag", nargs="?", type=Path, default=Path("/home/nx/bags/sync_check10"))
    p.add_argument("--max-print", type=int, default=30, help="상세 맨 앞 n개 (0=생략)")
    p.add_argument("--cam-fps", type=float, default=30.0)
    p.add_argument("--lidar-fps", type=float, default=10.0)
    p.add_argument("--cam-dt-tol-ms", type=float, default=4.0)
    args = p.parse_args()
    if not args.bag.is_dir():
        raise SystemExit(f"bag 없음: {args.bag}")

    typestore = get_typestore(Stores.ROS2_HUMBLE)
    lidar_times: list[float] = []
    cam_times: list[float] = []
    with AnyReader([args.bag], default_typestore=typestore) as reader:
        for conn, _t, raw in reader.messages():
            if conn.topic == "/rslidar_points":
                msg = reader.deserialize(raw, conn.msgtype)
                lidar_times.append(stamp_to_sec(msg.header.stamp))
            elif conn.topic == "/camera0/image_raw":
                msg = reader.deserialize(raw, conn.msgtype)
                cam_times.append(stamp_to_sec(msg.header.stamp))

    lidar_times.sort()
    cam_times.sort()
    n_l, n_c = len(lidar_times), len(cam_times)
    n_l_uq = len(set(lidar_times))
    ex = 1000.0 / args.cam_fps
    t_l = 1000.0 / args.lidar_fps
    exp_cpl = args.cam_fps / args.lidar_fps

    if not lidar_times or not cam_times:
        print("lidar, camera 둘 다 있어야 합니다.")
        return 1

    print(
        f"lidar: {n_l} ({n_l_uq} unique)  camera: {n_c}\n"
        f"  기대: cam {args.cam_fps}Hz(Δ~{ex:.2f}ms), lidar {args.lidar_fps}Hz(Δ~{t_l:.0f}ms), ~{exp_cpl:.1f} cams / lidar"
    )
    if n_l > n_l_uq:
        print(
            f"  경고: lidar **중복** stamp {n_l - n_l_uq}건. prev_lidar **한 값** 반복 가능"
        )

    ifs = cam_inter_frame_ms(cam_times)
    if ifs and n_c > 1:
        in_tol = sum(
            1
            for i in range(n_c - 1)
            if abs((cam_times[i + 1] - cam_times[i]) * 1000.0 - ex) <= args.cam_dt_tol_ms
        )
        r = 100.0 * in_tol / (n_c - 1)
        print(
            f"  cam 연속 Δt: min={ifs['min']:.2f} med={ifs['median']:.2f} max={ifs['max']:.2f} | "
            f"기대 {ex:.2f}±{args.cam_dt_tol_ms}ms: {r:.0f}%"
        )

    print(
        f"  time range: cam {cam_times[0]:.6f}..{cam_times[-1]:.6f}  |  "
        f"lidar {lidar_times[0]:.6f}..{lidar_times[-1]:.6f}"
    )
    if cam_times[0] < lidar_times[0]:
        print(
            f"  경고: **첫** cam **첫** lidar **보다** 앞 → 직전 lidar **불**가(스킵) 또는 `prev`가 **첫** 쪽"
        )

    dt_ms_list: list[float] = []
    prevs: list[float] = []
    n_skip = 0
    for ct in cam_times:
        j = bisect.bisect_right(lidar_times, ct) - 1
        if j < 0:
            n_skip += 1
            continue
        lt = lidar_times[j]
        prevs.append(lt)
        dt_ms_list.append((ct - lt) * 1000.0)
    if n_skip:
        print(f"  bisect: cam < min(lidar) **스킵** {n_skip}개")

    if not dt_ms_list:
        print("유효한 (cam, prev_lidar) 쌍이 없습니다.")
        return 1

    n_prev_uq = len(set(prevs))
    if args.max_print and args.max_print > 0:
        n_out = 0
        for ct in cam_times:
            j = bisect.bisect_right(lidar_times, ct) - 1
            if j < 0:
                continue
            lt = lidar_times[j]
            print(f"cam {ct:.6f}  prev_lidar {lt:.6f}  dt_ms {(ct - lt) * 1000.0:.3f}")
            n_out += 1
            if n_out >= args.max_print:
                break
        if n_c > n_out:
            print(f"... (아래 {n_c - n_out} cam 미출력)")

    st = (
        f"stdev={statistics.stdev(dt_ms_list) if len(dt_ms_list) > 1 else 0.0:.3f}"
    )
    print(
        f"dt_ms (cam - prev_lidar, full+bisect): min={min(dt_ms_list):.3f}  max={max(dt_ms_list):.3f}  "
        f"mean={statistics.mean(dt_ms_list):.3f}  {st}  n={len(dt_ms_list)}  **고유 prev: {n_prev_uq}**"
    )
    if n_prev_uq <= 3 and len(dt_ms_list) > 10:
        print(
            f"  힌트: `prev` 고유 {n_prev_uq} → bag의 lidar **header.stamp** (중복·NTP) 또는 **시간** 동기를 점검"
        )
    if n_c >= 2 and n_l_uq >= 2 and cam_times[0] < cam_times[-1]:
        sc = (cam_times[-1] - cam_times[0]) * args.lidar_fps
        print(f"  (참) cam window * lidar_Hz ≈{sc:.1f} (대략 **스핀** 수, 실 unique {n_l_uq})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
