#!/usr/bin/env python3
"""
오프라인 bag: 겹침 구간에서 (nearest_lidar_stamp - cam_stamp) 초의 중앙값을 추정한다.

`stamp_offset_republisher.py` 에 **카메라**에 넣을 `stamp_offset_sec` 후보로 쓰기:
  - 해석: 같은 물리 시각에 가깝다면, 카메라 stamp를 **+median 초** 하면
    nearest 라이다 stamp에 **수치상** 가까워진다(퓨전에서 nearest 매칭 검증용).

겹침: cam_stamp 가 [lidar_min, lidar_max] 안에 있는 프레임만 사용(꼬리 제외).

  python3 estimate_stamp_offset_from_bag.py /path/to/bag_dir

옵션: --cam-topic, --lidar-topic (기본 /camera0/image_raw, /rslidar_points)
"""
from __future__ import annotations

import argparse
import statistics
from pathlib import Path

from rosbags.highlevel import AnyReader
from rosbags.typesys import Stores, get_typestore


def stamp_to_sec(s) -> float:
    return float(s.sec) + float(s.nanosec) * 1e-9


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("bag", type=Path, help="rosbag2 디렉터리")
    p.add_argument("--cam-topic", default="/camera0/image_raw")
    p.add_argument("--lidar-topic", default="/rslidar_points")
    args = p.parse_args()
    if not args.bag.is_dir():
        print(f"bag 없음: {args.bag}", file=__import__("sys").stderr)
        return 1

    typestore = get_typestore(Stores.ROS2_HUMBLE)
    lidar_times: list[float] = []
    cam_times: list[float] = []

    with AnyReader([args.bag], default_typestore=typestore) as reader:
        for conn, _t, raw in reader.messages():
            if conn.topic == args.lidar_topic:
                msg = reader.deserialize(raw, conn.msgtype)
                lidar_times.append(stamp_to_sec(msg.header.stamp))
            elif conn.topic == args.cam_topic:
                msg = reader.deserialize(raw, conn.msgtype)
                cam_times.append(stamp_to_sec(msg.header.stamp))

    lidar_times.sort()
    cam_times.sort()
    if not lidar_times or not cam_times:
        print("카메라 또는 라이다 메시지가 없습니다.")
        return 1

    l0, l1 = lidar_times[0], lidar_times[-1]
    # 겹침: 라이다 구간 안의 카메라만
    overlap = [c for c in cam_times if l0 <= c <= l1]
    if len(overlap) < 2:
        print(
            f"겹침 구간 샘플 부족 (cam in [lidar_min,lidar_max]): n={len(overlap)}. "
            f"lidar [{l0:.6f},{l1:.6f}], cam [{cam_times[0]:.6f},{cam_times[-1]:.6f}]"
        )
        return 1

    lidar_uniq = sorted(set(lidar_times))
    deltas: list[float] = []
    for c in overlap:
        nearest = min(lidar_uniq, key=lambda lt: abs(lt - c))
        deltas.append(nearest - c)  # seconds; positive => lidar stamp numerically after cam

    med = statistics.median(deltas)
    mn = min(deltas)
    mx = max(deltas)
    mean = statistics.mean(deltas)
    st = statistics.stdev(deltas) if len(deltas) > 1 else 0.0

    print(f"bag: {args.bag}")
    print(f"overlap cams: {len(overlap)} / {len(cam_times)} (lidar span [{l0:.6f}, {l1:.6f}])")
    print(f"(nearest_lidar - cam) [s]: min={mn:.6f}  max={mx:.6f}  mean={mean:.6f}  stdev={st:.6f}")
    print(f"**median (카메라에 더할 stamp_offset_sec 후보):** {med:.9f}")
    print()
    print("런타임 예 (카메라만 보정):")
    print(
        f"  python3 .../stamp_offset_republisher.py --ros-args \\\n"
        f"    -p stamp_offset_sec:={med:.9f} \\\n"
        f"    -p image_input:=/camera0/image_raw \\\n"
        f"    -p image_output:=/camera0/image_raw_stamp_adj"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
