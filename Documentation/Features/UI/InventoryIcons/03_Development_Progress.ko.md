# 인벤토리 아이콘 진행도

## 2026-10-14

- Icons 폴더의 Texture2D 두 개와 WBP 참조 확인.
- 원본 알파 범위와 크기 확인: SchoolGirl 1024×1536, SugetBot 1254×1254.
- 공통 M_InventoryIcon, MI_SchoolGirlIcon, MI_SugetBotIcon 생성.
- BaseColor 및 Selected 0/1, 해칭 색/간격/각도/비율 파라미터 추가.
- 초기 도구 timeout 뒤 부분 생성 상태를 확인하고 남은 MI만 생성했다.
- 텍스처 파라미터 설정 API 반환값 대신 실제 조회값으로 각 MI 연결 검증.
- SchoolGirl 비선택 미리보기와 두 아이콘의 Selected=1 해칭 미리보기 확인.
- 최종 Selected=0으로 복원·저장, 열린 MI 편집기 동기화.
- VS 47 / PS 73 컴파일 통계 확인.

증거: Saved/Screenshots/MCP_20261014_100400.png (기본),
MCP_20261014_100449.png (여성 선택), MCP_20261014_100454.png (봇 선택).

완료: 머티리얼/인스턴스 생성, 파라미터, 저장, 미리보기 검증, 문서 3종.
범위 밖: 기존 WBP Brush 교체와 리스트 선택 이벤트 연결, PIE 검증.
