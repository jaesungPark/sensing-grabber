#!/usr/bin/env python3
"""
CSV PTS 분석 스크립트
C++ 코드가 생성한 CSV 파일을 분석하여 통계를 계산하고 Excel 파일로 저장
"""

import pandas as pd
import matplotlib.pyplot as plt
import matplotlib
matplotlib.use('Agg')  # GUI 없이 실행 가능하도록
from openpyxl import load_workbook
from openpyxl.drawing.image import Image as XLImage
from openpyxl.utils import get_column_letter
from openpyxl.styles import Font, PatternFill, Alignment
import glob
import os
import sys
import re
from datetime import datetime

# 폴더 생성
os.makedirs("charts", exist_ok=True)
os.makedirs("excel", exist_ok=True)

# ============================================================
# 1️⃣ CSV 파일 찾기
# ============================================================
def find_csv_files(output_dir):
    """캡처 폴더에서 CSV 파일 찾기"""
    csv_files = {}
    for cam_id in range(6):
        csv_path = f"{output_dir}/cam{cam_id}_pts.csv"
        if os.path.exists(csv_path):
            csv_files[cam_id] = csv_path
    return csv_files

def find_latest_capture_folder():
    """Images 폴더에서 가장 최근 캡처 폴더 찾기"""
    images_dir = "Images"
    if not os.path.exists(images_dir):
        return None
    
    # YYYYMMDD_HHMMSS 형식의 폴더 찾기
    folders = []
    for item in os.listdir(images_dir):
        item_path = os.path.join(images_dir, item)
        if os.path.isdir(item_path):
            # 타임스탬프 형식 확인
            if re.match(r'\d{8}_\d{6}', item):
                folders.append((item, os.path.getmtime(item_path)))
    
    if not folders:
        return None
    
    # 수정 시간 기준으로 정렬
    folders.sort(key=lambda x: x[1], reverse=True)
    return os.path.join(images_dir, folders[0][0])

# 명령줄 인자 처리
if len(sys.argv) >= 2:
    output_dir = sys.argv[1]
    if not os.path.exists(output_dir):
        print(f"❌ 지정한 폴더를 찾을 수 없습니다: {output_dir}")
        sys.exit(1)
else:
    # 최신 캡처 폴더 자동 감지
    output_dir = find_latest_capture_folder()
    if not output_dir:
        print("❌ Images 폴더에서 캡처 폴더를 찾을 수 없습니다.")
        print("   사용법: python3 analyze_csv_pts.py <캡처_폴더_경로>")
        sys.exit(1)
    print(f"📂 자동 감지된 캡처 폴더: {output_dir}")

# CSV 파일 찾기
csv_files = find_csv_files(output_dir)
if not csv_files:
    print(f"❌ {output_dir}에서 CSV 파일을 찾을 수 없습니다.")
    sys.exit(1)

# ============================================================
# 2️⃣ CSV 파일 로드
# ============================================================
all_data = {}
for cam_id, csv_path in csv_files.items():
    try:
        df = pd.read_csv(csv_path)
        if 'Frame' not in df.columns or 'PTS_ms' not in df.columns:
            print(f"⚠️ {csv_path}: 필요한 컬럼이 없습니다 (Frame, PTS_ms 필요)")
            continue
        all_data[cam_id] = df
    except Exception as e:
        print(f"⚠️ {csv_path} 로드 실패: {e}")
        continue

if not all_data:
    print("❌ 로드된 데이터가 없습니다.")
    sys.exit(1)

# ============================================================
# 3️⃣ 통계 계산
# ============================================================
EXPECTED_INTERVAL = 33.33  # 예상 프레임 간격 (30fps)
INTERVAL_ERROR_THRESHOLD = 10.0  # 프레임 간격 오차 임계값 (10ms)

# 프레임 간격 분석
interval_stats = []
interval_errors = []

for cam_id, df in all_data.items():
    # 프레임 간격 계산
    intervals = df['PTS_ms'].diff().dropna()
    
    # 통계 계산
    mean_interval = intervals.mean()
    std_interval = intervals.std()
    min_interval = intervals.min()
    max_interval = intervals.max()
    
    # 오류 감지 (33ms ± 10ms 범위를 벗어난 경우)
    errors = intervals[(intervals < (EXPECTED_INTERVAL - INTERVAL_ERROR_THRESHOLD)) | 
                       (intervals > (EXPECTED_INTERVAL + INTERVAL_ERROR_THRESHOLD))]
    
    interval_stats.append({
        'Camera': f'CAM{cam_id}',
        'Mean_Interval_ms': mean_interval,
        'Std_Interval_ms': std_interval,
        'Min_Interval_ms': min_interval,
        'Max_Interval_ms': max_interval,
        'Error_Count': len(errors),
        'Error_Rate_pct': (len(errors) / len(intervals) * 100) if len(intervals) > 0 else 0
    })
    
    # 오류 상세 정보 저장
    for idx, val in errors.items():
        frame_num = df.loc[idx, 'Frame'] if idx < len(df) else idx + 1
        interval_errors.append({
            'Camera': f'CAM{cam_id}',
            'Frame': frame_num,
            'Interval_ms': val,
            'Error_ms': abs(val - EXPECTED_INTERVAL)
        })

df_interval_stats = pd.DataFrame(interval_stats)
df_interval_errors = pd.DataFrame(interval_errors)

# 카메라 간 차이 분석
# 모든 카메라의 프레임 수가 동일하다고 가정하고 비교
min_frames = min(len(df) for df in all_data.values())
frame_differences = []

for frame_idx in range(min_frames):
    frame_pts = {}
    for cam_id, df in all_data.items():
        if frame_idx < len(df):
            frame_pts[cam_id] = df.iloc[frame_idx]['PTS_ms']
    
    if len(frame_pts) >= 2:
        pts_values = list(frame_pts.values())
        max_diff = max(pts_values) - min(pts_values)
        frame_differences.append({
            'Frame': frame_idx + 1,
            'Max_Diff_ms': max_diff,
            'Mean_PTS_ms': sum(pts_values) / len(pts_values)
        })

df_frame_diffs = pd.DataFrame(frame_differences)

# 전체 통계 요약
if frame_differences:
    overall_stats = pd.DataFrame({
        'Item': [
            'Mean Frame Interval',
            'Mean Camera Difference',
            'Max Camera Difference',
            'Min Camera Difference',
            'Std Dev (Camera Difference)',
            'Frame Interval Error Count',
            'Frame Interval Error Rate (%)'
        ],
        'Value': [
            df_interval_stats['Mean_Interval_ms'].mean(),
            df_frame_diffs['Max_Diff_ms'].mean(),
            df_frame_diffs['Max_Diff_ms'].max(),
            df_frame_diffs['Max_Diff_ms'].min(),
            df_frame_diffs['Max_Diff_ms'].std(),
            len(interval_errors),
            (len(interval_errors) / sum(len(df['PTS_ms'].diff().dropna()) for df in all_data.values()) * 100) if sum(len(df['PTS_ms'].diff().dropna()) for df in all_data.values()) > 0 else 0
        ]
    })
else:
    overall_stats = pd.DataFrame({
        'Item': ['No Data'],
        'Value': [0]
    })

# ============================================================
# 4️⃣ 그래프 생성
# ============================================================

# 그래프 1: 프레임 간격 추이
plt.figure(figsize=(14, 6))
colors = ['#1f77b4', '#ff7f0e', '#2ca02c', '#d62728', '#9467bd', '#8c564b']
for cam_id, df in all_data.items():
    intervals = df['PTS_ms'].diff().dropna()
    frames = df['Frame'][1:].values  # 첫 프레임 제외
    plt.plot(frames, intervals, label=f'CAM{cam_id}', 
             color=colors[cam_id % len(colors)], alpha=0.7, linewidth=0.8)

plt.axhline(y=EXPECTED_INTERVAL, color='r', linestyle='--', alpha=0.5, label=f'{EXPECTED_INTERVAL}ms baseline')
plt.axhline(y=EXPECTED_INTERVAL + INTERVAL_ERROR_THRESHOLD, color='orange', linestyle=':', alpha=0.5, label=f'±{INTERVAL_ERROR_THRESHOLD}ms range')
plt.axhline(y=EXPECTED_INTERVAL - INTERVAL_ERROR_THRESHOLD, color='orange', linestyle=':', alpha=0.5)

plt.title('Frame Interval Analysis', fontsize=14, fontweight='bold')
plt.xlabel('Frame Number', fontsize=12)
plt.ylabel('Interval (ms)', fontsize=12)
plt.legend(loc='upper right', fontsize=10)
plt.grid(True, alpha=0.3)
plt.tight_layout()

chart_path_interval = "charts/frame_interval_chart.png"
plt.savefig(chart_path_interval, dpi=150, bbox_inches='tight')
plt.close()

# 그래프 2: 카메라 간 PTS 차이 추이
if not df_frame_diffs.empty:
    plt.figure(figsize=(14, 6))
    plt.plot(df_frame_diffs['Frame'], df_frame_diffs['Max_Diff_ms'], 
             color='#d62728', linewidth=1.0, alpha=0.8)
    plt.axhline(y=10, color='orange', linestyle='--', alpha=0.5, label='10ms baseline')
    
    plt.title('Camera PTS Difference Over Time', fontsize=14, fontweight='bold')
    plt.xlabel('Frame Number', fontsize=12)
    plt.ylabel('Max Difference (ms)', fontsize=12)
    plt.legend(loc='upper right', fontsize=10)
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    
    chart_path_diff = "charts/pts_difference_chart.png"
    plt.savefig(chart_path_diff, dpi=150, bbox_inches='tight')
    plt.close()
else:
    chart_path_diff = None

# 그래프 3: 카메라별 평균 프레임 간격 막대 그래프
plt.figure(figsize=(10, 6))
cam_names = df_interval_stats['Camera'].tolist()
mean_intervals = df_interval_stats['Mean_Interval_ms'].tolist()
colors_bar = [colors[int(cam.replace('CAM', '')) % len(colors)] for cam in cam_names]

bars = plt.bar(cam_names, mean_intervals, color=colors_bar, alpha=0.7, edgecolor='black')
plt.axhline(y=EXPECTED_INTERVAL, color='r', linestyle='--', alpha=0.5, label=f'{EXPECTED_INTERVAL}ms baseline')

plt.title('Average Frame Interval by Camera', fontsize=14, fontweight='bold')
plt.xlabel('Camera', fontsize=12)
plt.ylabel('Average Interval (ms)', fontsize=12)
plt.legend(loc='upper right', fontsize=10)
plt.grid(True, alpha=0.3, axis='y')

# 막대 위에 값 표시
for bar, mean in zip(bars, mean_intervals):
    plt.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.5,
             f'{mean:.2f}', ha='center', va='bottom', fontsize=9)

plt.tight_layout()
chart_path_bar = "charts/average_interval_bar_chart.png"
plt.savefig(chart_path_bar, dpi=150, bbox_inches='tight')
plt.close()

# ============================================================
# 5️⃣ Excel 파일 생성
# ============================================================
current_timestamp = datetime.now().strftime('%Y%m%d_%H%M%S')
excel_path = f"excel/csv_pts_analysis_{current_timestamp}.xlsx"

# 기존 Excel 파일이 있으면 삭제
if os.path.exists(excel_path):
    os.remove(excel_path)

with pd.ExcelWriter(excel_path, engine="openpyxl") as writer:
    # 요약 통계
    overall_stats.to_excel(writer, index=False, sheet_name="Summary Stats")
    
    # 프레임 간격 오류
    if not df_interval_errors.empty:
        df_interval_errors.to_excel(writer, index=False, sheet_name="Interval Errors")
    
    # 카메라별 통계
    df_interval_stats.to_excel(writer, index=False, sheet_name="Camera Stats")
    
    # 카메라 간 차이
    if not df_frame_diffs.empty:
        df_frame_diffs.to_excel(writer, index=False, sheet_name="Camera Differences")
    
    # 원본 데이터
    for cam_id, df in all_data.items():
        df.to_excel(writer, index=False, sheet_name=f"CAM{cam_id} Raw")

# ============================================================
# 6️⃣ Excel에 그래프 삽입 및 서식 적용
# ============================================================
wb = load_workbook(excel_path)

# 그래프 시트 생성
ws_graph = wb.create_sheet("Charts", 0)  # 첫 번째 시트로

# 그래프 1: 프레임 간격 추이
img1 = XLImage(chart_path_interval)
img1.width, img1.height = 1000, 500
ws_graph.add_image(img1, "A1")

# 그래프 2: 카메라 간 PTS 차이 (있는 경우만)
if chart_path_diff and os.path.exists(chart_path_diff):
    img2 = XLImage(chart_path_diff)
    img2.width, img2.height = 1000, 500
    ws_graph.add_image(img2, "A550")

# 그래프 3: 평균 프레임 간격 막대 그래프
img3 = XLImage(chart_path_bar)
img3.width, img3.height = 800, 400
ws_graph.add_image(img3, "A1100")

# 요약 통계 시트 서식 적용
if "Summary Stats" in wb.sheetnames:
    ws = wb["Summary Stats"]
    header_fill = PatternFill(start_color="366092", end_color="366092", fill_type="solid")
    header_font = Font(bold=True, color="FFFFFF", size=12)
    
    for cell in ws[1]:
        cell.fill = header_fill
        cell.font = header_font
        cell.alignment = Alignment(horizontal="center", vertical="center")
    
    ws.column_dimensions['A'].width = 25
    ws.column_dimensions['B'].width = 20

# 카메라별 통계 시트 서식 적용
if "Camera Stats" in wb.sheetnames:
    ws = wb["Camera Stats"]
    header_fill = PatternFill(start_color="366092", end_color="366092", fill_type="solid")
    header_font = Font(bold=True, color="FFFFFF", size=11)
    
    for cell in ws[1]:
        cell.fill = header_fill
        cell.font = header_font
        cell.alignment = Alignment(horizontal="center", vertical="center")
    
    for col in range(1, ws.max_column + 1):
        ws.column_dimensions[get_column_letter(col)].width = 18

wb.save(excel_path)
wb.close()

# ============================================================
# 7️⃣ 결과 출력
# ============================================================
print("\n" + "="*60)
print("✅ 분석 완료!")
print("="*60)
print(f"📂 결과 파일: {excel_path}")
print(f"📊 그래프 파일:")
print(f"   - {chart_path_interval}")
if chart_path_diff:
    print(f"   - {chart_path_diff}")
print(f"   - {chart_path_bar}")
print("\n📋 주요 통계:")
if not overall_stats.empty:
    print(f"   평균 프레임 간격: {overall_stats.iloc[0, 1]:.2f}ms")
    print(f"   평균 카메라 간 차이: {overall_stats.iloc[1, 1]:.2f}ms")
    print(f"   최대 카메라 간 차이: {overall_stats.iloc[2, 1]:.2f}ms")
    print(f"   프레임 간격 오류: {overall_stats.iloc[5, 1]:.0f}개 ({overall_stats.iloc[6, 1]:.2f}%)")
print("="*60)
