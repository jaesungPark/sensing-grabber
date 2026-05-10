#!/usr/bin/env python3
"""
ROS2 bag: /rslidar_points, /camera0/image_raw
각 카메라 시각에 **고유** 라이다 header.stamp 중 nearest, delta_ms = (nearest - cam) * 1000.

30Hz(기본) 전제: 연속 cam Δt, lidar **unique** 수, 총 msg 대비 cam:lidar ≈3:1(10Hz+30Hz) 점검.
라이다 stamp가 341회 모두 같으면 unique=1 → nearest가 **한** 값에 고정(데이터·드라이버 점검).
"""
from __future__ import annotations

import argparse
import math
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
        description="Nearest **unique** lidar stamp per camera; 30Hz+10Hz bag sanity."
    )
    p.add_argument(
        "bag",
        nargs="?",
        type=Path,
        default=Path("/home/nx/bags/sync_check"),
    )
    p.add_argument("--max-print", type=int, default=30, help="상세 맨 앞 n개 cam (0=생략)")
    p.add_argument("--cam-fps", type=float, default=30.0, help="기대 카메라 FPS(검산)")
    p.add_argument("--lidar-fps", type=float, default=10.0, help="기대 라이다 Hz(검산)")
    p.add_argument(
        "--cam-dt-tol-ms",
        type=float,
        default=4.0,
        help="|측정 Δt - 1000/cam_fps| 가 이하인 비율(%)",
    )
    args = p.parse_args()
    bag_path: Path = args.bag
    if not bag_path.is_dir():
        raise SystemExit(f"bag 경로 없음: {bag_path}")

    typestore = get_typestore(Stores.ROS2_HUMBLE)
    lidar_times: list[float] = []
    cam_times: list[float] = []
    with AnyReader([bag_path], default_typestore=typestore) as reader:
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
    if not lidar_times or not cam_times:
        print("lidar, camera 둘 다 있어야 합니다.")
        return 1

    lidar_uniq = sorted(set(lidar_times))
    n_uq = len(lidar_uniq)
    dup = n_l - n_uq
    exp_cpl = args.cam_fps / args.lidar_fps
    t_cam = 1000.0 / args.cam_fps
    t_lid = 1000.0 / args.lidar_fps

    print(
        f"lidar: {n_l} msgs, {n_uq} unique stamp, camera: {n_c} msgs\n"
        f"  기대: ~{args.cam_fps}Hz(Δ≈{t_cam:.2f}ms), ~{args.lidar_fps}Hz(Δ≈{t_lid:.1f}ms), "
        f"~{exp_cpl:.1f} cams / lidar"
    )
    if dup:
        print(f"  경고: lidar **중복** stamp {dup}건 → unique nearest가 쏠릴 수 있음.")

    ifs = cam_inter_frame_ms(cam_times)
    if ifs and n_c > 1:
        ex = 1000.0 / args.cam_fps
        in_tol = sum(
            1
            for i in range(n_c - 1)
            if abs((cam_times[i + 1] - cam_times[i]) * 1000.0 - ex) <= args.cam_dt_tol_ms
        )
        r = 100.0 * in_tol / (n_c - 1)
        print(
            f"  cam 연속 Δt(ms): min={ifs['min']:.2f} med={ifs['median']:.2f} max={ifs['max']:.2f} | "
            f"기대 {ex:.2f}ms±{args.cam_dt_tol_ms}ms: {r:.0f}%"
        )

    deltas_ms: list[float] = []
    for ct in cam_times:
        bl = min(lidar_uniq, key=lambda lt: abs(lt - ct))
        deltas_ms.append((bl - ct) * 1000.0)

    if args.max_print and args.max_print > 0:
        for k in range(min(args.max_print, n_c)):
            ct = cam_times[k]
            bl = min(lidar_uniq, key=lambda lt: abs(lt - ct))
            print(
                f"cam {ct:.6f}  nearest_lidar(uq) {bl:.6f}  delta_ms {deltas_ms[k]:.3f}"
            )
        if n_c > args.max_print:
            print(f"... (+ {n_c - args.max_print} cams)")

    print(
        f"delta_ms( nearest_uq - cam ): min={min(deltas_ms):.3f}  max={max(deltas_ms):.3f}  "
        f"mean={statistics.mean(deltas_ms):.3f}  stdev={statistics.stdev(deltas_ms) if len(deltas_ms) > 1 else 0.0:.3f}"
    )
    if n_uq >= 2 and n_c >= 2:
        sp = cam_times[-1] - cam_times[0]
        n_exp = int(math.floor(sp * args.lidar_fps)) + 1
        print(
            f"  (참) cam window ≈{sp:.2f}s, {args.lidar_fps}Hz **대략** {n_exp} lidar 스핀(실 unique {n_uq})"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
