# 락온 대상 정보 HUD — 개발 진행도

기준일: 2026-10-03. 현재 요구사항은 [인수인계](01_Requirements_Handoff.ko.md),
코드 계약은 [AI 개발 명세](02_AI_Implementation_Spec.ko.md)를 따른다.
이 문서는 완료 상태와 검증 근거를 기록한다. 과거 규칙은 현재 요구사항이 아니다.

## 현재 단계

| 단계 | 구현 | 검증 |
|---|---|---|
| P0 | 완료: 정보 공급·대상 연결 | 빌드·컴포넌트 데이터 검증 통과 |
| P1 | 구현 완료: 바운드·정적 표식·이름/체력·Tab·현재 배치 | DLL 빌드 통과. 최신 플레이어 회피/세로 보정 PIE와 최종 시각 검증 남음 |
| P2 | 구현 완료: 전체 적 MID 표식·리드라인·시간 제어 | 초기 P2 DLL/PIE 통과. 최신 Tab·Curve·90도 규칙은 C++ 컴파일 통과, DLL/PIE 남음 |
| P3 | 미착수 | 장갑 데이터·본 추적·항목 배치 없음 |
| P4 | 미착수 | 이탈 대체 정보·화살표·정밀 근평면 처리 없음 |
| P5 | 미착수 | 파괴·삭제 자동 정리·러프 락온의 HUD 연동 미구현 |

## 완료한 코드와 에셋

- TerTargetInfoComponent: 이름·러프 체력·명시적 추적 메시·변경 이벤트. Tick 없음.
- TerTargetInfoWidget: 약한 대상 참조·구독·MID 연출·리드라인·데이터 자동 갱신·Tab·프레임 배치.
- `/Game/Ter/UI/TargetInfo/WBP_TargetInfoHUD`: Canvas → InfoPanel → 이름·체력바·체력 수치.
- 기존 TerUI 기반과 모듈 의존성을 사용한다. Experience 등록/GAS 연동은 자동 변경하지 않았다.

현재 배치는 최초 우상단 → 수평 정적 유지/초과분 보정 → 독립 세로 상단 보정 → 두 캐릭터 접촉 밀어내기다.
접촉 자체를 숨김 사유로 사용하지 않는다. 공간 부족·무효 바운드·전체 화면 이탈은 현재 숨김 처리다.

## 검증 근거

| 범위 | 실제 확인 | 적용 범위/제한 |
|---|---|---|
| P0 | 체력 상한·음수·최대값 보정, 이름 변경, 이벤트 3회, 구독 해제, 빈 메시 목록 | 실제 컴포넌트 commandlet 검증 |
| P1 데이터 | 이름 P1 Target, 체력 75/100→25/100, ProgressBar 0.75→0.25 | 데이터 갱신·BindWidget 검증. 최신 배치 시각 검증과 별개 |
| 대상 연결 | Clear 후 표식 무효·이름 공백·체력 0, 이전 대상 이벤트 미반영, 재연결 | P1 PIE 검증 |
| Tab | IA_LockOn 매핑, WBP 기본값 저장, 사용자 동작 확인 | 2026-10-03 확인 |
| 과거 거리 보정 | 실제 간격 224.66498→200.00001px, 이동량 24.66497px, 중간 위치 416개 | 플레이어 회피/세로 독립 보정 추가 전 2D 거리 버전 |
| 과거 접촉 | CONTACT_PUSH_VISIBLE_PASS: 접촉 후 표시 상태·비겹침 | 최신 두 캐릭터 회피 검증을 대체하지 않음 |
| 최신 기능 구현 | 단일 파일 C++ 컴파일, TerGame 모듈 DLL 링크 성공 | 수평/높이/플레이어 회피 기능 구현에 대한 빌드 근거 |
| 이번 코드 정리 | TerTargetInfoWidget.cpp 단일 파일 C++ 컴파일 성공, diff 검사 통과 | 겹침 판정 공통화·명명/주석 정리. 이번 정리 후 DLL 링크/PIE는 별도 실행하지 않음 |

P0 스크립트/로그: `Saved/Automation/TargetInfoP0Smoke.py`,
`Saved/Logs/TargetInfoP0SmokeVerified.log`의 `TARGET_INFO_P0_SMOKE_PASS`.
초기 P1 로그: `Saved/Logs/TargetInfoP1Editor.log`의 P1_DATA_PASS,
P1_MOVEMENT_PASS, P1_CLEAR_RECONNECT_PASS. 초기 이동 검증은 당시의 Y 고정 구현에만 해당한다.

230px를 예상한 이동 입력은 원근 투영 후 실제 간격이 224.66498px이었다.
초과분 보정 검증은 예상 입력이 아닌 실제 화면 바운드를 기준으로 계산했다.
STICKY_FOLLOW_PASS는 속도 0의 위치 변경 검사였으며 연속 보간의 근거가 아니다.

## 변경 이력 요약

| 날짜 | 변경 |
|---|---|
| 2026-10-02 | P0 정보 공급/연결 및 3종 문서, 초기 P1 바운드/표식/WBP/데이터 구현 |
| 2026-10-03 | Tab 토글. 미할당 ToggleInputAction을 IA_LockOn에 연결하여 해결 |
| 2026-10-03 | 최초 화면 Y 고정·상단 중앙 추적·근접 목적지 추적·접촉 숨김 규칙을 순차 폐기 |
| 2026-10-03 | 최종 수평 초과분 보정·세로 상단 보정·몬스터/플레이어 최소 밀어내기로 통합 |
| 2026-10-03 | 코드의 겹침 검사 중복과 이름/주석 정리, 3종 문서를 현재 계약 중심으로 통합 |

## 남은 P1 검증

- 최신 수평 초과분 보정과 작은 이동/반대편 배치 유지.
- 몬스터 높이 변화·상단 공간 부족·복구의 세로 보간.
- 몬스터 접촉, 플레이어 접촉, 두 캐릭터 동시 접촉에서 최소 이동과 표시 유지.
- 공간 부족 후 재표시, DPI/해상도 변경, Tab 숨김/재표시와 입력 중복 여부.
- 최종 색상·선 두께·가독성·보간 품질을 실제 화면에서 확인.

과거 오프스크린 캡처는 검은 이미지였으므로 시각 검증 성공으로 기록하지 않았다.
최신 테스트에서는 여러 에디터의 도구 연결 대상이 바뀌어 추가 실행 검증을 중단했다.
테스트용 에셋/맵 변경은 저장하지 않았으며 직접 실행한 테스트 에디터만 종료했다.

## 별도 문제와 범위

초기 P0 commandlet은 ViewportValue의 Slate 초기화 전 접근으로 실패했다.
검증 인수에만 `-DisablePlugins=ViewportValue`를 사용했고 해당 플러그인은 수정하지 않았다.
NarshaMCP 의존성 경고와 기존 TerPlayerSpec Python 이름 충돌도 별도 문제다.
현재 EngineAssociation 5.8을 유지한다. 사용자 BP·입력·맵 변경은 보존한다.

요청에 따라 P2를 구현했다. 남은 P1 검증을 완료한 것으로 간주하지 않는다. 후속 개발에서는 관련 요구사항/AI 명세/진행도를 함께 갱신한다.

## P2 구현 — 2026-10-03

- 전체 적 연출 enum과 위젯별 시계/MID. 점 → 원 → 둥근 네모 → 네모 → 유지 → 점 축소.
- 네모 완성 시 이름·체력·리드라인 표시, 축소 후에도 유지. 리드라인 시작점은 중심으로 이동.
- Stage 0.15초, Hold 2초, Shrink 0.25초를 BP에서 조절. 0초 단계 건너뛰기 지원.
- UI/Translucent 머티리얼 `/Game/Ter/UI/TargetInfo/M_TargetInfoMarker` 생성 및 기존 WBP 연결.
- 재생성 스크립트 `Tools/TargetInfo/create_marker_material.py` 보관. 기존 머티리얼은 덮어쓰지 않음.
- TerGame 모듈 C++ 컴파일·DLL 링크 성공. 머티리얼 생성 commandlet 오류 0, WBP 컴파일/저장 성공.
- 검증 로그: `Saved/Logs/TargetInfoP2Material.log`, `Saved/Logs/TargetInfoP2Editor.log`.
- P3 장갑의 종류 enum·독립 연출 데이터는 아직 없다. P4 이탈·화살표도 후속 단계다.

### P2 PIE 결과

- 362개 프레임 샘플에서 Dot~Settled 7개 단계 모두 확인.
- Stage=0.3초, Hold=0.6초, Shrink=0.3초에서 Hold 약 0.6초 후 Shrink 진입.
- Dot~Square 정보 Hidden, Hold~Settled 정보 HitTestInvisible. 축소 중 Expansion 중간값 확인.
- Settled Expansion=0, 체력 44/100 갱신 후 단계 유지, Clear는 None/정보 숨김, 재설정은 Dot.
- 모든 시간을 0으로 설정하면 Settled에 즉시 도달. 무한 반복 없음.
- 두 HUD에서 서로 다른 MID와 단계 확인. 하나를 숨겨도 다른 HUD는 진행하고 숨긴 HUD는 정지.
- 로그 확인 표식: P2_SEQUENCE_INFO_AND_SHRINK_PASS, P2_HEALTH_CLEAR_RESET_PASS,
  P2_ZERO_DURATION_PASS, P2_INDEPENDENT_CLOCK_MID_AND_HIDDEN_PAUSE_PASS.
- 마지막 리드라인 대각선→가로선 및 동일 높이 예외 보완 후 C++/DLL 빌드 재통과.
  이 마지막 선 경로 수정은 PIE 재실행/시각 확인하지 않았다.
- 머티리얼 로딩 시 셰이더 오류 없음. 실제 화면의 변형 품질·리드라인 모양·DPI별 두께는 미검증.
- 테스트의 시간·체력·HUD 추가/삭제는 PIE 안에서만 적용했다. 맵/몬스터/캐릭터 BP는 저장하지 않았다.
  직접 실행한 테스트 에디터만 종료했다.

### P2 리드라인 보완 — 2026-10-03

- 증상: 45도 대각선의 가로 이동이 패널까지의 거리보다 길면 가로선이 패널 내부로 되접힘.
- 수정: 가장 가까운 패널 모서리 선택, 대각선 가로 이동 제한 및 각도 증가로 역방향 꺾임 방지.
- 몬스터 바로 위에서는 리드라인만 두 번 블링크 후 숨김, 수평 범위를 벗어나면 두 번 블링크 후 표시.
- BP 설정: LeaderTopRangePadding=24px, LeaderRangeHysteresis=8px, LeaderBlinkDuration=0.3초.
- 수평 범위는 패널 중심 X로 판정. 경계 반복 점멸 방지를 위해 숨김 범위의 이탈에 8px 추가 여유 적용.
- UHT/단일 파일 컴파일 및 TerGame 모듈 DLL 링크 통과. diff 검사 통과.
- 이번 각도/블링크 보완은 PIE·최종 화면 미검증. 이전 P2 단계 검증 결과로 대체하지 않음.

### P1 배치 확장: 추가 회피 목록 — 2026-10-03

- Register/UnregisterAvoidanceActor, Register/UnregisterAvoidanceWidget, ClearAvoidanceTargets BP API 구현.
- 위젯별 약한 참조 목록, 중복 등록 방지, 삭제된 항목 자동 정리. 락온 대상 교체 후 목록 유지.
- Actor 가시 메시 바운드와 Widget CachedGeometry를 HUD 로컬 회피 영역으로 변환.
- 숨긴 Actor/메시, 숨긴 위젯 및 숨긴 Slate 조상, 화면에서 제거된 위젯, 다른 Slate 창은 제외.
- 몬스터/플레이어 기본 회피 + 추가 영역을 같은 목록으로 접촉/이동 경로/상단 복귀에 사용.
- HUD 자신과 InfoPanel 자식은 등록 제외. 리드라인/표식 회피는 이번 범위에 포함하지 않음.
- UHT 및 최종 TerTargetInfoWidget.cpp 단일 파일 C++ 컴파일 통과. diff 검사 통과.
- 실행 중인 사용자 에디터의 Live Coding 세션으로 임시 컴파일 출력만 생성됨.
  이번 회피 목록 변경의 DLL 링크·PIE·화면 검증은 미실행. 에디터 종료 후 일반 빌드/재실행 필요.
- 남은 검증: 등록·중복·해제, 메뉴 숨김/재표시·제거, Actor 파괴, 여러 영역 접촉, DPI/공간 부족.
- 사용자 WBP/Actor/맵에는 자동 등록 또는 에셋 변경을 하지 않았다. 필요 대상은 BP에서 등록한다.

### P2 Tab 최초 연출·역순 변형·Curve·90도 판정 — 2026-10-03

- HUD 인스턴스당 최초 표시 1회만 전체 시작 연출. 이후 Tab 재표시는 Settled 점에서 리드라인만 재표시.
- 시작 중에 숨겼다가 켜도 점으로 전환. 대상 교체/재설정에도 최초 연출 이력 유지. 새 HUD는 이력 초기화.
- 초기 bTargetInfoEnabled=false. WBP에 true가 별도로 저장되어 있으면 false로 설정 필요.
- 축소 순서를 네모→둥근 네모→원→점으로 변경. 마지막 1/3 구간에서 크기를 축소한다.
- MarkerTransitionCurve / MarkerShrinkCurve CurveFloat를 BP에 노출. 정규화 시간/진행률 0~1, 미지정은 선형.
- 최초 가로 진행 방향 기준 대각선 90도까지 표시, 초과 시 블링크 후 숨김. 복귀 시 블링크 후 표시.
- Tab 재표시는 기준 방향 유지. 대상 교체는 새 기준 방향 설정. 직상단 면적/패딩 판정은 폐기.
- GetLeaderPoints로 그리는 좌표와 숨김 판정 좌표를 통일. 이전 직상단 범위 설정 2개 제거.
- 최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 사용자 에디터의 Live Coding 세션이 실행 중이어서 임시 컴파일 출력만 확인했다.
  이번 변경의 DLL 링크·PIE·최종 시각 검증은 남아 있다. 에디터 종료 후 일반 빌드/재실행 필요.
- 남은 사례: 최초 Tab, 시작 도중 On/Off, 반복 Tab, 대상 교체, Curve 적용/미지정/0초,
  좌우 초기 배치 각각에서 90도 경계 진입/복귀와 블링크.

### P2 리드라인 좌측 미표시 수정 — 2026-10-03

- 원인: 최초 우측 방향을 캐시한 90도 판정이 패널의 좌측 이동까지 계속 숨김으로 처리함.
- 현재 패널 중심과 몬스터 중심의 좌우 관계로 매 프레임 기준 방향을 계산하도록 변경.
- 좌측은 좌측 가로 방향, 우측은 우측 가로 방향을 기준으로 대칭 판정. 90도는 표시하고 초과 시 숨김.
- 방향 캐시 제거. 기존 가장 가까운 모서리 연결·되접힘 방지·블링크 전환은 유지.
- 최종 TerTargetInfoWidget.cpp C++ 컴파일 및 diff 검사 통과.
- 이번 좌측 수정의 DLL 링크·PIE 시각 검증은 미실행. 사용자 에디터 Live Coding 세션으로 임시 컴파일만 확인.
- 이전의 고정 방향 요구 해석은 폐기하고 현재 좌우 대칭 규칙을 따른다.

### P2 리드라인 머티리얼 전환 — 2026-10-03

- Slate MakeLines를 전용 UI/Translucent M_TargetInfoLeader 머티리얼 렌더링으로 교체.
- 위젯별 LeaderMID/Brush와 경로 AABB 캐시. 시작점/절점/끝점·크기·색·두께를 MID로 전달.
- 기존 경로·좌우 대칭 각도 판정·블링크·Tab 정책 유지. Leader Material BP 지정 지원.
- 기본 에셋은 C++ 생성자에서 지정. 사용자 WBP/Actor/맵을 수정하지 않음.
- 에셋 생성 commandlet 성공, TARGET_INFO_LEADER_MATERIAL_READY 확인. 로그 Saved/Logs/TargetInfoLeaderMaterial.log.
- 최종 C++ 단일 파일 컴파일 및 diff 검사 통과.
- 사용자 에디터 Live Coding 실행 중으로 DLL 링크/PIE·머티리얼 실제 셰이더 렌더링은 미검증.
  에디터 종료 후 일반 빌드/재실행과 실제 선·DPI·점멸 확인 필요.
