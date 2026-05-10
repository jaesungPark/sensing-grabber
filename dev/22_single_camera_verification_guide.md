# 카메라 1채널만 먼저 확인하기 (센서 퓨전·시간 맞춤 전 단계)

**목적:** 그래버 + ROS에서 **한 채널(/dev/video0, `camera0`)**만 먼저 안정·타임스탬프·라이다 정렬을 검증한 뒤, 2대·4대로 확장합니다.  
(다채널·하위단 타임스탬프·PTP는 [21_lower_layer_timestamp_check.md](21_lower_layer_timestamp_check.md), [20-lidar-user-guide.md](20-lidar-user-guide.md) 참고.)

---

## 이 노드의 동작 (중요)

- 루트에 **`num_cameras:`** (1~4)가 [`cameras.yaml`](../ros2-4cam/config/cameras.yaml)에 있습니다. **`1`이면 `cameras.0`만 사용해 `/dev/video0`만** 엽니다. **4**면 0~3(기존과 동일)입니다.
- 1채널 검증 시 `num_cameras: 1` 를 두고 실행하면, **다른 `video1`~`3`는 아예 열지 않습니다.**
- 전체 4채 쓰려면 `num_cameras: 4`로 바꾸면 됩니다.

---

## 0. 다른 프로그램이 `video*`를 쓰지 않게

`v4l2-ctl` 스트림과 ROS를 **동시에** 쓰면 충돌할 수 있습니다.  
절차: [19_v4l2_ros_exclusive_checklist.md](19_v4l2_ros_exclusive_checklist.md)의 **1절(전부 내리기)**.

```bash
pkill -f multi_camera_publisher 2>/dev/null || true
sudo fuser -vk /dev/video0 /dev/video1 /dev/video2 /dev/video3 2>/dev/null || true
```

---

## 1. (선택) 그래버 초기화

재부팅 직후·스트림이 이상할 때:

```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
sudo ./load_modules.sh
sudo ./pcie_init_card0.sh
```

(트리거/동기는 보드·매뉴얼·[`pcie_init_card0.sh`](../CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh) 설정에 맞춤.)

---

## 2. ROS 없이: `video0`만 V4L2로 프레임 수신

**`multi_camera`는 아직 켜지 않습니다.**

```bash
v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
```

- `cap dqbuf`가 **5번** 나올 때까지 둡니다(중간 `Ctrl+C` 지양).  
- `ts` / `delta`가 이상이면 [21](21_lower_layer_timestamp_check.md) 절.

---

## 3. ROS: `multi_camera` 실행 — **검증은 `camera0`만**

빌드·워크스페이스는 [13_실행_가이드.md](../ros2-4cam/doc/13_실행_가이드.md)와 동일하게 `source` 한 뒤:

```bash
cd /home/nx/works/sensing-grabber/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
source install/setup.bash

ros2 launch ros2_camera multi_camera.launch.py \
  params_file:=/home/nx/works/sensing-grabber/ros2-4cam/config/cameras.yaml
```

(카메라 “만” 켜는 런치 `camera_only.launch.py`도 **같은** `multi_camera_publisher`를 씁니다. 이름만 다릅니다.)

**다른 터미널에서 1채널만 점검:**

```bash
source /opt/ros/humble/setup.bash
source /home/nx/works/sensing-grabber/ros2-4cam/ros2_ws/install/setup.bash

# 발행 Hz
ros2 topic hz /camera0/image_raw

# 타임스탬프(헤더)만 잠깐 보기
ros2 topic echo /camera0/image_raw --no-arr
```

- `use_hardware_timestamp: true`이면 `header.stamp`는 **캡처 `read` 직후** 기준(ROS 시각)입니다. V4L2 `buf.timestamp`와 동일하다고 보지 않는 것이 좋습니다( [21](21_lower_layer_timestamp_check.md) ).

**시각적 확인(선택):** `rqt_image_view` 등으로 `/camera0/image_raw`만 구독.

---

## 4. (선택) 라이다 + 1채널만 맞춰보기

- PC·라이다 **PTP(또는 GPS) Lock** [20](20-lidar-user-guide.md).  
- `camera0` 토픽과 `rslidar` 토픽을 **같이 녹화**한 뒤(가능한 한 **가벼운** 파이프라인):

```bash
ros2 bag record /camera0/image_raw /rslidar_points
```

(토픽 이름은 환경에 맞게 수정.)  
- 오프라인에서 **최근접 시각**으로 delta 분포를 보는 식이면 “1+라이다” 정렬 감을 잡기 쉽습니다. 이후 2·4채널로 늘립니다( [21](21_lower_layer_timestamp_check.md) 서문 권장 순서).

---

## 5. 2대·4대로 늘릴 때

- [21](21_lower_layer_timestamp_check.md)의 `check_hw_timestamps.sh`로 0~3채널 **ts·delta**를 한 번에 훑기.  
- `cameras.yaml` 해상도·`fps`·`scale_*`는 **한 번에 하나씩** 바꿔 효과를 구분(이전에 잘못된 조합이면 v4l2/ROS가 함께 흔들릴 수 있음).

---

## 6. 체크리스트 (1채널 검증용)

- [ ] V4L2로 `video0`만 먼저 `cap dqbuf` 확인(ROS·v4l2-ctl **동시 금지**).  
- [ ] `multi_camera` 기동 후 **`/camera0/image_raw`만** `hz` / 이미지 확인.  
- [ ] (융합 연습) PTP + 라이다 토픽 + `camera0`만 `bag` 후 시간차 검토.  
- [ ] 문제 없으면 2·4채널 **토픽·부하** 확장.

---

## 관련

- [19_v4l2_ros_exclusive_checklist.md](19_v4l2_ros_exclusive_checklist.md)  
- [13_실행_가이드.md](../ros2-4cam/doc/13_실행_가이드.md)  
- [21_lower_layer_timestamp_check.md](21_lower_layer_timestamp_check.md)
