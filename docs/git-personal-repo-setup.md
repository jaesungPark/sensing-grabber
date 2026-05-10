# 개인 Git 저장소 반영 절차 (sensing-grabber)

이 저장소에서 적용한 순서와, 이후에 할 일을 정리했습니다.

## 이미 진행된 작업

1. **루트 `.gitignore` 추가**  
   - Colcon 산출물: `build/`, `install/`, `log/` (루트 및 `robosense_ws/`, `ros2-4cam/ros2_ws/`).  
   - Python 캐시, IDE, `.cursor/` 등.  
   - **의미:** `git add .` 할 때 위 경로는 자동으로 제외됩니다.

2. **`git init`**  
   - 기본 브랜치 이름은 환경에 따라 `master`일 수 있습니다. 원하면 `git branch -m main`.

3. **커밋 사용자 이름 (로컬)**  
   - 이 저장소에만 `user.name` / `user.email` 을 `nx` / `nx@local` 로 넣어 두었습니다.  
   - **본인 계정으로 바꾸려면:**
     ```bash
     cd ~/works/sensing-grabber
     git config user.email "your@email"
     git config user.name "Your Name"
     ```

4. **첫 커밋**  
   - 메시지: `Initial import of sensing-grabber`  
   - 다수 파일 포함 (예: 약 2696개 파일).

## 중첩 Git 저장소에 대해 (중요)

일부 폴더 안에 이미 **다른 `.git`** 이 있습니다 (`rslidar_sdk`, `rslidar_msg`, `vision_opencv`, `usb_cam` 등).

- 바깥 저장소는 이들을 **서브모듈(포인터)** 로 기록할 수 있습니다.  
- 클론만 받은 사람은 **`git submodule update --init --recursive`** 없이는 안쪽 소스가 비어 보일 수 있습니다.
- **통째로 파일만 올리고 싶다면** (모노레포): 해당 디렉터리 안의 `.git` 폴더를 제거한 뒤 다시 `git add` / 커밋해야 합니다. (업스트림 `git pull`은 그 폴더에서 더 이상 안 될 수 있음.)

현재 `git status`에 **submodule 내용 수정**처럼 보이면 위 구조 때문입니다. 필요 시 RoboSense 문서와 상의 후 flatten 할지 결정하면 됩니다.

## 디스크 여유

루트 파티션이 거의 찼을 때는 **`git add` / 인덱스 쓰기**가 실패할 수 있습니다. 여유 공간을 확보한 뒤 다시 시도하세요.

## GitHub 단일 파일 크기 제한

무료 GitHub는 **단일 파일 약 100MB 초과 시 푸시 거부**입니다. ROS bag(`*.db3`, `*.mcap`) 등은 루트 `.gitignore`에 넣고, 이미 커밋된 경우 **히스토리에서 제거** 후 다시 푸시해야 합니다. 대용량은 Git LFS 또는 외부 저장소를 사용합니다.

## 다음 단계 (원격에 올리기)

1. GitHub/GitLab 등에서 **빈 저장소** 생성.  
2. 연결 후 푸시:

   ```bash
   cd ~/works/sensing-grabber
   git remote add origin https://github.com/<계정>/<저장소>.git
   git branch -M main    # 선택: main 으로 이름 바꿀 때
   git push -u origin master   # 또는 main
   ```

---

질문이 있으면 `git status`, `git remote -v`, `git submodule status` 출력을 참고하면 됩니다.
