# ROS2 Driver 구현 설명 (비개발자용)

프레임 그래버(CCG3)에 연결된 카메라를 **OpenCV로 읽어서** **ROS2 토픽**으로 내보내는 프로그램입니다. 다른 PC나 노드에서 해당 토픽을 구독하면 영상을 수신해 볼 수 있습니다.

---

## 전체 흐름

```mermaid
flowchart LR
  subgraph hw [하드웨어]
    Cam["카메라 0~3\nISX031"]
    Grabber["프레임 그래버\nCCG3"]
  end

  subgraph driver [ROS2 Driver]
    Config["설정 읽기\ncameras.yaml"]
    Capture["OpenCV로\n/dev/video0~3 읽기"]
    Resize["필요시 이미지 축소\n1920x1536 to 0000x0000"]
    Publish["ROS2 토픽으로 발행\n/camera0~3/image_raw"]
  end

  subgraph subs [다른 PC 또는 노드]
    Viewer["rqt_image_view\n또는 다른 구독자"]
  end

  Cam --> Grabber
  Grabber --> Capture
  Config --> Capture
  Capture --> Resize
  Resize --> Publish
  Publish --> Viewer
```

---

## 실행 순서와 결과

```mermaid
flowchart TB
  subgraph order [실행 순서]
    Step1[Launch 실행]
    Step2[카메라별 설정 로드]
    Step3[OpenCV로 영상 읽기]
    Step4[큐에 넣기]
    Step5[토픽으로 발행]
  end

  Step1 --> Step2 --> Step3 --> Step4 --> Step5

  subgraph result [결과]
    Result["다른 PC에서\n/camera0/image_raw 등\n구독하면 영상 수신"]
  end

  Step5 --> Result
```

---

## 구성 요소

| 구성 요소 | 하는 일 (쉬운 말) |
|-----------|-------------------|
| **multi_camera_publisher** | 카메라 여러 대 설정을 읽고, 각 카메라 담당(CameraManager)을 만듦. |
| **CameraManager** | 한 대의 카메라만 담당. OpenCV로 `/dev/videoN`에서 영상 읽기 → 필요시 크기 줄이기 → ROS2로 보냄. |
| **OpenCV 캡처** | 그래버가 만든 장치(/dev/video0 등)에서 프레임을 가져오는 방식. (GStreamer 대신 사용.) |
| **토픽** | `/camera0/image_raw` 등. "영상이 실리는 채널" 이름. 구독하면 영상 수신 가능. |

---
