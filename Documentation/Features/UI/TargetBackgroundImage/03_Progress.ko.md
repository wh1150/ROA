# 타겟 배경 Image 진행도

2026-10-18

- 구현 완료: Background Material 속성, 선택적 BackgroundImage 연결, 명시적 BP Bind/Setter.
- 구현 완료: PreConstruct 미리보기 반영, Designer 브러시의 리소스 외 값 보존.
- 기존 WBP/계층/레이아웃 변경 없음. BP에서 실제 Image 배치와 렌더박스 추적 연결 필요.
- 정식 TerGameEditor Development 빌드 성공. 사용자 에셋과 맵이 저장된 상태임을 확인하고 에디터 정상 종료.
- 별도 PythonScript Commandlet 검증 통과(exit 0): 머티리얼 연결/None 해제, 브러시 크기·Image 색상 보존.
- 실제 UI 배치와 코너스캔 중 시각 검증은 미수행.
