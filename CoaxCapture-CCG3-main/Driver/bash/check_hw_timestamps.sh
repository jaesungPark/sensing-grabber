#!/bin/bash

echo "=== 하드웨어 타임스탬프 비교 테스트 ==="
echo ""

for i in 0 1 2 3; do
    echo "Video$i:"
    v4l2-ctl -d /dev/video$i --stream-mmap --stream-count=3 2>&1 | tail -n 10
    echo ""
done
