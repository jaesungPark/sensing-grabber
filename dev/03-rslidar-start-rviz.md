# 03 — `ros2 launch rslidar_sdk start.py` 와 RViz2, 워크스페이스·로그

연결 문서: [02-rslidar_sdk.md](02-rslidar_sdk.md) (빌드·설정 요약)

---

## 1. `ros2 launch rslidar_sdk start.py` 가 하는 일 (과정)

1. **쉘에서** `source /opt/ros/<distro>/setup.bash` 후 `source .../robosense_ws/install/setup.bash` 로 **환경에 패키지 경로를 등록**합니다.
2. **`ros2 launch`** 가 Python 모듈 `rslidar_sdk` 패키지 안의 **`launch/start.py`** 를 읽고, 그 안의 **`generate_launch_description()`** 결과를 실행합니다.
3. **`start.py`** 는 대략 다음 두 **노드**를 동시에 기동합니다 ([`launch/start.py`](../robosense_ws/src/rslidar_sdk/launch/start.py)):
   - **`rslidar_sdk/rslidar_sdk_node`**  
     패키지 `rslidar_sdk` 의 실행 파일 `rslidar_sdk_node`. LiDAR UDP 수신·디코딩 후 **`/rslidar_points`** 등으로 퍼블리시.
   - **`rviz2/rviz2`**  
     표준 RViz2 실행 파일에 **`-d <경로>/rviz2.rviz`** 인자를 넘겨, 패키지에 포함된 **저장된 RViz 레이아웃**을 불러옵니다.  
     경로는 빌드 후 **`get_package_share_directory('rslidar_sdk') + '/rviz/rviz2.rviz'`** 즉 `install/.../share/rslidar_sdk/rviz/rviz2.rviz` 입니다.

4. **`start.py`** 에서 `config_file = ''` 로 두면, 노드에 빈 `config_path`가 넘어가고, [`rslidar_sdk_node.cpp`](../robosense_ws/src/rslidar_sdk/node/rslidar_sdk_node.cpp) 는 **컴파일 시 박아 둔 `PROJECT_PATH`(소스 트리 루트)** 에 `config/config.yaml` 을 붙여 읽는 동작을 합니다. 그래서 로그에 **`.../src/rslidar_sdk/config/config.yaml`** 이 찍힐 수 있습니다.  
   **별도 YAML 경로를 쓰려면** launch에서 `parameters=[{'config_path': '/절대/경로/config.yaml'}]` 처럼 넘깁니다.

5. **Humble** 은 [`launch/humble_start.py`](../robosense_ws/src/rslidar_sdk/launch/humble_start.py) 를 쓰는 경우가 많습니다. Cyclone DDS 확인·`RMW_IMPLEMENTATION` 설정 후 **동일하게** `rslidar_sdk_node` + `rviz2` 를 띄웁니다 (`config_path` 파라미터 없음 → 위와 동일하게 기본 경로).

```mermaid
flowchart LR
  subgraph launch [ros2 launch]
    PY[start.py]
  end
  subgraph nodes [프로세스]
    NODE[rslidar_sdk_node]
    RV[rviz2]
  end
  PY --> NODE
  PY --> RV
  NODE -->|PointCloud2| TOPIC["/rslidar_points"]
  RV -->|구독| TOPIC
```

---

## 2. `robosense_ws` 디렉터리 구조 (이 저장소 기준)

```
robosense_ws/
├── src/                      # 소스 패키지 (git으로 관리 권장)
│   ├── rslidar_sdk/          # RoboSense SDK ROS 노드·launch·config·rviz
│   │   ├── config/config.yaml
│   │   ├── launch/*.py
│   │   ├── node/
│   │   └── src/rs_driver/    # git submodule
│   └── rslidar_msg/          # ROS 2 메시지 정의 패키지
├── build/                    # colcon 빌드 중간 산출물
├── install/                  # 설치 결과 — setup.bash 가 여기를 가리킴
│   └── rslidar_sdk/share/rslidar_sdk/   # rviz2.rviz 등 share 설치본
└── log/                      # colcon 빌드 로그 (build_날짜_시간/)
```

- **`colcon build`** 는 `src/` 의 각 패키지를 읽어 `build/<패키지>` 에 컴파일하고, 결과를 `install/` 에 배치합니다.
- 실행 시 **`source install/setup.bash`** 로 `PATH`, `AMENT_PREFIX_PATH`, `ros2 pkg` 인덱스가 잡힙니다.

---

## 3. ROS 2 구조를 한 줄씩

| 요소 | 역할 |
|------|------|
| **패키지** | `package.xml` + 소스. 예: `rslidar_sdk`, `rslidar_msg`. |
| **노드** | 하나의 프로세스 단위. 예: `rslidar_sdk_node`, `rviz2`. |
| **Launch** | 여러 노드를 한 번에 띄우는 Python/XML. |
| **토픽** | 노드 간 메시지 채널. 예: `/rslidar_points` (`sensor_msgs/PointCloud2`). |
| **네임스페이스** | `start.py` 에서 `namespace='rslidar_sdk'` → 노드 이름이 `/rslidar_sdk/...` 형태로 정리됨. |

---

## 4. YAML(`config.yaml`)이란?

- **YAML** 은 사람이 읽기 쉬운 **설정 파일 형식**입니다 (들여쓰기로 계층 표현).
- **`config.yaml`** 은 `rslidar_sdk_node` 가 **LiDAR 종류·포트·ROS 토픽명·디코더 옵션** 등을 읽는 **로컬 설정**입니다.  
  빌드 결과물이 아니라 **텍스트 파일**을 고치면 됩니다 (단, `config_path` 가 그 파일을 가리켜야 함).
- **Airy** 사용 시 **`lidar_type: RSAIRY`** 등 반드시 장치와 맞출 것 ([02-rslidar_sdk.md](02-rslidar_sdk.md) 및 매뉴얼).

---

## 5. 실행 시 로그·저장 위치 가이드

### 5.1 `ros2 launch` / 노드 표준 출력

- 터미널에 `output='screen'` 이면 **표준 출력이 콘솔**에 그대로 나옵니다.
- ROS 2는 추가로 **세션 로그 디렉터리**를 안내합니다. 예:

  `[INFO] [launch]: All log files can be found below /home/nx/.ros/log/<타임스탬프>-<호스트>-<pid>`

  그 아래에 **노드별 stdout/stderr 로그 파일**이 생깁니다. 이전 실행과 비교·업체 문의 시 유용합니다.

### 5.2 colcon **빌드** 로그

- **`robosense_ws/log/`** 아래 `build_YYYY-MM-DD_HH-MM-SS/`  
  - `events.log`, `logger_all.log` 등: **컴파일 실패 원인** 추적용.
- **`robosense_ws/build/`**, **`install/`** 은 실행 시 자동으로 “데이터 로깅”되지는 않으며, **재빌드 시 갱신**됩니다.

### 5.3 RViz2가 **저장**하는 것

- **`File → Save Config As`** 로 사용자가 지정한 경로에 `.rviz` 저장 가능.
- launch가 읽는 **`rviz2.rviz`** 는 패키지 **share** 에 있는 **기본 레이아웃**이며, 수정 후 **개발자가 install 공간에 다시 설치**하거나 자신만의 rviz 파일을 `-d` 로 넘기면 됩니다.

### 5.4 포인트클라우드·rosbag (개요)

- 드라이버는 기본적으로 **토픽**으로만보냅니다. 디스크에 남기는 방법은 아래 **§7** 참고.  
- upstream: [rslidar_sdk](https://github.com/RoboSense-LiDAR/rslidar_sdk) README **Record rosbag & Replay**.

---

## 6. 현재 `config.yaml` 기준 토픽·다른 노드로 전달

아래는 [`robosense_ws/src/rslidar_sdk/config/config.yaml`](../robosense_ws/src/rslidar_sdk/config/config.yaml) **현재 값** 기준입니다. 이름은 YAML에서 바꿀 수 있습니다.

| 토픽 이름 | 메시지 타입(일반적) | 방향 | 지금 켜져 있나 | 다른 노드가 구독하면 |
|-----------|---------------------|------|----------------|----------------------|
| `/rslidar_points` | `sensor_msgs/msg/PointCloud2` | **드라이버 → 밖** | 예 (`send_point_cloud_ros: true`) | RViz, perception, `ros2 bag record`, 변환 노드 등 |
| `/rslidar_packets` | `rslidar_msg/...` (패킷) | 송·수신 설정에 따름 | 아니오 (`send_packet_ros: false`) | `true`로 켜면 **원시 패킷** 로깅·재생용 ([rslidar_msg](https://github.com/RoboSense-LiDAR/rslidar_msg)) |
| `/rslidar_imu_data` | IMU (빌드·포트 설정 시) | 드라이버 → 밖 | 아니오 (`imu_port: 0`, CMake IMU 옵션) | Airy IMU 사용 시에만 |
| `/tf`, `/tf_static` | `tf2_msgs` | (환경에 따라) | RViz·다른 노드 | 드라이버가 TF를 안내면 **비어 있을 수 있음** (고정 변환은 `static_transform_publisher` 등) |

**실제 목록 확인 (항상 이걸 최종 기준으로):**

```bash
source install/setup.bash
ros2 topic list
ros2 topic info /rslidar_points
```

**“특정 노드로 전달”** 은 ROS에서 **같은 토픽 이름을 구독(subscribe)** 하면 됩니다.  
다른 패키지 노드를 실행한 뒤, 그 노드가 `/rslidar_points` 를 구독하도록 파라미터·코드를 맞추거나, `remap` 으로 이름을 연결합니다.

```bash
ros2 run some_pkg some_node --ros-args -r /in_points:=/rslidar_points
```

---

## 7. rosbag2 기록(`record`)·재생(`play`)

**전제:** `source /opt/ros/humble/setup.bash` 및 `source .../robosense_ws/install/setup.bash`

### 7.1 기록

포인트클라우드만 (용량을 줄이고 싶을 때):

```bash
mkdir -p ~/bags && cd ~/bags
ros2 bag record /rslidar_points -o rslidar_cloud_$(date +%Y%m%d_%H%M%S)
```

여러 토픽 + TF까지 (재현에 필요하면):

```bash
ros2 bag record /rslidar_points /tf /tf_static -o my_session
```

전체(주의: RViz 클릭 토픽 등 불필요한 것까지 들어갈 수 있음):

```bash
ros2 bag record -a -o my_session_all
```

- 기본 저장 형식은 배포판에 따라 **sqlite3** 또는 **mcap**; `ros2 bag record --help` 로 옵션 확인.
- 종료: 터미널에서 **Ctrl+C**.

### 7.2 재생

```bash
cd ~/bags   # bag 디렉터리 상위
ros2 bag info my_session          # 메타 확인
ros2 bag play my_session
```

- **LiDAR 드라이버는 끄고** 재생만 할지, **드라이버와 함께** 쓸지는 목적에 따라 다름.  
  재생 데이터만 RViz로 보려면: `ros2 bag play ...` 후 **RViz2**에서 `/rslidar_points` 구독 유지.
- 재생 속도: `ros2 bag play -r 1.0` (배속 등, `--help` 참고).

### 7.3 QoS

센서가 **Best effort** 인 경우 기록 시 `--qos-profile-overrides-path` 등이 필요할 수 있습니다. `ros2 bag record` 가 “No messages / 0 messages” 이면 `ros2 topic info /rslidar_points -v` 로 퍼블리셔 QoS를 보고 [ROS 2 bag QoS 문서](https://docs.ros.org/en/humble/Tutorials/Beginner-CLI-Tools/Recording-And-Playing-Back-Data.html)를 참고합니다.

---

## 8. RoboSense GitHub 조직 저장소 역할

조직 페이지: [github.com/RoboSense-LiDAR](https://github.com/RoboSense-LiDAR)

| 저장소 | 용도 |
|--------|------|
| [**rslidar_sdk**](https://github.com/RoboSense-LiDAR/rslidar_sdk) | **ROS / ROS 2용 통합 SDK** — 온라인 LiDAR·PCAP·ROS 패킷 입력, 포인트클라우드(및 옵션으로 패킷) 퍼블리시. 이 저장소의 **`rs_driver`는 서브모듈**로 포함됨. **지금 워크플로의 중심.** |
| [**rs_driver**](https://github.com/RoboSense-LiDAR/rs_driver) | **크로스플랫폼 C++ 드라이버 코어** — ROS 없이 자체 앱에 LiDAR 수신·디코딩만 넣을 때 사용. `rslidar_sdk` 안에서 이미 끌어다 씀. |
| [**rslidar_msg**](https://github.com/RoboSense-LiDAR/rslidar_msg) | **ROS 2 패킷 메시지 정의** — `send_packet_ros: true` 일 때 등 **원시 패킷 토픽** 타입. `colcon` 워크스페이스의 `src/rslidar_msg` 가 이에 해당. |
| [**ros_rslidar**](https://github.com/RoboSense-LiDAR/ros_rslidar) | **구형 ROS 1 드라이버** (RS-LiDAR-16/32 등). **ROS 2 + 최신 제품(Airy 등)** 과는 별계열. 레거시/Noetic 등에서만 참고. |
| [**rslidar_laserscan**](https://github.com/RoboSense-LiDAR/rslidar_laserscan) | 포인트클라우드를 **`sensor_msgs/LaserScan`** 으로 바꿔 **2D 네비·SLAM** 파이프라인에 넣기 위한 변환 노드(류). |

---

## 9. 자주 쓰는 명령 정리

```bash
cd /home/nx/works/sensing-grabber/robosense_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
ros2 launch rslidar_sdk start.py
# Humble 권장 예:
# ros2 launch rslidar_sdk humble_start.py
```

문제 발생 시: **`~/.ros/log/...`** 의 해당 세션 폴더와, 터미널의 **`ERRCODE_*`** / **`Config loaded from PATH`** 줄을 함께 보관하면 원인 분석이 빠릅니다.
