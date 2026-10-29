# 코너스캔 위젯 분리 진행도

## 자동화 후 월드 가속 진단·복구

- 재현 측정: Global/플레이어/보스 Custom Time Dilation은 1, 고정 프레임레이트는 비활성인데 실제 17.59초 동안 게임 시간 26.03초(약 1.48배) 진행. 월드 델타는 고정 1/60초였다.
- 원인 확인: 현재 에디터 로그에 Narsha 자동화 테스트 호출 직전 BenchmarkMode 1 실행 및 고정 60 FPS 모드 활성화 기록이 있었고 해제 기록은 없었다. 엔진 플러그인 명령 구현까지 확인했다.
- `NarshaMCP.BenchmarkMode 0` 실행 후 해제 로그 확인. 실제 37.016초 동안 게임 37.000초, 비율 0.99956으로 정상 복구 확인. 측정 결과는 Saved/WorldTickProbeResult.json.
- 게임플레이/시간 제어 소스·프로젝트 설정 변경 없음. 추가 자동화 테스트는 실행하지 않았다. 이후 테스트 종료 단계에 도구 모드 해제·시간 진행률 검증을 포함한다.
- 앞선 답변에서 테스트와 무관하다고 단정한 내용은 이 진단 결과로 정정한다.

## 거리 비례 추적 댐핑

- 구현: 위치/크기 독립 지수 댐핑, 오차 비례 가속·속도 상한·정규화 데드존.
- 기존 코너/점/BP 배경이 표시용 bounds를 공유하고 진입 스케일/회전 연출은 유지한다.
- 최초 표시·타겟 변경·유실/재표시 초기화, 월드 DeltaTime 및 viewport 재기준화 연결.
- `Saved/Logs/CornerTracking_Build.log`: 빌드 성공.
- `Ter.UI.TargetInfo.TEST.CornerTracking` 성공: 오차 비례 추적 가속·상한·해상도 정규화·데드존·정지·최초 표시·유실/재획득·리셋·옵션 해제 검사.
- `Ter.UI.TargetInfo.Presentation` 성공: 기존 코너스캔 시계·변환·패딩·배경 전달 회귀 확인.
- 관련 CornerScan/TargetInfoHUD/ArmorInfoLayout BP 컴파일 오류 0. CDO에서 새 Tracking 기본값 반영 확인.
- 초기 정지 검사에서 박스 재조합에 의한 부동소수점 차이를 발견해 DeltaTime 0에서는 좌표를 그대로 보존하도록 보완했다.
- 실제 플레이 화면의 추적 감각은 이번 변경 후 직접 시각 검증하지 않았다. BP 값 튜닝이 필요한 경우 Position/Size를 독립적으로 조절한다.

## 2026-10-29 BP 배경 이관

- NativePaint의 배경 MakeBox 제거, WBP_TargetCornerScan에 BackgroundBounds/BackgroundImage 배치.
- BP가 머티리얼·Position/Size/Color 이벤트를 받아 실제 구조를 제어한다.
- 변경 없는 배경 프레임은 이벤트 재전송하지 않고, 기존 선·점 연출은 C++에 유지한다.
- 빌드 성공: Saved/Logs/HUDResponsibilitySplit_FinalBuild.log.
- CornerBackgroundFrame 및 기존 Presentation 회귀 테스트 성공. CornerScan/TargetInfoHUD/ArmorInfoLayout BP 컴파일 오류 0. 실제 화면 시각 비교의 제한은 HUDResponsibilities/03_Progress.md에 기록했다.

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
