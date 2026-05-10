# 02 — RoboSense `rslidar_sdk` (ROS 2, Airy)

## 목적

온라인 LiDAR(Airy 등)에서 **포인트클라우드를 ROS 2로 퍼블리시**할 때 사용하는 공식 SDK 워크플로 요약.  
상세·최신 호환은 upstream을 따른다.

- 저장소: [RoboSense-LiDAR/rslidar_sdk](https://github.com/RoboSense-LiDAR/rslidar_sdk)
- launch·RViz·로그·워크스페이스 구조: [03-rslidar-start-rviz.md](03-rslidar-start-rviz.md)

## 지원 (README 기준)

- **LiDAR:** RS-LiDAR-AIRY 포함 다수 모델.
- **포인트 타입:** `XYZI`, `XYZIRT` 등 (설정으로 선택).

## 워크스페이스 위치 (이 저장소)

루트: [`robosense_ws/`](../robosense_ws/) — `src/rslidar_sdk`, `src/rslidar_msg` 에 upstream 클론을 둔다.  
`build/`, `install/`, `log/` 는 [`.gitignore`](../robosense_ws/.gitignore)로 제외해 두었음.

## 받기

**Git (권장, 서브모듈 한 번에):**

```bash
cd /home/nx/works/sensing-grabber/robosense_ws/src
git clone --recurse-submodules https://github.com/RoboSense-LiDAR/rslidar_sdk.git
git clone https://github.com/RoboSense-LiDAR/rslidar_msg.git
```

이미 클론된 뒤 서브모듈만 갱신하려면: `cd rslidar_sdk && git submodule update --init --recursive`

압축 다운로드 시 **GitHub “Source zip”만 받지 말 것** — `rs_driver` 서브모듈이 빠짐. README의 **rslidar_sdk_release** 쪽 **`.tar.gz`** 또는 위 clone 사용.

## 의존성 (ROS 2)

- **Ubuntu 22.04 → ROS 2 Humble** (또는 문서에 맞는 조합).
- **ROS 1과 ROS 2를 같은 PC에 섞지 말 것** (README 권고).
- 패키지 예: `libyaml-cpp-dev`, `libpcap-dev` (`desktop-full`이면 일부 생략 가능).

## 워크스페이스 구성 (colcon)

1. `mkdir -p robosense_ws/src` (이미 [`robosense_ws/src`](../robosense_ws/src) 에 패키지 배치됨).
2. `src/rslidar_sdk` — SDK (`rs_driver` 서브모듈 포함).
3. `src/rslidar_msg` — ROS 2 메시지 정의 (별도 저장소).
4. 워크스페이스 루트에서:

```bash
cd /home/nx/works/sensing-grabber/robosense_ws
source /opt/ros/humble/setup.bash   # 배포판에 맞게
colcon build
source install/setup.bash
ros2 launch rslidar_sdk start.py
```

ROS 2 배포판에 따라 `start.py` 대신 **`humble_start.py`** 등 다른 launch 이름일 수 있음 — `launch/` 디렉터리 확인.

## 설정

- LiDAR IP·포트·모델명·포인트 타입 등은 SDK **config / 파라미터**에서 지정.  
- 문서: 저장소 [Intro to parameters](https://github.com/RoboSense-LiDAR/rslidar_sdk) 및 `doc/`.

## 확인

```bash
ros2 topic list
rviz2   # PointCloud2 등, Fixed Frame은 메시지의 frame_id에 맞출 것
```

## 기타 (upstream)

- PCAP 디코딩, 좌표 변환, **rosbag 기록/재생**, **ROS2 Humble 프레임레이트 이슈** 등은 저장소 README **Advanced Topics** 절 참고.
