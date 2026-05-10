#!/usr/bin/env python3
"""
ROS2 bag: PointCloud2 header.stamp vs bag writer timestamp + inter-frame deltas.

Use case (checklist step 3): see whether lidar ``header.stamp`` tracks Unix epoch
or a small MSOP/UTC fragment (RoboSense ``rslidar_sdk`` often puts ``msop_utc_s``
into ``stamp.sec``), and whether recording intervals match header deltas.

Requires: source /opt/ros/<distro>/setup.bash (rosbag2_py, sensor_msgs).

Example (run from **sensing-grabber repo root**, not from ``robosense_ws``)::

  cd ~/works/sensing-grabber
  source /opt/ros/humble/setup.bash
  python3 dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py \\
    --bag ~/bags/my_session --topic /rslidar_points --storage sqlite3

From ``robosense_ws`` subfolder use ``../dev/tsync-lab/scripts/...``.
"""

from __future__ import annotations

import argparse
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
    bag_ts = getattr(r, "time_stamp", None)
    if bag_ts is None:
        bag_ts = getattr(r, "timestamp", None)
    if tname is None or data is None:
        raise RuntimeError(f"Unexpected read_next() return: {type(r)!r} {r!r}")
    return tname, data, bag_ts


def _likely_unix_epoch_header(stamp) -> bool:
    """Modern POSIX seconds are ~1.7e9; MSOP-of-day style values are ~1e4–1e5."""
    return int(stamp.sec) >= 1_000_000_000


def _bag_path_error(path: str) -> None:
    """Print why ``path`` is not a valid rosbag2 directory and exit."""
    expanded = os.path.expanduser(path)
    abspath = os.path.abspath(expanded)
    print(f"Invalid rosbag2 bag path: {path}", file=sys.stderr)
    print(f"  Resolved to: {abspath}", file=sys.stderr)
    if not os.path.exists(abspath):
        print(
            "  Reason: path does not exist. Record with e.g.\n"
            "    ros2 bag record -o session_gps_check /rslidar_points\n"
            "  then pass the folder that contains metadata.yaml and *.db3 (or *.mcap).",
            file=sys.stderr,
        )
        parent = os.path.dirname(abspath)
        if os.path.isdir(parent):
            print(f"  Parent directory exists; try: ls -la {parent!r}", file=sys.stderr)
    elif os.path.isfile(abspath):
        print(
            "  Reason: this is a file, not a bag *directory*.\n"
            "  Pass the parent folder that contains metadata.yaml (not the .db3 path alone).",
            file=sys.stderr,
        )
    elif os.path.isdir(abspath):
        has_meta = os.path.isfile(os.path.join(abspath, "metadata.yaml"))
        has_db3 = any(f.endswith(".db3") for f in os.listdir(abspath) if os.path.isfile(os.path.join(abspath, f)))
        has_mcap = any(f.endswith(".mcap") for f in os.listdir(abspath) if os.path.isfile(os.path.join(abspath, f)))
        if not has_meta and not has_db3 and not has_mcap:
            print(
                "  Reason: folder exists but has no metadata.yaml / .db3 / .mcap — not a rosbag2 v2 folder.",
                file=sys.stderr,
            )
        else:
            print(
                "  Reason: unexpected (folder exists with bag-like files). Try --storage mcap if this is an MCAP bag.",
                file=sys.stderr,
            )
    sys.exit(2)


def _collect(
    bag_uri: str, topic: str, storage_id: str, max_rows: int
) -> Tuple[List[int], List[int], bool]:
    import rosbag2_py
    from rclpy.serialization import deserialize_message
    from rosidl_runtime_py.utilities import get_message
    from sensor_msgs.msg import PointCloud2

    expanded = os.path.expanduser(bag_uri)
    abspath = os.path.abspath(expanded)
    if not os.path.isdir(abspath):
        _bag_path_error(bag_uri)

    storage = rosbag2_py.StorageOptions(uri=abspath, storage_id=storage_id)
    converter = rosbag2_py.ConverterOptions(
        input_serialization_format="cdr",
        output_serialization_format="cdr",
    )
    reader = rosbag2_py.SequentialReader()
    reader.open(storage, converter)

    topic_types = {}
    try:
        topics = reader.get_all_topics_and_types()
    except Exception:
        topics = None
    if topics is not None:
        for t in topics:
            if isinstance(t, dict):
                topic_types[t["name"]] = t.get("type", "sensor_msgs/msg/PointCloud2")
            else:
                topic_types[t.name] = t.type

    if topic not in topic_types:
        print(f"Topic {topic!r} not in bag. Available:", file=sys.stderr)
        for n in sorted(topic_types):
            print(f"  {n}: {topic_types[n]}", file=sys.stderr)
        sys.exit(3)

    msg_type = get_message(topic_types[topic])

    header_ns_list: List[int] = []
    bag_ns_list: List[int] = []
    unix_ok = True

    while reader.has_next():
        tname, data, bag_ts = _read_next_unwrap(reader)
        if tname != topic:
            continue
        msg = deserialize_message(data, msg_type)
        if not isinstance(msg, PointCloud2):
            continue
        hns = _stamp_to_ns(msg.header.stamp)
        header_ns_list.append(hns)
        if bag_ts is None:
            bag_ns_list.append(-1)
        else:
            bag_ns_list.append(int(bag_ts))
        if unix_ok and not _likely_unix_epoch_header(msg.header.stamp):
            unix_ok = False
        if max_rows > 0 and len(header_ns_list) >= max_rows:
            break

    return header_ns_list, bag_ns_list, unix_ok


def _stats_ms(values: List[float], name: str) -> None:
    if len(values) < 2:
        print(f"{name}: (need >=2 samples, got {len(values)})")
        return
    s = sorted(values)
    n = len(s)
    print(f"{name}  (N={n})")
    print(f"  min_ms:   {s[0]:.6f}")
    print(f"  max_ms:   {s[-1]:.6f}")
    print(f"  mean_ms:  {statistics.mean(s):.6f}")
    print(f"  stdev_ms: {statistics.stdev(s):.6f}")


def main() -> int:
    p = argparse.ArgumentParser(description="PointCloud2 header vs bag time + delta stats")
    p.add_argument("--bag", required=True, help="rosbag2 directory path")
    p.add_argument("--topic", default="/rslidar_points", help="PointCloud2 topic")
    p.add_argument("--storage", default="sqlite3", help="sqlite3 or mcap")
    p.add_argument(
        "--max-rows",
        type=int,
        default=0,
        help="Stop after this many lidar messages (0 = all; scanning full bag can be slow)",
    )
    args = p.parse_args()

    try:
        import rosbag2_py  # noqa: F401
    except ImportError:
        print("rosbag2_py missing: source /opt/ros/<distro>/setup.bash", file=sys.stderr)
        return 1

    header_ns, bag_ns, unix_like = _collect(args.bag, args.topic, args.storage, args.max_rows)
    n = len(header_ns)
    bag_abs = os.path.abspath(os.path.expanduser(args.bag))
    print(f"Bag: {bag_abs}")
    print(f"Topic: {args.topic!r}  messages: {n}")
    if n == 0:
        print("No messages collected.", file=sys.stderr)
        return 1

    if unix_like:
        print("Heuristic: header.stamp.sec looks like Unix epoch seconds (>= 1e9).")
    else:
        print(
            "Heuristic: header.stamp.sec is SMALL (< 1e9) — typical of "
            "RoboSense rslidar_sdk using MSOP UTC fragment in stamp.sec "
            "(NOT wall Unix time). (bag_time - header) is NOT a meaningful UTC offset."
        )

    print("\nFirst rows (header time as sec, bag record time as sec if present):")
    for i in range(min(8, n)):
        h = header_ns[i] * 1e-9
        b = bag_ns[i] * 1e-9 if bag_ns[i] >= 0 else float("nan")
        if unix_like and bag_ns[i] >= 0:
            diff_ms = (bag_ns[i] - header_ns[i]) * 1e-6
            print(f"  [{i}] header_s={h:.9f}  bag_s={b:.9f}  (bag-header)_ms={diff_ms:.3f}")
        else:
            extra = ""
            if bag_ns[i] >= 0 and not unix_like:
                extra = f"  bag_s={b:.9f}  (bag-header)_ms not interpreted (non-Unix header)"
            print(f"  [{i}] header_s={h:.9f}{extra}")

    d_h: List[float] = []
    d_b: List[float] = []
    for i in range(1, n):
        d_h.append((header_ns[i] - header_ns[i - 1]) * 1e-6)
        if bag_ns[i] >= 0 and bag_ns[i - 1] >= 0:
            d_b.append((bag_ns[i] - bag_ns[i - 1]) * 1e-6)

    print()
    _stats_ms(d_h, "Delta header.stamp (consecutive frames), ms")
    if d_b:
        _stats_ms(d_b, "Delta bag record time (consecutive frames), ms")
        if len(d_h) == len(d_b):
            drift = [abs(d_h[i] - d_b[i]) for i in range(len(d_h))]
            _stats_ms(drift, "|d_header - d_bag| (jitter proxy), ms")
    else:
        print("Delta bag: bag timestamps missing from reader; skip.")

    print(
        "\nInterpretation:\n"
        "  • Similar header + bag delta means recording followed publish rate.\n"
        "  • Large |d_header - d_bag| means scheduling jitter or burst writes.\n"
        "  • Non-Unix header: use web diag + external UTC for absolute-time trust; "
        "this script only checks internal spacing."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
