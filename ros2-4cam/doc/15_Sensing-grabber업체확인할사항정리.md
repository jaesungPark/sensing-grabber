# Sensing-grabber(CCG3) 업체 확인할 사항 정리

Coax Capture CCG3-8H / Nexver(Sensing-World) 측에 문의·확인할 내용을 정리합니다.  
참고: [SENSING WIKI - CCG3-8H Application](https://wiki.sensing-world.com/docs/3_1_GMSL2_3_Camera_Grabber/Application/CCG3-8H_Application)

**검증 결과를 채워 넣어 보낼 문의 초안**은 [16_검증_체크리스트_실행_가이드.md](16_검증_체크리스트_실행_가이드.md) 섹션 C 참고.

---

## 1. V4L2 드라이버 및 GStreamer 호환성 (이미 업체 답변 있음)

**현상**
- GStreamer v4l2src 사용 시 `Video device did not suggest any buffer size` 오류 발생.
- 업체 답변: "The underlying driver of CCG3-8H has not fully implemented the standard V4L2 ioctl interfaces (such as VIDIOC_REQBUFS or VIDIOC_QUERYBUF), resulting in the inability of the v4l2src plugin of GStreamer to allocate memory properly."

**추가 확인 요청 (선택)**
- 향후 드라이버/펌웨어 업데이트에서 **VIDIOC_REQBUFS, VIDIOC_QUERYBUF** 등 버퍼 할당 관련 ioctl 구현 예정인지.
- 공식 권장 캡처 방식(SDK/API/스크립트)이 있다면 문서 또는 샘플 경로.

---

## 2. 권장 캡처 방식

**업체 답변**
- "Using the method provided by Nexver is feasible."

**확인 요청**
- **Nexver에서 제공하는 방법**이 구체적으로 무엇인지(예: 전용 라이브러리, CLI, Python 스크립트, V4L2 사용 시 주의사항 등).
- 해당 방식으로 캡처한 영상을 **ROS2 / GStreamer 파이프라인**에 넣어 사용해도 되는지, 라이선스·기술 지원 범위.

---

## 3. 트리거 및 동기화 (카메라 ↔ LiDAR 등)

**고객 요구**
- 카메라와 회전 LiDAR 간 **시간 동기화**를 위한 트리거 필요.
- 카메라별 개별 트리거 또는 동시 트리거 가능 여부 확인 요청.

**업체 안내**
- LiDAR 모델·사양, LiDAR 동기 신호(trigger output) 제공 여부, 촬영 방식(8채널 동시/순차) 확인 필요.

**문서 기준 설정 (CCG3-8H Application 3.4~3.7)**
- **Trigger mode**: `card_trigger_signal_mode`  
  - 0: No trigger (master)  
  - 2: Internal trigger (카드가 지정 주파수로 트리거)  
  - 3: External trigger  
- **Internal trigger**: `camera_inner_output_fps` (예: 30 Hz)
- **External trigger**: `card_external_signal_input_fps`, `camera_external_output_fps`
- **Trigger delay**: `camera_triger_delay[x]`

**확인 요청**
- 현재 사용 중인 LiDAR/센서와의 동기화에 권장하는 **트리거 모드 및 파라미터** 조합.
- 4채널 또는 8채널 **동시 트리거** 시 스크립트/설정 예제 제공 가능 여부.

---

## 4. OpenCV / V4L2 read() 경로

**현재 우회**
- GStreamer v4l2src 대신 **OpenCV `VideoCapture(device, CAP_V4L2)` + read()** 로 프레임 획득 시 정상 영상 확인(test_gstreamer_appsrc.py, ros2-4cam OpenCV 캡처 경로).

**확인 요청**
- 위와 같은 **V4L2 read() 기반 캡처**를 CCG3-8H에서 공식 지원·권장하는지.
- 해당 경로 사용 시 알려진 제한(해상도/프레임률/동시 채널 수 등) 또는 주의사항.

---

## 5. 펌웨어·드라이버 버전 및 호환성

**확인 요청**
- 사용 중인 **드라이버/펌웨어 버전** 확인 방법(스크립트 또는 문서).
- **v4l2-compliance** 등으로 V4L2 준수 여부 점검해도 되는지, 점검 시 참고할 문서나 체크리스트.

---

## 6. 문의 시 함께 보낼 정보 (요약)

- **환경**: x86, Ubuntu, ROS2 Humble, Coax Capture CCG3-8H, ISX031 4대.
- **현상**: GStreamer v4l2src 사용 시 버퍼 할당 오류; io-mode=1 사용 시 검은 화면(전부 0). OpenCV V4L2 캡처 시 영상 정상.
- **요청**: (1) 권장 캡처 방식 및 V4L2 ioctl 지원 계획, (2) 트리거/동기화 권장 설정, (3) OpenCV/V4L2 read 경로 지원 여부 및 제한사항.

---

이 문서는 프로젝트 내부 정리용이며, 실제 메일/문의 시 위 항목을 요약해 업체에 전달하면 됩니다.
