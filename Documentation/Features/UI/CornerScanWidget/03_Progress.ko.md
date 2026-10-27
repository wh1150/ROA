# 코너스캔 위젯 분리 진행도

2026-10-18

- 구현 완료: 전용 TerTargetCornerScanWidget, 기존 선·점 Paint 이전.
- 구현 완료: 부모 상태 전달, 좌표 변환, BP 배경 MI/Tint, 수렴 시 배경 축소·페이드.
- 기존 전체 HUD NativePaint의 코너 그리기 제거, 둘레 계산 테스트를 전용 View로 변경.
- 정식 TerGameEditor Development 빌드 성공.
- BP 생성/배치 및 컴파일·저장 완료: WBP_TargetCornerScan, WBP_TargetInfoHUD, WBP_ArmorInfoLayout.
- 별도 NullRHI 프로세스의 타겟 인포 회귀 테스트 8개 모두 성공(exit 0).
- Presentation 검사에 전용 View의 영역/시계/설정 전달과 Settled 종료 시 숨김 검사 포함.
- 실제 게임 화면에서 배경과 선의 최종 시각 비교는 미수행.

## 2026-10-19 HUD 배경 MI 전달 보완

- 실제 에셋 확인: HUD Appearance는 MI_LockonBackgroundNoise인데 CornerScanMarker는
  이전 MI_TargetInfoBackgroundNoise를 참조하고 있었다.
- 구현 완료: HUD 배경 Setter/PreConstruct 및 늦은 View 바인딩에서 머티리얼 전달.
- Presentation 회귀 검사 추가: 지정·늦은 바인딩·명시적 None 해제.
- 보완분 Live Coding 빌드/패치 성공, Presentation 회귀 검사 통과.
- 실제 WBP_TargetInfoHUD로 만든 임시 인스턴스에서 MI_LockonBackgroundNoise가
  새 마커 View로 동일하게 전달됨을 확인했다. 최종 플레이 화면은 미검증.

## 2026-10-19 배경 패딩

- 구현 완료: HUD의 Background Padding(FMargin), 배경에만 적용하는 4방향 px 여백.
- DPI 보정, 비대칭 패딩의 중앙 수렴, 크기 초과 시 배경 생략 검사 추가.
- 정식 빌드 성공, Presentation 검사 성공(exit 0). 코너·점·리드라인과 BP 레이아웃은 유지.
- 기존 배경 테스트가 삭제/이름 변경된 사용자 머티리얼에 의존하여 실패한 부분은
  임시 TEST 머티리얼 객체로 변경하고 재검증했다. 실제 게임 화면의 패딩 시각 비교는 미수행.
