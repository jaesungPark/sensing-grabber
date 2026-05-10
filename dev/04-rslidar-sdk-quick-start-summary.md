# 04 — RoboSense LiDAR + ROS 2 빠른 요약 (비개발자용)

LiDAR(Airy)를 PC에서 **보이게 하고**, **나중에 다시 재생**할 수 있게까지의 흐름만 정리했습니다.  
상세·명령 전체는 [02-rslidar_sdk.md](02-rslidar_sdk.md), [03-rslidar-start-rviz.md](03-rslidar-start-rviz.md) 를 참고합니다.

---

## 이게 뭘 하는 건가요?

- **RSView:** 제조사 뷰어로 LiDAR를 바로 화면에 띄웁니다. (ROS와 별개)
- **ROS 2 + rslidar_sdk:** 같은 LiDAR 데이터를 **토픽**이라는 통로로 PC 안 다른 프로그램(RViz, 기록, 알고리즘)과 **연결**합니다.
- **RViz2:** 3D로 포인트(점 구름)를 **그림**으로 보여 줍니다.
- **rosbag:** 그 통로에 흐르던 데이터를 **파일로 저장**했다가 **다시 흘려 보냄(재생)** 합니다.

---

## 전체 순서(시퀀스) 한눈에

```
[1] PC와 LiDAR를 이더넷으로 연결, IP는 매뉴얼·RSView와 동일 서브넷
        ↓
[2] (최초 1회) 소스 받기 → 빌드 → 환경 등록
        ↓
[3] 설정 파일에서 LiDAR **모델 이름**·포트 확인 (Airy는 RSAIRY 등)
        ↓
[4] RSView 끄고, ROS에서 드라이버 실행 (launch)
        ↓
[5] RViz에서 토픽·좌표계만 맞추면 점이 보임
        ↓
[선택] rosbag으로 저장 → 재생 시 RViz로 다시 확인
```

---

## 꼭 기억할 것 (중요 사항)

| 항목 | 내용 |
|------|------|
| **모델 이름** | 설정 파일의 LiDAR 종류가 **실제 장비와 같아야** 합니다. Airy인데 다른 모델로 두면 **데이터는 와도 해석이 안 되어** 화면/토픽이 비는 것처럼 보일 수 있습니다. |
| **RSView와 ROS** | 처음엔 **RSView를 끄고** ROS만 켜서 확인하는 것이 헷갈림이 적습니다. |
| **RViz** | **PointCloud2** 를 추가하고 **토픽 이름**을 LiDAR가 쏘는 이름과 맞춥니다. **고정 좌표계(Fixed Frame)** 는 보통 `rslidar` 처럼 메시지에 적힌 이름과 같게 합니다. `map` 만 쓰면 bag/단독 재생 때 **좌표가 없어서** 경고가 날 수 있습니다. |
| **rosbag 재생** | `play` 뒤에는 **폴더 이름**(예: `my_session2`). **토픽 이름**(`/rslidar_points`)이 아닙니다. 재생 중에는 터미널이 조용한 것이 정상입니다. |
| **재생 확인** | **다른 터미널**에서 `ros2 topic hz /rslidar_points` 처럼 **숫자가 나오는지** 보면 재생이 되는지 알 수 있습니다. |

---

## 결과로 “동작함”을 무엇으로 보나요?

1. **라이브:** RViz에 **점 구름**이 주기적으로 갱신된다.  
2. **토픽:** `ros2 topic hz /rslidar_points` 에 **초당 횟수(Hz)** 가 나온다.  
3. **녹화:** `ros2 bag info <폴더>` 에 **메시지 개수·시간**이 0이 아니다.  
4. **재생:** `play` 하는 동안 위 1~2가 다시 된다.

---

## 자주 나는 문제와 원인(한 줄)

- **에러에 WRONGMSOPLEN / WRONGDIFOPLEN:** LiDAR **종류 설정이 장비와 다름** 가능성이 큼.  
- **토픽은 있는데 RViz가 빈 화면:** **PointCloud2 미추가**, 또는 **Fixed Frame 불일치**, **QoS** 불일치.  
- **bag play 했는데 아무 변화 없음:** **RViz에 표시 추가 안 함** 또는 **재생 시간이 짧아 이미 끝남**; 확인은 **다른 터미널 hz** 로.

---

## 소프트웨어가 어디에 있나요? (이 저장소)

- 워크스페이스: [`robosense_ws/`](../robosense_ws/)  
- LiDAR 설정: `robosense_ws/src/rslidar_sdk/config/config.yaml`  
- 공식 소스는 GitHub [RoboSense-LiDAR/rslidar_sdk](https://github.com/RoboSense-LiDAR/rslidar_sdk) (여기서 받아 `src`에 둠).

---

## 다음에 읽을 문서

| 문서 | 내용 |
|------|------|
| [02-rslidar_sdk.md](02-rslidar_sdk.md) | 받기, 빌드, 의존성, 설정 파일 위치 |
| [03-rslidar-start-rviz.md](03-rslidar-start-rviz.md) | launch가 하는 일, 토픽 목록, rosbag 명령, 로그 위치 |

이 파일은 **개념·순서·성공 판기준**만 담았고, 명령어는 위 문서를 따릅니다.
