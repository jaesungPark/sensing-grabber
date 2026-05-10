#!/bin/bash

# ROS2 Camera 패키지 압축 스크립트
# 업체 전달용 패키지를 생성합니다.

set -e

# 색상 정의
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 스크립트 위치 확인
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR"
PACKAGE_NAME="ros2-camera-package"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)
OUTPUT_DIR="${PROJECT_ROOT}/../${PACKAGE_NAME}_${TIMESTAMP}"

echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}ROS2 Camera 패키지 생성 스크립트${NC}"
echo -e "${GREEN}========================================${NC}"
echo ""

# 출력 디렉토리 생성
echo -e "${YELLOW}[1/5] 출력 디렉토리 생성...${NC}"
mkdir -p "$OUTPUT_DIR"
echo "출력 디렉토리: $OUTPUT_DIR"
echo ""

# 필수 파일 및 디렉토리 복사
echo -e "${YELLOW}[2/5] 필수 파일 복사...${NC}"

# 루트 파일 복사
cp -v "$PROJECT_ROOT/CMakeLists.txt" "$OUTPUT_DIR/"
cp -v "$PROJECT_ROOT/package.xml" "$OUTPUT_DIR/"

# 소스 코드 복사
echo "소스 코드 복사 중..."
mkdir -p "$OUTPUT_DIR/src"
cp -v "$PROJECT_ROOT/src/"*.cpp "$OUTPUT_DIR/src/" 2>/dev/null || true

# 문서 복사
echo "문서 복사 중..."
cp -r "$PROJECT_ROOT/doc" "$OUTPUT_DIR/" 2>/dev/null || true

# 업체용 README 복사
if [ -f "$PROJECT_ROOT/README_업체용.md" ]; then
    cp -v "$PROJECT_ROOT/README_업체용.md" "$OUTPUT_DIR/README.md"
    echo "README.md 생성 완료"
fi

# ros2_ws/src 구조 복사 (소스만)
echo "워크스페이스 소스 복사 중..."
mkdir -p "$OUTPUT_DIR/ros2_ws/src"

# ros2_camera 패키지 복사 (심볼릭 링크가 아닌 경우)
if [ -d "$PROJECT_ROOT/ros2_ws/src/ros2_camera" ]; then
    echo "ros2_camera 패키지 복사 중..."
    cp -r "$PROJECT_ROOT/ros2_ws/src/ros2_camera" "$OUTPUT_DIR/ros2_ws/src/" 2>/dev/null || true
fi

# vision_opencv 복사 (cv_bridge 등)
if [ -d "$PROJECT_ROOT/ros2_ws/src/vision_opencv" ]; then
    echo "vision_opencv 패키지 복사 중..."
    cp -r "$PROJECT_ROOT/ros2_ws/src/vision_opencv" "$OUTPUT_DIR/ros2_ws/src/" 2>/dev/null || true
fi

echo ""

# 불필요한 파일 제거
echo -e "${YELLOW}[3/5] 불필요한 파일 제거...${NC}"

# 빌드 관련 파일 제거
find "$OUTPUT_DIR" -type d -name "build" -exec rm -rf {} + 2>/dev/null || true
find "$OUTPUT_DIR" -type d -name "install" -exec rm -rf {} + 2>/dev/null || true
find "$OUTPUT_DIR" -type d -name "log" -exec rm -rf {} + 2>/dev/null || true
find "$OUTPUT_DIR" -type d -name "__pycache__" -exec rm -rf {} + 2>/dev/null || true
find "$OUTPUT_DIR" -type d -name ".git" -exec rm -rf {} + 2>/dev/null || true

# 빌드 산출물 제거
find "$OUTPUT_DIR" -type f -name "*.o" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "*.a" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "*.so" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "CMakeCache.txt" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "*.cmake" -path "*/build/*" -delete 2>/dev/null || true

# 임시 파일 제거
find "$OUTPUT_DIR" -type f -name "*.swp" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "*.swo" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name "*~" -delete 2>/dev/null || true
find "$OUTPUT_DIR" -type f -name ".DS_Store" -delete 2>/dev/null || true

echo "불필요한 파일 제거 완료"
echo ""

# .gitignore 파일 생성 (선택사항)
echo -e "${YELLOW}[4/5] .gitignore 파일 생성...${NC}"
cat > "$OUTPUT_DIR/.gitignore" << 'EOF'
# 빌드 산출물
build/
install/
log/

# IDE 파일
.vscode/
.idea/
*.swp
*.swo
*~

# 시스템 파일
.DS_Store
Thumbs.db
EOF
echo ".gitignore 생성 완료"
echo ""

# 압축 파일 생성
echo -e "${YELLOW}[5/5] 압축 파일 생성...${NC}"
ARCHIVE_NAME="${PACKAGE_NAME}_${TIMESTAMP}.tar.gz"
cd "$(dirname "$OUTPUT_DIR")"
tar -czf "$ARCHIVE_NAME" "$(basename "$OUTPUT_DIR")" 2>/dev/null

if [ $? -eq 0 ]; then
    ARCHIVE_PATH="$(pwd)/$ARCHIVE_NAME"
    ARCHIVE_SIZE=$(du -h "$ARCHIVE_PATH" | cut -f1)
    echo -e "${GREEN}✓ 압축 파일 생성 완료!${NC}"
    echo ""
    echo -e "${GREEN}========================================${NC}"
    echo -e "${GREEN}패키지 생성 완료${NC}"
    echo -e "${GREEN}========================================${NC}"
    echo ""
    echo "압축 파일: $ARCHIVE_PATH"
    echo "압축 파일 크기: $ARCHIVE_SIZE"
    echo "압축 해제 디렉토리: $OUTPUT_DIR"
    echo ""
    echo -e "${YELLOW}다음 단계:${NC}"
    echo "1. 압축 파일을 업체에 전달"
    echo "2. README.md 파일을 함께 전달 (압축 파일 내부에 포함됨)"
    echo ""
    
    # 압축 해제 테스트 (선택사항)
    read -p "압축 파일 검증을 수행하시겠습니까? (y/n) " -n 1 -r
    echo
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        TEST_DIR="${OUTPUT_DIR}_test"
        echo "압축 해제 테스트 중..."
        mkdir -p "$TEST_DIR"
        cd "$TEST_DIR"
        tar -xzf "$ARCHIVE_PATH"
        if [ $? -eq 0 ]; then
            echo -e "${GREEN}✓ 압축 파일 검증 완료!${NC}"
            rm -rf "$TEST_DIR"
        else
            echo -e "${RED}✗ 압축 파일 검증 실패!${NC}"
        fi
    fi
else
    echo -e "${RED}✗ 압축 파일 생성 실패!${NC}"
    exit 1
fi

echo ""
echo -e "${GREEN}완료!${NC}"
