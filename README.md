# Sensing-grabber CCG3-8H 카메라 시스템

CCG3-8H GMSL 비디오 캡처 카드와 연동하여 8개 카메라를 제어하는 시스템입니다.

## 📚 문서

### 빠른 시작
- **[빠른 시작 가이드](QUICK_START.md)** - 5분 안에 시작하기
- **[상세 설정 가이드](SETUP_GUIDE.md)** - 완전한 설정 및 문제 해결 가이드
- **[변경 이력](CHANGELOG.md)** - 주요 변경사항 및 해결된 문제

### 원본 문서
- **[원본 README](CoaxCapture-CCG3-main/readme.md)** - 하드웨어 및 펌웨어 정보
- **[설정 요약](CoaxCapture-CCG3-main/Driver/bash/SETUP_SUMMARY.md)** - 카드 설정 정보
- **[문제 해결](CoaxCapture-CCG3-main/Driver/bash/TROUBLESHOOTING.md)** - 추가 문제 해결 방법

## 🚀 빠른 시작

### 1. 필수 패키지 설치
```bash
sudo apt update
sudo apt install -y guvcview python3-opencv
```

### 2. 실행 권한 부여
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver
chmod +x bash/*.sh
chmod +x tools/* tools/pcie_a53_rw/* tools/pcie_reg_rw/* tools/xdma_v4l2_rw/*
```

### 3. 실행
- Desktop 아이콘 더블클릭 또는
- 터미널에서 스크립트 직접 실행

자세한 내용은 [빠른 시작 가이드](QUICK_START.md)를 참조하세요.

## 📁 프로젝트 구조

```
sensing-grabber/
├── README.md                    # 이 파일
├── QUICK_START.md              # 빠른 시작 가이드
├── SETUP_GUIDE.md              # 상세 설정 가이드
├── CHANGELOG.md                # 변경 이력
└── CoaxCapture-CCG3-main/
    ├── Driver/
    │   ├── bash/               # 실행 스크립트
    │   │   ├── start_view_all_cameras.sh
    │   │   ├── start_guvcview.sh
    │   │   └── ...
    │   └── tools/              # 하드웨어 제어 도구
    └── FirmwareResources/      # 펌웨어 파일
```

## 🎯 주요 기능

### 1. 모든 카메라 한 화면에 표시
- Python + OpenCV 기반
- 8개 카메라를 2x4 그리드로 표시
- 실행: `start_view_all_cameras.sh`

### 2. 각 카메라 개별 창 표시
- guvcview 기반
- 8개 카메라를 각각 별도 창으로 표시
- 실행: `start_guvcview.sh`

## ⚙️ 시스템 요구사항

- **OS**: Ubuntu 18.04 / 20.04 / 22.04
- **필수 패키지**: 
  - `guvcview` - 카메라 뷰어
  - `python3-opencv` - Python OpenCV 모듈
- **하드웨어**: CCG3-8H PCIe 카드

## 🔧 문제 해결

자주 발생하는 문제와 해결 방법:

| 문제 | 해결 방법 |
|------|----------|
| Permission denied | `chmod +x` 실행 권한 부여 |
| guvcview not found | `sudo apt install -y guvcview` |
| cv2 모듈 없음 | `sudo apt install -y python3-opencv` |
| Desktop 실행 안 됨 | 신뢰 설정 및 실행 권한 확인 |

자세한 내용은 [SETUP_GUIDE.md](SETUP_GUIDE.md)의 [문제 해결](#문제-해결) 섹션을 참조하세요.

## 📝 변경 이력

주요 변경사항은 [CHANGELOG.md](CHANGELOG.md)를 참조하세요.

### 최근 변경사항 (2024-12-15)
- ✅ 경로 자동 감지 방식 적용
- ✅ sudo 실행 시 절대 경로 사용
- ✅ 필수 패키지 설치 확인 로직 추가
- ✅ 실행 권한 자동 설정
- ✅ Desktop 파일 설정 개선

## 📞 지원

문제가 발생하면 다음 문서를 참조하세요:
1. [빠른 시작 가이드](QUICK_START.md) - 기본 설정
2. [상세 설정 가이드](SETUP_GUIDE.md) - 완전한 가이드
3. [문제 해결 문서](CoaxCapture-CCG3-main/Driver/bash/TROUBLESHOOTING.md) - 추가 문제 해결

---

**버전**: 1.0  
**최종 업데이트**: 2024-12-15

