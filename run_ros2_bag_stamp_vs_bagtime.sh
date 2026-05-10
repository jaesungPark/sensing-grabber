#!/usr/bin/env bash
# Run from anywhere; resolves repo root automatically.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec python3 "$ROOT/dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py" "$@"
