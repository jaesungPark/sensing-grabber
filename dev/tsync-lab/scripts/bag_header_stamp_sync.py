#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
Offline bag: compare sensor_msgs/Image vs PointCloud2 header.stamp
(dev/23: nearest, prev_lidar). Requires ROS2: source /opt/ros/<distro>/setup.bash

Example:
  cd ~/bags
  source /opt/ros/humble/setup.bash
  python3 /path/to/bag_header_stamp_sync.py --bag session_01 \\
    --camera /camera0/image_raw --lidar /rslidar_points --mode both
"""

from __future__ import annotations

import argparse
import bisect
import os
import statistics
import sys
from typing import List, Tuple


def _stamp_to_ns(stamp) -> int:
    return int(stamp.sec) * 1_000_000_000 + int(stamp.nanosec)


def _read_next_unwrap(reader):
    r = reader.read_next()
    if isinstance(r, tuple) and len(r) == 3:
        a, b, c = r
        if isinstance(a, str) and isinstance(b, (bytes, bytearray)):
            return a, b, c
        if isinstance(b, str) and isinstance(a, (bytes, bytearray)):
            return b, a, c
        return a, b, c
    tname = getattr(r, "topic_name", None) or getattr(r, "topic", None)
    data = getattr(r, "serialized_data", None) or getattr(r, "data", None)
    if tname is None or data is None:
        raise RuntimeError(f"Unexpected read_next() return: {type(r)!r} {r!r}")
    return tname, data, None


def _collect_stamps(
    bag_uri: str, camera_topic: str, lidar_topic: str, storage_id: str
) -> Tuple[List[int], List[int], dict]:
    import rosbag2_py
    from rclpy.serialization import deserialize_message
    from rosidl_runtime_py.utilities import get_message

    if not os.path.isdir(bag_uri):
        print(
            f"Bag path must be a rosbag2 *directory* (with metadata and db3/mcap): {bag_uri}",
            file=sys.stderr,
        )
        sys.exit(2)

    storage = rosbag2_py.StorageOptions(uri=os.path.abspath(bag_uri), storage_id=storage_id)
    converter = rosbag2_py.ConverterOptions(
        input_serialization_format="cdr",
        output_serialization_format="cdr",
    )
    reader = rosbag2_py.SequentialReader()
    reader.open(storage, converter)

    cam_ns: List[int] = []
    lid_ns: List[int] = []
    topic_types: dict = {}

    try:
        topics = reader.get_all_topics_and_types()
    except Exception:
        topics = None
    if topics is not None:
        for t in topics:
            if isinstance(t, dict):
                topic_types[t["name"]] = t.get("type", "sensor_msgs/msg/Image")
            else:
                topic_types[t.name] = t.type

    type_img = "sensor_msgs/msg/Image"
    type_pc2 = "sensor_msgs/msg/PointCloud2"
    for topic, fallback in ((camera_topic, type_img), (lidar_topic, type_pc2)):
        if topic not in topic_types:
            topic_types[topic] = fallback
    msg_type_img = get_message(topic_types.get(camera_topic, type_img))
    msg_type_lidar = get_message(topic_types.get(lidar_topic, type_pc2))

    while reader.has_next():
        topic, data, _bag_ts = _read_next_unwrap(reader)
        if topic == camera_topic:
            m = deserialize_message(data, msg_type_img)
            cam_ns.append(_stamp_to_ns(m.header.stamp))
        elif topic == lidar_topic:
            m = deserialize_message(data, msg_type_lidar)
            lid_ns.append(_stamp_to_ns(m.header.stamp))

    cam_ns.sort()
    lid_ns.sort()
    meta = {"n_camera": len(cam_ns), "n_lidar": len(lid_ns)}
    return cam_ns, lid_ns, meta


def _nearest_deltas_ms(cam_ns: List[int], lid_ns: List[int]) -> List[float]:
    """delta = t_c - t_l, where t_l minimizes |t_c - t_l| (nearest lidar stamp)."""
    if not cam_ns or not lid_ns:
        return []
    out: List[float] = []
    for t_c in cam_ns:
        i = bisect.bisect_left(lid_ns, t_c)
        cands: List[int] = []
        if i < len(lid_ns):
            cands.append(lid_ns[i])
        if i > 0:
            cands.append(lid_ns[i - 1])
        t_l = min(cands, key=lambda tl: abs(t_c - tl))
        out.append((t_c - t_l) / 1e6)
    return out


def _prev_lidar_deltas_ms(cam_ns: List[int], lid_ns: List[int]) -> List[float]:
    """Per t_c: last lidar with t_l <= t_c. Omitted if none (first camera very early)."""
    if not cam_ns or not lid_ns:
        return []
    out: List[float] = []
    for t_c in cam_ns:
        j = bisect.bisect_right(lid_ns, t_c) - 1
        if j < 0:
            continue
        out.append((t_c - lid_ns[j]) / 1e6)
    return out


def _print_stats(name: str, deltas_ms: List[float]) -> None:
    if not deltas_ms:
        print(f"\n{name}: (no samples)")
        return
    s = sorted(deltas_ms)
    n = len(s)
    p50 = s[n // 2] if n % 2 == 1 else 0.5 * (s[n // 2 - 1] + s[n // 2])
    hi = max(0, min(n - 1, int(0.9 * (n - 1))))
    lo = max(0, min(n - 1, int(0.1 * (n - 1))))
    p10 = s[lo]
    p90 = s[hi]
    print(f"\n{name}  (N={n})")
    print(f"  min_ms:    {s[0]:.6f}")
    print(f"  max_ms:    {s[-1]:.6f}")
    print(f"  mean_ms:   {statistics.mean(s):.6f}")
    if n > 1:
        print(f"  stdev_ms:  {statistics.stdev(s):.6f}")
    else:
        print("  stdev_ms:  n/a")
    print(f"  p10_ms:    {p10:.6f}")
    print(f"  p50_ms:    {p50:.6f}")
    print(f"  p90_ms:    {p90:.6f}")


def main() -> int:
    p = argparse.ArgumentParser(description="header.stamp nearest / prev_lidar stats (dev/23)")
    p.add_argument(
        "--bag",
        required=True,
        help="Path to rosbag2 *directory* (e.g. ~/bags/session_01, not the .db3 file alone).",
    )
    p.add_argument("--camera", default="/camera0/image_raw", help="Image topic (default: %(default)s)")
    p.add_argument("--lidar", default="/rslidar_points", help="PointCloud2 topic (default: %(default)s)")
    p.add_argument(
        "--mode",
        choices=("nearest", "prev", "both"),
        default="both",
        help="nearest: min |t_c-t_l|; prev: t_c - last t_l with t_l<=t_c; both (default)",
    )
    p.add_argument(
        "--storage",
        default="sqlite3",
        help="rosbag2 storage_id (default sqlite3; use mcap for MCAP bags)",
    )
    args = p.parse_args()

    try:
        import rosbag2_py  # noqa: F401
    except ImportError:
        print("Error: rosbag2_py not found. source /opt/ros/<distro>/setup.bash and retry.", file=sys.stderr)
        return 1

    cam, lid, meta = _collect_stamps(args.bag, args.camera, args.lidar, args.storage)
    print(f"Bag: {os.path.abspath(args.bag)}")
    print(f"Topics: camera={args.camera!r} lidar={args.lidar!r}")
    print(f"Message counts: camera={meta['n_camera']} lidar={meta['n_lidar']}")
    if meta["n_camera"] == 0 or meta["n_lidar"] == 0:
        print("Not enough messages on one or both topics. Check --bag path and topic names.", file=sys.stderr)
        return 1

    if args.mode in ("nearest", "both"):
        d = _nearest_deltas_ms(cam, lid)
        _print_stats("delta_ms = t_c - t_l   [nearest: minimal |t_c - t_l| lidar per camera]", d)
    if args.mode in ("prev", "both"):
        d2 = _prev_lidar_deltas_ms(cam, lid)
        _print_stats("delta_ms = t_c - t_l   [prev: last lidar with t_l <= t_c]", d2)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
