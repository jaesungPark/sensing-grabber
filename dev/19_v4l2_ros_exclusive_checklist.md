# V4L2 / multi_camera 동시 사용 금지 및 진행 순서

V4L2 장치는 보통 **캡처 중인 프로세스 하나**가 스트림을 독점합니다. **같은 `/dev/video*`**에 대해 `v4l2-ctl --stream`과 `multi_camera_publisher`(OpenCV)를 동시에 쓰면 **`select() timeout`**, **발행 0건** 등이 납니다.

---

## 1. 전부 내리기

```bash
pkill -f multi_camera_publisher
pkill -f camera_publisher
pkill -f guvcview
# v4l2-ctl 이 돌고 있으면 해당 터미널에서 Ctrl+C 로 완전 종료
sudo fuser -vk /dev/video0 /dev/video1 /dev/video2 /dev/video3 2>/dev/null || true
```

---

## 2. 그래버 초기화 (재부팅 직후·스트림 이상 시)

```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
sudo ./load_modules.sh
sudo ./pcie_init_card0.sh
```

---

## 3. ROS 없이 V4L2만 검증

```bash
v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
```

- **`cap dqbuf` 줄이 5번 나올 때까지** 둡니다. (`Ctrl+C`로 **중간에 끊지 말 것** — 스트림이 불완전할 수 있음.)
- 여기서 프레임이 없으면 **하드·외부 트리거·pcie_init**을 먼저 해결합니다 (ROS 이슈가 아님).

---

## 4. V4L2 종료 후 ROS만

프로세스가 비었는지 확인한 뒤:

```bash
cd /home/nx/works/sensing-grabber/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
ros2 launch ros2_camera multi_camera.launch.py \
  params_file:=/home/nx/works/sensing-grabber/ros2-4cam/config/cameras.yaml
```

**이 구간에서는 `v4l2-ctl` / `sync_test`를 실행하지 않습니다.**

다른 터미널에서:

```bash
source /opt/ros/humble/setup.bash
source /home/nx/works/sensing-grabber/ros2-4cam/ros2_ws/install/setup.bash
ros2 topic hz /camera0/image_raw
```

---

## 5. 여전히 ROS만으로 발행 0이면

- **외부 트리거** 모드인 경우 트리거 신호 유무 확인.
- `ros2` 없이 **한 장치만** 3절 명령으로 재확인.

---

## 요약

| 동시에 하면 안 되는 조합 |
|--------------------------|
| `v4l2-ctl --stream` ↔ `multi_camera_publisher` (같은 `/dev/video*`) |

**권장 순서:** (초기화) → **V4L2 단독으로 `cap dqbuf` 확인 완료** → 점유 해제 → **ROS 단독** → `hz` / 통계.

관련: [13_실행_가이드.md](13_실행_가이드.md)
