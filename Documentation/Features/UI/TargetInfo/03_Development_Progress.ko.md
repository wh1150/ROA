# 락온 대상 정보 HUD — 개발 진행도

기준일: 2026-10-03. 현재 요구사항은 [인수인계](01_Requirements_Handoff.ko.md),
코드 계약은 [AI 개발 명세](02_AI_Implementation_Spec.ko.md)를 따른다.
이 문서는 완료 상태와 검증 근거를 기록한다. 과거 규칙은 현재 요구사항이 아니다.

## 현재 단계

| 단계 | 구현 | 검증 |
|---|---|---|
| P0 | 완료: 정보 공급·대상 연결 | 빌드·컴포넌트 데이터 검증 통과 |
| P1 | 구현 완료: 바운드·정적 표식·이름/체력·Tab·현재 배치 | DLL 빌드 통과. 최신 플레이어 회피/세로 보정 PIE와 최종 시각 검증 남음 |
| P2 | 구현 완료: 전체 적 MID 표식·리드라인·시간 제어 | P3 통합 DLL 빌드 및 재표시 PIE 통과. Curve/각도 경계·최종 시각 검증 남음 |
| P3 | 구현 완료: 소켓 구간 장갑·독립 항목·우선순위 배치 | DLL 및 PIE 바운드·높이/회피·체력·토글·해제 통과. 최종 시각·Cook 검증 남음 |
| P4 | 일부 구현: 지속 표시 중앙 상단 TargetInfo | C++ 컴파일 통과. DLL/PIE 및 화살표·정밀 근평면 처리 남음 |
| P5 | 미착수 | 파괴·삭제 자동 정리·러프 락온의 HUD 연동 미구현 |

## 완료한 코드와 에셋

- TerTargetInfoComponent: 전체/장갑 이름·러프 체력·추적 메시·변경 이벤트·소켓 구간 바운드·인덱스별 캐시. Tick 없음.
- TerTargetArmorComponent 클래스/파일 및 내부 장갑 컴포넌트 생성은 제거했다.
- TerTargetInfoWidget: 약한 대상 참조·구독·MID 연출·리드라인·데이터 자동 갱신·Tab·프레임 배치.
- `/Game/Ter/UI/TargetInfo/WBP_TargetInfoHUD`: 현재 Overlay → InfoContent → 이름·체력바. Canvas → InfoPanel 구조도 지원하며 체력 수치 TextBlock은 선택적이다.
- 기존 TerUI 기반과 모듈 의존성을 사용한다. Experience 등록/GAS 연동은 자동 변경하지 않았다.

현재 배치는 최초 우상단 → 수평 정적 유지/초과분 보정 → 독립 세로 상단 보정 → 두 캐릭터 접촉 밀어내기다.
접촉 자체를 숨김 사유로 사용하지 않는다. 공간 부족·무효 바운드·전체 화면 이탈 시 전체 TargetInfo는 중앙 상단으로 전환하고 Armor 정보는 숨긴다.

### 최근 변경의 현재 계약

- TargetInfoComponent 하나의 Armor List에 장갑 이름·러프 HP·시작/종료 본·소켓·최소 크기를 직접 입력. 별도 소스 생성/주입 없이 이 배열 자체를 읽는다.
- Target/Armor 머티리얼 색상·알파 유지. 공유 선 두께는 최소 0.1px.
- 리드라인은 선택한 상단/하단 가장자리를 따라 반대편 끝까지 연결. 좌우·상하 변경은 보간.
- Target/Armor의 Widget Line Placement enum은 독립 설정. 위젯 위=하단 연결, 위젯 아래=상단 연결.
- Tab 토글은 최초 intro를 반복하지 않으며 Armor별 최대 0.06초 시간차. 끄기는 블링크 후 Hidden.
- 과거 DLL/PIE 검증 결과는 당시 구현에만 적용한다. 최신 변경의 적용·검증 여부는 마지막 정리 항목을 따른다.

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

### P3 장갑 소켓 구간 및 항목 배치 — 2026-10-03

- 장갑마다 TerTargetArmorComponent 추가. 이름·러프 체력·변경 이벤트는 기존 정보 계약을 재사용한다.
- 서로 다른 소켓: 양 끝 본 사이의 공통 조상을 포함한 경로에 양의 웨이트가 있는 LOD0 정점을 캐시한다.
  현재 본 포즈로 스키닝한 정점·끝 소켓 위치·경로에 부착한 가시 메시를 월드 바운드로 합산한다.
  경로 밖 분기 본은 제외한다. Physics Asset이나 전체 메시 바운드로 대체하지 않는다.
- 동일 소켓: 부착된 가시 메시의 렌더 바운드. 없으면 MinimumBoundsSize 로컬 박스의 월드 바운드.
- 잘못된 소켓/메시 또는 CPU 데이터 부재는 BoundsError와 무효 바운드로 표시한다.
- 전체 적 HUD가 같은 몬스터의 장갑 컴포넌트를 수집하고 장갑별 위젯·MID·시계를 소유한다.
- 전체 적 우선, 장갑은 실제 월드 높이 내림차순, 높이가 완전히 같으면 화면 왼쪽 우선으로 배치한다.
  연출 순서는 별도로 한 번 섞으며 전체 적 Hold 이후 ArmorRevealInterval 간격으로 시작한다.
- 장갑 패널 높이는 전체 몬스터 월드 Z 비율로 계산하고 몬스터 화면 바운드와 안전 영역 안에 제한한다.
  몬스터·플레이어·추가 회피 대상·먼저 배치한 정보 패널을 피한다. 공간이 없으면 패널만 숨긴다.
- Tab 재표시는 장갑도 Settled 점 상태. 대상 교체/해제/위젯 종료 시 장갑 위젯과 구독을 정리한다.
- UE 5.8 TerGameEditor/TerGame 모듈 UHT·C++·DLL 링크 성공. 실제 새 DLL을 로드한 전용 테스트 에디터 사용.
- 실제 Manny 메시에서 lowerarm_l↔hand_l 범위 역순 동일, 없는 소켓 오류,
  동일 hand_l에 부착한 Cube 렌더 바운드 일치, 메시 숨김 시 최소 박스 복귀,
  몬스터 숨김/재표시 회복 및 체력 변경을 검증했다.
- PIE에서 전체 적 1개+장갑 3개 생성, 항목 종류, 장갑 HP 17/100→0.17 갱신,
  패널의 몬스터 높이 제한·몬스터 비겹침·패널끼리 비겹침,
  토글 재표시의 시작 연출 생략 및 대상 해제 후 장갑 위젯 제거를 assertion으로 확인했다.
- 로그 표식: P3_RANGE_REVERSE_PASS, P3_SINGLE_ATTACHED_RENDER_BOUNDS_PASS,
  P3_HIDDEN_FALLBACK_RECOVERY_HEALTH_PASS, P3_DISCOVERY_AND_ITEM_KIND_PASS,
  P3_PART_HEALTH_PASS, P3_HEIGHT_MONSTER_AND_PANEL_AVOIDANCE_PASS,
  P3_TOGGLE_NO_REPEAT_INTRO_PASS, P3_CLEAR_REMOVES_ARMOR_WIDGETS_PASS.
- 남은 검증: 최종 시각 품질, 최초 장갑 시간차 연출의 중간 프레임, 동일 높이 좌우 정렬 사례,
  여러 애니메이션/LOD·DPI·공간 부족·회피 대상 이동, Cook/패키징 및 비용 측정.
- LOD0 CPU Access 유지 필요. Morph/Cloth/WPO/GPU Deformer 변형은 현재 CPU 바운드에 반영하지 않는다.
  런타임 스킨 웨이트 프로필 변경은 RebuildBoundsCache 호출 필요. 장갑 목록 변경은 대상 재설정으로 재수집.
- 테스트 객체와 설정은 임시 에디터/PIE에만 적용했다. 사용자 맵·몬스터 BP·메시 에셋은 저장하지 않았다.
  GAS HP 연동·파괴 표시(P5)·화면 이탈 처리(P4)는 이번 범위에 포함하지 않는다.

### P3 장갑 방향별 배치 보완 — 2026-10-03

- 장갑 마커 바운드는 유지하고 정보 패널의 기본 방향을 전체 몬스터 화면 바운드 중앙 기준으로 결정한다.
  좌측 장갑은 좌측, 우측 장갑은 우측. 높이는 기존 실제 월드 Z 비율과 몬스터 높이 제한을 유지한다.
- 공간 부족 시 같은 방향의 다른 높이 → 반대 방향 → 양쪽 모두 불가능할 때 패널 숨김 순서다.
- 장애물 상하 경계의 후보를 검사해 세로 이동이 가장 작은 유효 위치를 선택한다.
  화면 경계로 Clamp한 후보도 지정 방향에 완전히 있어야 하며 기존 회피 영역 모두를 검사한다.
- 기존 방향의 수평 정적 위치/초과 거리 보정을 유지한다. 장갑의 세로 복귀는 명료한 경로만 보간하고,
  전체 적 전용 상단 복귀 측면 탐색이 장갑 기본 방향을 변경하지 않도록 분리했다.
- TerTargetInfoWidget.cpp 단일 파일 C++ 컴파일 및 diff 검사 통과.
- 실행 중인 사용자 에디터의 Live Coding 세션으로 임시 컴파일 출력만 생성됨.
  이번 방향별 보완의 DLL 적용·PIE·최종 화면은 미검증. 앞선 P3 배치 검증으로 대체하지 않는다.
- 남은 사례: 네 사분면 초기 배치, 같은 방향 다중 패널/플레이어 회피,
  화면 가장자리 반대 방향 전환, 공간 없음/복구, 움직임 중 보간과 DPI 변화.

### P3 전체 정보 우선순위·부품 위/아래 꺾임 — 2026-10-03

- 전체 이름·체력 후보를 몬스터 바운드 우상단 → 좌상단 → 화면 상단 제외 영역 중앙으로 변경했다.
  후보 전체가 해당 표시 영역 안에 들어가고 모든 회피 영역과 겹치지 않아야 한다.
  중앙 후보의 패널 상단은 InfoGap이며 상단 제외 영역에 패널 전체가 들어가야 한다.
- 같은 방향의 수평 정적 위치/초과 거리 보정을 재사용한다. 우상단이 복구되면 우선순위를 재평가한다.
- 장갑의 상하 판정은 투영된 부품 바운드 중심과 전체 몬스터 바운드 중심이다.
  상단 부품은 부품 Min.Y-Gap-PanelHeight, 하단 부품은 부품 Max.Y+Gap을 기본 패널 Y로 사용한다.
- 같은 좌우 방향에서 원하는 위/아래 높이를 먼저 탐색하고, 공간이 없을 때만 같은 방향의 다른 높이,
  이후 반대 방향으로 이동한다. 리드라인 좌표를 억지로 뒤집지 않고 패널 배치로 꺾임을 결정한다.
- 장갑 SafeTop을 전체 정보 패널 하단+Gap 이상으로 설정하여 이름·체력이 가장 위에 있도록 했다.
  이전 실제 월드 Z 비율의 패널 배치와 몬스터 화면 높이 안쪽 제한은 최신 요구에 따라 폐기했다.
  실제 메시 마커 바운드와 장갑 우선순위용 월드 높이 정렬은 유지했다.
- 유효 Goal까지 안전한 이동은 InfoFollowSpeed로 보간한다. 캐릭터를 가로지르거나 현재 위치가 접촉하면
  안전한 Goal로 즉시 보정한다. 유효 후보가 없으면 패널을 숨긴다.
- 최종 TerTargetInfoWidget.cpp C++ 단일 파일 컴파일 및 diff 검사 통과.
- 사용자 에디터 Live Coding 세션이 활성화되어 임시 컴파일 출력만 생성되었다.
  이번 변경의 DLL 적용·PIE·화면 검증은 미실행. 앞선 P3 검증으로 대체하지 않는다.
- 남은 검증: 우/좌/중앙 전환과 복귀, 네 사분면 위/아래 꺾임, 공간 부족 시 높이 반전,
  화면 비표시 영역 크기, 플레이어/등록 위젯 회피, 움직임 중 보간 및 DPI 변화.

### P3 전환 보간 및 장갑 마커 제한 — 2026-10-03

- 초기 표시 위치 설정을 제외한 패널 이동을 지수 보간으로 통일했다.
  좌우/상단 중앙 전환·높이 반전·접촉 탈출에도 즉시 Goal 대입을 하지 않는다.
- 기존 위치를 SafeTop/Bottom으로 즉시 Clamp하거나 목적지 0.5px 이내에서 스냅하던 동작을 제거했다.
  수평 초과분은 Goal에 반영하고 최종 위치는 이전 프레임 위치에서 한 번 보간한다.
- Alpha=1-Exp(-Max(0.1,InfoFollowSpeed)*Max(0,DeltaTime)). BP 속도 최소값 0.1.
  기존 BP의 0 값도 즉시 이동하지 않는다.
- 직선 이동이 막히면 직교 절점/회피 영역 모서리의 안전한 두 구간 경로를 탐색해 보간한다.
  한 절점 경로가 없으면 현재 위치를 유지한다. 여러 절점이 필요한 복잡한 미로 탐색은 범위 밖이다.
- 움직이는 회피 대상이 현재 패널과 접촉하면 Goal로 보간 탈출한다.
  모든 이동의 부드러움을 우선하므로 탈출 중 일시적인 겹침이 가능하다.
- 장갑 ScreenBounds를 전체 마커 바운드 안쪽 영역과 교차시킨다. MarkerThickness와 브러시 패딩도 포함한다.
  교집합이 없거나 너무 작으면 장갑 표시를 생략한다. 실제 TargetWorldBounds/본 영역 계산은 유지한다.
- 상속된 UUserWidget.Padding과의 이름 충돌을 MarkerMargin으로 수정했다.
  최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 활성 사용자 Live Coding 세션으로 임시 컴파일만 수행됨. DLL 적용·PIE·최종 화면은 미검증이다.
- 남은 검증: 좌우/상단 중앙 전환 중간 프레임, 접촉 보간 탈출, 경유점 선택/경로 없음,
  애니메이션/부착 메시가 전체 바운드를 벗어날 때 장갑 마커 제한 및 DPI 변화.

### P3 전체·장갑 마커 축소 동기화 — 2026-10-03

- 장갑 시작 연출의 시간차는 유지하되 Shrink/Settled 단계와 경과 시간은 전체 마커를 따라간다.
- 전체 마커의 현재 Shrink Duration/Curve를 사용하여 축소 시작·진행률·점 도달 프레임을 통일한다.
- 부모가 아직 축소 전이면 장갑의 독립 시계가 먼저 Shrink/Settled로 넘어가지 않도록 Hold에서 기다린다.
- 전체 축소 시작 후에는 미완료 ArmorStartDelay를 건너뛰어 유효 장갑 모두를 동기화한다.
  지연/시작 단계가 길면 장갑 시작 연출이 축소 단계로 전환될 수 있다.
- 최종 C++ 단일 파일 컴파일 및 diff 검사 통과.
- 활성 사용자 Live Coding 세션으로 임시 컴파일만 수행. DLL 적용 및 PIE 중간 프레임 검증은 남아 있다.
- 남은 사례: 정상 시간차, 긴 시작 지연, Hold/Shrink 0초, Curve 변경, 반복 Tab의 동시 Settled.

### P3 세 종류 회피 갭 분리 — 2026-10-03

- BP Layout 설정: Monster Bounds Gap(기존 InfoGap, 기본 24px), Player Bounds Gap(4px), Widget Gap(8px).
- 몬스터/등록 Actor, 로컬 플레이어, 등록 Widget/먼저 배치한 정보 패널에 각각 대응하는 갭을 적용한다.
- 기존 InfoGap 프로퍼티 이름을 유지하고 BP 표시명만 변경하여 기존 에셋에 저장된 몬스터 갭을 보존한다.
- 등록 Actor와 Widget의 추가 회피 영역 목록을 분리했다. Clear/매 Tick 갱신/장갑 전달 경로를 함께 수정했다.
- 장갑 위젯은 부모의 세 갭을 매 Tick 받는다. 이름·체력 패널 아래의 장갑 배치 간격은 Widget Gap을 사용한다.
- 모두 화면 px 단위이며 DPI Scale을 반영한다. 0은 추가 패딩 없음, 음수는 런타임 0으로 제한한다.
- 최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 사용자 Live Coding 세션으로 임시 컴파일만 수행됨. DLL 적용·PIE 개별 갭 변화의 시각 검증은 남아 있다.

### P4 일부: 락온 TargetInfo 지속 표시 — 2026-10-03

- 전체 이름·체력은 유효 락온/HUD 활성 중 표시 공간 문제로 숨기지 않고 중앙 상단 HUD로 전환한다.
- 바운드 무효/화면 이탈/패널이 표시 영역보다 큼/우상단·좌상단 후보 실패 경로에 대체 배치를 연결했다.
- 중앙 대체 위치는 화면 중앙 X, 상단 InfoGap 여백이며 안전 영역·회피 공간 부족으로 숨기지 않는다.
  지속 표시를 우선하므로 이 대체 HUD는 회피 대상과 겹칠 수 있다.
- 전환은 동일 지수 보간. 일반 후보가 복구되면 기존 배치 흐름으로 복귀한다.
- 대체 표시 중 리드라인은 숨긴다. 전체 정보는 시작 마커 연출 중에도 유지한다.
- 장갑의 기존 표시 공간 제한은 유지. HUD 끄기/락온 해제/대상 소멸은 지속 표시 예외가 아니다.
- 최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 사용자 Live Coding 세션으로 임시 컴파일만 수행했다. DLL 적용/PIE는 미실행.
- 남은 검증: 카메라 뒤/전체 화면 이탈, 공간 부족/복구 보간, 작은 화면/큰 패널,
  반복 Tab와 해제, 대체 정보 데이터 갱신. 화살표·정밀 근평면 처리는 후속 P4다.

### 최초 패널 선·박스·정보 연출 — 2026-10-03

- 최초 리드라인 블링크 완료 → 하단 선 0.08초 → 위로 박스 확장 0.08초 → 내용 블링크 0.13초 구현.
- Info Line/Box/Blink Duration을 BP Reveal 설정에 노출하고 장갑 위젯에 동일 설정 전달.
- 하단 선은 얇은 Slate 색상 박스, 패널 배경은 기존 WBP Border, 내용은 Border.GetContent() 전체를 사용한다.
- 전체 패널 DesiredSize로 회피를 유지하며 RenderScale/Opacity만 애니메이션한다.
- 이후 Tab/대상 교체에서는 최초 연출 이력에 따라 생략. 중앙 상단 대체 HUD 및 리드라인 없는 경우는 즉시 표시.
- 최초 일반 배치의 내용은 연출이 끝날 때 나타나므로 이전 시작 중 즉시 표시 규칙은 해당 구간에서 변경됨.
- 최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 활성 사용자 Live Coding 세션으로 임시 컴파일만 수행했다. DLL 적용·PIE·최종 시각 검증은 남아 있다.
- 남은 사례: 세 단계 중간 프레임, 좌우 선 방향, 장갑, 0초 설정, 시작 중 Tab,
  데이터 갱신 및 중앙 대체 전환, 다양한 WBP 배경/내용과 DPI.

### 전체 TargetInfo 일반 표시 영역 우선 탐색 — 2026-10-03

- 원인: 전체 정보의 정확한 우상단·좌상단 두 후보가 실패하면 일반 표시 영역의 다른 빈 공간을
  검사하지 않고 중앙 상단 HUD로 전환했다.
- 우/좌 모서리를 우선한 뒤 현재 위치·화면/안전 영역 경계·모든 회피 영역의 경계 X/Y 조합을 검사한다.
  일반 표시 영역에서 모든 회피 대상을 피할 수 있는 위치가 있으면 리드라인과 일반 배치를 유지한다.
- 추가 후보는 현재 수평 위치 및 몬스터 위쪽 기본 높이에 가까운 순서로 선택한다.
- 일반 후보가 모두 실패할 때만 지속 표시 중앙 상단 HUD를 사용한다. 바운드 무효/화면 전체 이탈은 기존 대체 유지.
- 전체 정보를 먼저 배치하고 장갑이 해당 패널을 회피하는 우선순위는 유지했다.
- 위치 전환 보간과 최초 패널 연출 로직은 그대로 사용한다.
- 최종 C++ 단일 파일 컴파일 및 diff 검사 통과. 활성 Live Coding으로 임시 출력만 확인했다.
  이번 탐색 확장의 DLL 적용·PIE 화면 검증은 남아 있다.
- 남은 사례: 두 모서리는 막혔지만 측면에 공간이 있는 경우, 장갑 다수, 일반 영역 전체 부족/복구.

### TargetInfo 통합 제어·전체/장갑 머티리얼 분리 — 2026-10-03

- 외부 제어 지점은 전체 TargetInfo HUD 하나다. 기존 장갑 생성·Tick·On/Off·대상 교체/해제·동시 축소 관리 유지.
- 전체 HUD에 Target Marker Material / Target Leader Material / Armor Marker Material / Armor Leader Material 노출.
  기존 전체 머티리얼 필드 이름을 유지하여 WBP 저장 값 보존. 장갑 override 미지정은 전체 설정을 공유한다.
- SetInfoMaterials BP 함수로 네 머티리얼을 한 번에 변경한다. 기존 장갑은 즉시 MID/Brush를 재생성하고
  이후 장갑도 현재 부모 설정을 받는다. 자식 호출은 부모로 전달한다.
- RefreshMaterials는 이전 리소스를 비워 제거/교체도 반영한다. 대상이나 연출 시계는 초기화하지 않는다.
- 마커가 없어도 리드라인은 자체 머티리얼로 표시하도록 NativePaint의 공통 MarkerMID 조기 종료를 분리했다.
- 사용자 WBP/머티리얼 에셋은 수정하거나 복제하지 않았다. 다른 스타일은 네 설정에 에셋을 직접 지정한다.
- 최종 UHT/C++ 단일 파일 컴파일 및 diff 검사 통과.
- 활성 사용자 Live Coding 세션으로 임시 출력만 확인했다. DLL 적용·PIE 새 머티리얼 렌더링은 미검증.
- 남은 검증: 네 에셋별 스타일, 기존/신규 장갑의 런타임 교체, 제거/대체, 반복 On/Off와 대상 변경.

### TargetInfo 장갑 참조 목록 주입 — 2026-10-03

- 전체 TerTargetInfoComponent에 SetArmorList/GetArmorList 및 OnArmorListChanged를 추가했다.
- 주입 타입은 기존 장갑 정보 원천인 TerTargetArmorComponent 참조 배열이다.
  정보 원천은 유지하고 TargetInfo는 약한 참조 목록만 소유한다. 체력/소켓/바운드 값은 복제하지 않는다.
- HUD의 Actor.GetComponents 자동 수집을 제거하고 GetArmorList로 전달된 장갑만 생성한다.
- null/중복/self를 무시하고 같은 목록은 변경 이벤트를 보내지 않는다. 빈 배열은 장갑 표시 전체 제거다.
- 목록 변경은 이전 장갑 위젯과 OnInfoChanged 구독을 정리한 뒤 다음 Tick에서 새 목록으로 구성한다.
  전체 대상/마커 시계/락온 상태는 초기화하지 않는다.
- 루트 HUD만 목록 이벤트를 구독하며 대상 교체/해제/NativeDestruct 때 구독도 해제한다.
  유효하지 않은 장갑 대상은 표시 위젯에서 제거한다. 파괴 표시 연출은 P5로 유지한다.
- 새 사용법: 몬스터의 장갑 생성 완료 시 전체 TargetInfo.SetArmorList(Make Array 장갑 참조),
  HUD.SetLockOnTarget(전체 TargetInfo). 런타임 추가/제거도 SetArmorList로 새 배열 전달.
- TerTargetInfoComponent.cpp 및 TerTargetInfoWidget.cpp 최종 UHT/C++ 단일 파일 컴파일과 diff 검사 통과.
- 활성 사용자 Live Coding 세션의 임시 컴파일 결과만 확인했다. DLL 적용/PIE는 미실행.
- 남은 검증: null/중복/동일 배열, 빈 배열, 잠금 중 목록 교체, 장갑 소멸,
  장갑 체력/이름 이벤트 갱신, 반복 락온/해제와 이전 구독 잔존 여부.

### BP Details 장갑 기본 목록 — 2026-10-03

- 전체 TargetInfoComponent에 Armor List(InitialArmors: 컴포넌트 참조 배열)를 BP Details 설정으로 추가했다.
- 같은 Actor의 장갑 참조를 기본값에서 지정할 수 있다. BP 선택기 미지원 화면은 Component Property에 이름 입력.
- GetArmorList는 런타임 주입 전에는 기본 참조를 해석하고 이후에는 주입된 약한 참조 목록을 반환한다.
- SetArmorList의 빈 배열도 기본 목록을 덮어쓰므로 장갑 제거 시 기본값이 다시 표시되지 않는다.
  변경 이벤트는 이전 유효 목록과 새 유효 목록이 다를 때만 보낸다.
- 최종 UHT/C++ 컴파일 및 diff 검사 통과. 활성 Live Coding 임시 출력만 확인했다.
  실제 BP Details 선택/저장/PIE와 DLL 적용은 미검증이다.

### BP 메타데이터 정리·장갑 본/소켓 연결 목록 — 2026-10-03

- 전체 설정을 Target/Armor/Widget 책임별 Category로 정리하고 주요 UPROPERTY 표시명/한국어 툴팁 추가.
- 머티리얼은 Target/Armor, 공통 색상·두께/시간은 Widget. API도 대상 제어/목록/위젯 제어로 분류.
- 사용자 확인에 따라 장갑 원천을 유지하며 Armor List 항목에 InfoSource/StartSocket/EndSocket을 추가했다.
  공통 ArmorSocketMesh로 Robot SkeletalMeshComponent를 지정한다. 본 이름과 소켓 이름 모두 입력 가능.
- 이름·체력은 원천 유지. BeginPlay/런타임 목록 주입에서 활성 원천에 연결만 적용하고 바뀐 범위 캐시 갱신.
- 중복 연결은 첫 원천 항목 우선. 비운 소켓/메시 설정은 기존 원천 설정 유지.
- 이전 InitialArmors 저장값은 Legacy Armor Sources(Advanced)에 유지한다. 새 목록이 없을 때만 기본 목록으로 사용.
- 최종 UHT 및 TerTargetInfoComponent.cpp/메타데이터 수정 TerTargetInfoWidget.cpp 컴파일 통과.
  diff 검사 통과. 활성 Live Coding으로 DLL 적용/PIE 및 BP Details 시각 검증은 미실행.
- 남은 검증: BP 목록의 원천 선택/본 입력 저장, Robot 메시 적용, 실제 부위 범위,
  런타임 목록 교체·빈 목록·기존 설정 호환, Details 그룹/툴팁 표시.

### Armor List 직접 입력 구조로 수정 — 2026-10-03

- 사용자 요청 재확인: 별도 Info Source 컴포넌트 참조를 고르는 방식 대신 기존 Armor Info 설정을
  TargetInfo의 목록 항목에 직접 입력해야 한다. 이전 InfoSource 선택 설계는 폐기했다.
- 항목 필드: DisplayName, Health, MaxHealth, StartSocket, EndSocket, MinimumBoundsSize.
  공통 Robot 메시 설정은 ArmorSocketMesh이고 미지정 시 TrackedMeshes의 첫 스켈레탈 메시를 선택한다.
- BeginPlay에 항목별 RF_Transient TerTargetArmorComponent를 자동 생성/등록해 기존 HUD·본 범위 계산을 재사용한다.
  사용자가 장갑 컴포넌트를 추가/선택할 필요는 없다. EndPlay에서 생성 원천을 정리한다.
- SetArmorHealth(목록 인덱스,체력,최대체력)로 전체 TargetInfo를 통해 장갑 정보를 갱신한다.
  잘못된 인덱스는 false. 배열은 초기 설정이며 실행 중 현재 값은 내부 원천에서 읽는다.
- 외부 시스템의 SetArmorList 참조 주입은 호환 유지하며 기본 자동 원천 목록보다 우선한다.
  이전 Legacy Armor Sources도 새 직접 입력 목록이 없으면 유지한다.
- 최종 UHT/C++ TerTargetInfoComponent.cpp 단일 파일 컴파일 및 diff 검사 통과.
- 활성 사용자 Live Coding으로 임시 컴파일만 확인했다. DLL 적용·BP 입력 화면·PIE는 미검증이다.
- 남은 검증: 직접 입력 저장/재실행, 항목별 자동 생성과 본/소켓 범위, 체력 이벤트,
  외부 주입/빈 목록 전환, 컴포넌트/Actor 종료 시 원천 및 HUD 정리.
### 리드라인 상단 연결 및 보간 — 2026-10-03

- TargetInfo/Armor 모두 가까운 상단 모서리에 연결하도록 변경. 위·아래 모서리 자동 스왑 제거.
- 좌우 모서리 전환은 패널 상단 가장자리를 따라 보간하며 대각선 → 가로선 순서를 유지.
- BP Leader Connection Interp Speed 추가(기본 12), Armor에도 전달.
- 검증: UE 5.8 SingleFile C++ 컴파일 통과. Live Coding 실행 중이므로 임시 출력 검증이며 DLL 링크·PIE 시각 검증은 아직 미실행.
### Armor 머티리얼 색상 덮어쓰기 수정 — 2026-10-03

- 에디터에서 WBP_TargetInfoHUD의 Armor 전용 머티리얼 지정 및 UI 도메인을 확인.
- 두 Armor 머티리얼의 MarkerColor는 붉은색이지만 C++가 매 프레임 공통 청록색으로 덮어쓰는 경로를 확인.
- 전용 Armor 마커/리드라인은 각각 원래 색상·알파 유지. 미지정한 항목만 공통 색상 적용.
- 최초 패널 하단 선도 리드라인 MID의 실제 색상 사용.
- 검증: SingleFile C++ 컴파일 통과. Live Coding 임시 출력이므로 DLL 적용·PIE 시각 검증은 남음.
### Tab 블링크 시간차 — 2026-10-03

- TargetInfo는 지연 없이 시작하고 Armor마다 0~0.06초 무작위 지연 적용.
- BP Toggle Blink Timing Variation으로 최대 시간차 조절. 0은 동시 전환.
- 켜기는 기존 리드라인 블링크 유지, 끄기는 현재 표시 상태에서 블링크 후 Hidden.
- 루트는 지연된 자식들의 숨김 완료까지 Tick 유지. 빠른 재토글은 이전 전환을 대체.
- 검증: UE 5.8 UHT/SingleFile C++ 컴파일 및 diff check 통과. Live Coding 임시 출력이며 DLL 반영·PIE 시각 검증은 아직 미실행.
### TargetInfo 머티리얼 색상 보존 — 2026-10-03

- 이전 수정은 Armor 전용 머티리얼만 예외 처리하여 TargetInfo의 색상 덮어쓰기가 남아 있었음.
- Target/Armor 모두 MarkerColor 쓰기 제거. 리드라인 렌더 Tint의 공통 색상 알파 곱도 제거.
- 모든 마커·리드라인 색상과 알파는 각 머티리얼 또는 인스턴스가 소유.
- 기존 MarkerColor 필드는 저장 호환 유지, BP 표시명은 Fallback Panel Line Color로 변경. 리드라인 없는 최초 패널 하단 선에만 사용.
- 검증: UE 5.8 UHT/SingleFile C++ 컴파일 통과. 실제 에디터 DLL 반영·PIE 색상 확인은 미실행.
### Overlay 및 Border 없는 HUD 지원 — 2026-10-03

- WBP_TargetInfoHUD 위젯 트리: Overlay_0 → InfoContent(VerticalBox), 기존 InfoPanel Border 제거를 확인.
- 원인: UBorder 전용 바인딩 및 CanvasSlot 없을 때 조기 반환으로 위치/리드라인 갱신 중단.
- InfoPanel을 UWidget으로 변경하고, 없으면 WidgetTree에서 InfoContent를 사용.
- Canvas는 기존 슬롯 위치, Overlay는 좌상단 정렬·패딩 0·RenderTranslation으로 동일한 보간 위치 적용. 일반 배치와 중앙 상단 폴백 모두 처리.
- Border GetContent 의존 제거. 패널 직접 자식들의 표시 알파를 제어하며 배경은 WBP 디자인 유지.
- 검증: UE 5.8 UHT/SingleFile C++ 컴파일 통과. 바인딩 타입 변경은 에디터 종료 후 정식 빌드·재시작 필요. 최신 DLL/PIE 검증은 미실행.
### 리드라인 반대편 끝까지 연장 — 2026-10-03

- TargetInfo/Armor 리드라인의 가로 구간을 패널 상단의 반대편 끝까지 연장.
- 기존 가까운 연결점으로 대각선/절점을 계산하고 최종 끝점만 연장하여 진입 각도 유지.
- 좌우 전환 시 연결점·반대편 끝점 모두 기존 연결 비율로 보간.
- 90도 블링크 판단은 가까운 연결점 기준 유지하여 연장 때문에 숨김 조건이 바뀌지 않도록 처리.
- 검증: UE 5.8 UHT/SingleFile C++ 컴파일 통과. 임시 출력 검증이며 DLL 반영·PIE 시각 검증은 미실행.
### 위젯의 리드라인 위·아래 배치 enum — 2026-10-03

- ETerInfoLinePlacement: AboveLine(위젯 하단 연결), BelowLine(위젯 상단 연결).
- BP Target Widget Line Placement / Armor Widget Line Placement로 독립 설정. 기존 동작 유지 기본값 BelowLine.
- Armor는 부모 설정을 매 프레임 읽어 런타임 변경 반영. 연결 Y도 기존 연결 속도로 보간.
- 가로선 반대편 끝까지 연장·각도 블링크·몬스터 회피 규칙 유지.
- 최초 패널 선/확장 pivot도 연결 가장자리를 따라 위·아래로 확장.
- 검증: UE 5.8 UHT/SingleFile C++ 컴파일 통과. 새 enum/필드 반영은 에디터 종료 후 정식 빌드·재시작 필요. PIE 시각 검증 미실행.
### 1px 미만 선 두께 지원 — 2026-10-03

- BP 최소값은 0.1이었지만 C++의 여섯 경로가 Max(1, MarkerThickness)로 강제하고 있었음.
- 마커/리드라인 파라미터, 최초 패널 선, 렌더 패딩, 장갑 클리핑 패딩을 최소 0.1px로 통일.
- 기본 2px 유지. WBP Shared Line Thickness에서 0.5 등 입력 가능.
- 에디터에서 Target/Armor 마커·리드라인 4개 머티리얼의 Custom 코드를 확인: Thickness 자체에는 1px 제한 없음. 기존 1px 안티앨리어싱 전이와 최소 점 반경 2px는 유지.
- 검증: UE 5.8 SingleFile C++ 컴파일 통과. DLL 반영·PIE 시각 검증 미실행.
### 코드·문서 재정리 및 정식 빌드 — 2026-10-03

- 반복 두께 보정을 GetLineThickness로 통일. Tab/리드라인/Info 점멸 수식을 GetBlinkPulse로 통일.
- 리드라인의 가까운 Connection과 반대편 End를 직접 계산하여 임시 대입과 의미 혼용 제거. 동작 유지.
- 최초 패널 연출의 설명을 연결 가장자리 기준으로 정리. BP Info Edge Line Duration 표시명 갱신, 저장 필드명/enum 값 유지.
- GetArmorList 주석을 주입/생성/Legacy 우선순위와 일치시킴.
- 인수인계 문서의 설정표·회피 실패·동시 축소 설명 수정. AI 명세의 프레임 흐름과 Border 전용 잔여 설명 정리. 진행도 상단에 현재 계약 요약 추가.
- 기본 BP 사용에서 수동 Armor 컴포넌트 추가는 불필요하지만 내부 C++ 클래스는 계속 사용한다는 점 명시.
- 검증: UE 5.8 TerGameEditor Win64 Development 정식 빌드 Result: Succeeded. UnrealEditor-TerGame.dll 및 관련 타깃 링크 완료. 최신 변경은 더 이상 임시 SingleFile 출력에만 있는 상태가 아님.
- diff check 통과. 현재 에디터는 종료 상태였으며 PIE/시각·Cook 검증은 실행하지 않음. 이전 시각 검증 기록과 최신 DLL 빌드 검증을 구분한다.
- 사용자가 수정한 WBP/머티리얼/맵/설정 에셋은 변경하지 않음. NarshaMCP의 기존 플러그인 의존성 경고는 이번 정리 범위에서 유지.
### TargetInfo 단일 컴포넌트 통합 — 2026-10-03

- 사용자 확정: TargetInfo 하나에서 전체/장갑 처리, 별도 원천 주입 불필요.
- TerTargetArmorComponent h/cpp 제거. 내부 장갑 컴포넌트 생성·등록·파괴, 약한 참조 주입, Legacy Armor Sources 제거.
- 기존 ArmorBindings/FTerTargetArmorBinding/각 설정 필드명 유지. 배열 자체가 실행 중 장갑 데이터 원천.
- 본 경로/스킨 버텍스/단일 소켓 부착 메시/최소 바운드 계산을 TargetInfoComponent로 이동. ArmorBoundsCaches의 인덱스별 캐시 사용.
- SetArmorHealth, SetArmorDisplayName, GetArmorWorldBounds, GetArmorBoundsError, RebuildBoundsCache를 단일 컴포넌트에서 제공.
- SetArmorList/GetArmorList는 컴포넌트 참조가 아닌 장갑 데이터 배열 API. 목록 교체는 캐시와 자식 위젯을 재구성.
- 모든 HUD는 같은 TargetInfoComponent를 참조. 루트 ArmorIndex=-1, 장갑은 실제 목록 인덱스. 표시 이름·HP·바운드 모두 같은 인덱스에서 조회.
- 전체 타겟의 체력 갱신과 장갑 갱신은 같은 OnInfoChanged 이벤트를 사용. 자식은 목록 변경 이벤트를 구독하지 않음.
- Source/Config 참조 검색 및 Content uasset/umap의 클래스/API 문자열 검색에서 저장된 Armor 클래스 참조를 발견하지 않음. 이 검색은 에디터 재시작 후 BP 로드 검증을 대체하지 않음.
- 검증: UE 5.8 UHT 및 두 C++ 파일의 SingleFile 컴파일 모두 Result: Succeeded. 에디터 Live Coding 실행 중이므로 임시 출력이며 정식 DLL 링크·에디터 재시작·PIE 회귀 검증은 남음.
- 직전 정식 빌드 성공 기록은 이번 단일 컴포넌트 통합 이전 결과다.
- 동시 헤더 편집 중 ArmorIndex가 빠지는 상황을 확인하여 해당 선언만 복원. 사용자의 카테고리/주석/배치 변경을 유지. 헤더의 사용자 편집 공백 경고는 유지.
- PIE 남은 체크: 추가 정보 컴포넌트 생성 없음, 장갑별 HP/이름 독립 갱신, 단일/구간 소켓 바운드, 빈 목록 제거/재등록, 머티리얼·보간·Tab 동작.

## 2026-10-03 — 패널 회피 4영역 적용

- 내부 80% 즉시 회피, 외곽 100% + 개체 Gap 지연 회피, 외곽 밖 표시 가능,
  화면 상하 25% 표시 불가로 분리했다. 비율·연속 접촉 대기 1초는 BP에서 설정한다.
- 개체별·패널별 타이머, 접촉 해제 초기화, 회피 시작 후 외곽까지 연속 탈출을 적용했다.
- 즉시 회피도 보간하고 일시 겹침을 허용한다. 중앙 상단 대체 TargetInfo 예외는 유지한다.
- 일반 경유점도 화면 안전 영역 안에서만 선택한다. 마커/리드라인 및 정보 소유권은 유지한다.
- 검증: Unreal UHT 및 TerTargetInfoWidget.cpp 단일 파일 컴파일 성공.
- 별도 판정 모델로 정확한 경계 접촉, 1초 만료, 접촉 해제 초기화, 개체별 시간 분리,
  탈출 중 재대기 방지를 확인했다. 실제 Slate/PIE 실행 검증을 대체하지 않는다.
- DLL 재링크·실제 PIE에서 지연/겹침 탈출/상하 경계의 시각 검증은 아직 수행하지 않았다.

## 2026-10-03 — 상하 경계 이동 처리 복원

- 사용자 요청으로 경유점의 중앙 안전 영역 제한을 철회하고 기존 화면 전체 범위 판정을 복원했다.
- 일반 목적지의 상하 제외 비율·중앙 상단 대체 HUD·장갑 표시 조건은 기존 로직을 유지한다.
- 내부 즉시 회피·외곽 지연 회피는 유지한다. 사라짐 증상의 실제 PIE 재현/원인 확인은 미검증이다.
- 검증: TerTargetInfoWidget.cpp 단일 파일 컴파일 및 diff 공백 검사 통과. Live Coding 중 임시 출력이므로 실행 중 에디터에 적용하거나 PIE로 확인한 결과는 아니다.

## 2026-10-03 — 장갑 리드라인 방향 기반 각도

- 기존 2D 대각선 방식과 TargetInfo 패널 중심→장갑 마커 방향 방식의 enum을 추가했다.
- 각도만 변경하며 위젯 배치·회피·전체 TargetInfo 선은 유지했다.
- 화면 수평선 기준 위/아래 및 좌/우 대응, 기울기 보간, 되꺾임 방지 길이 제한을 적용했다.
- 3D 역투영 없이 화면 좌표로 계산한다. 각도 느낌의 실제 PIE 검증과 DLL 적용은 남아 있다.
- 검증: UHT 및 Widget.cpp 단일 파일 컴파일 통과. 별도 수학 모델에서 기울기·대칭·수평/수직·길이 제한 확인. 실제 Slate 실행 검증은 아니다.
- 후속 요청: 기본 라인의 방향을 유지하면서 대각선/가로 길이를 연장하는 회피 배치로 범위 변경. 기준점 확인 대기이며 해당 배치 변경은 아직 구현하지 않았다.

## 2026-10-03 — 그림 기준 마커 방향과 연장 회피

- 후속 그림 기준으로 전체 타겟 마커 중심→장갑 점을 기준 방향으로 확정했다.
  직전의 이름·체력 패널 중심 기준 각도 구현은 대체했다.
- 장갑 점의 화면 수평선 기준 상/하 대칭 대각선과 가로선을 구성했다.
- 새 enum 모드에서 장애물 바깥 X 및 화면 경계, 기준선의 대칭 연장 높이를 배치 후보에 추가했다.
  선의 기울기를 유지할 수 있는 회피 위치를 선택한다. 기존 enum 모드의 후보 계산은 유지한다.
- 기존 회피 대기·움직임 보간·정보 우선순위와 독립 머티리얼은 유지했다.
- DLL 적용과 실제 PIE에서 그림과의 시각 비교는 아직 수행하지 않았다.
- 검증: Widget.cpp 단일 파일 컴파일 및 diff 공백 검사 통과. Live Coding 중 임시 출력으로 실행 중 DLL에 적용되지 않았다.
- 별도 기하 모델에서 가까운 왼쪽 후보 차단→먼 왼쪽 후보 허용, 상/하 대칭 및 기울기 유지를 확인했다. 실제 Slate/PIE 검증은 아니다.

## 2026-10-03 — 좌우 확장 배치 롤백 및 정보 높이 분리

- 사용자 요청으로 직전 추가한 먼 X/화면 경계 탐색·방향 적합성 배치를 롤백했다.
- 리드라인 각도 enum·중심 기준 방향·각도 및 이동 보간은 유지했다.
- 전체/장갑 정보 패널의 세로 구간을 화면 전체 폭의 회피 구간으로 예약한다.
  좌우 위치가 달라도 WidgetGap 간격으로 높이를 분리한다.
- 이 변경은 가로 선 높이를 분리하며 모든 대각선 교차를 방지하는 선분 검사는 아니다.
- 검증: Widget.cpp 단일 파일 컴파일·diff 공백 검사 통과. 별도 기하 모델에서 반대쪽 패널도 같은 높이 구간을 회피하는지 확인했다.
- DLL 재링크·에디터 적용·PIE 시각 검증은 수행하지 않았다.

## 2026-10-03 — TargetInfo 기능별 코드 정리

- Widget/Component의 헤더·cpp 4개를 함수/속성 및 기능별 구분으로 정리했다.
- 작성된 주석 구분 방식을 확장하고 내부 함수 책임과 상태 변수 용도를 명시했다.
- 장갑 위젯 생성, 공통 투영, 플레이어/외부 회피 수집, 지연 판정, 경유점 계산을 분리했다.
- 장갑의 부착 메시 바운드와 현재 포즈 스키닝 바운드도 각각 함수로 분리했다.
- BP 함수 시그니처·저장 속성의 이름/타입/기본값이 정리 전과 같은지 비교 통과했다.
- 본문 이동 대상 4개 외의 기존 함수 본문은 정리 전 스냅샷과 동일함을 비교 확인했다.
- 두 cpp 단일 파일 컴파일 및 diff 공백 검사 통과. 실제 PIE 동작·시각 검증은 미수행이다.
- 전체 TerGameEditor Development 빌드 성공: TerGame 및 NarshaMCP DLL 링크 완료. 에디터 종료 상태에서 실행했다.
- 추출한 장갑 생성·월드 투영·부착 메시·스키닝 코드의 토큰 및 처리 순서를 정리 전과 비교하여 동일함을 확인했다.

## 2026-10-03 — Armor 쉴드 데이터와 MVVM 전용 HUD

- Armor 항목의 float HP/MaxHP를 타입별 Shield Value(int) 배열로 교체했다. 전체 HP는 유지한다.
- Skill/Hard/Weak 표시 순서와 지정 색상, 전용 ViewModel·아이콘 상태 모델·FieldNotify View를 구현했다.
- 감소 아이콘의 깨진 이미지 전환→디졸브→제거, 증가 시 정상 아이콘 추가를 구현했다.
- 이미지/UI 머티리얼은 WBP 기본값에서 지정한다. 미지정 머티리얼은 페이드 대체다.
- 전용 WBP 에셋 생성 및 ViewModel 자동화 테스트 결과는 아래 후속 검증 기록을 따른다.
- 전체 C++ 빌드/DLL 링크 통과. commandlet은 기존 ViewportValue의 Slate 초기화 충돌로 실패했고,
  이번 검증 실행에 한하여 DisablePlugins=ViewportValue로 재시도했다. 기존 플러그인 코드는 수정하지 않았다.
- 전용 WBP_ArmorInfoHUD를 생성·저장했다. Overlay → InfoContent(VerticalBox) → ArmorName / ShieldRow 구조다.
- 기존 WBP_TargetInfoHUD의 Armor Widget Class를 전용 WBP로 연결했다. 변경 전 에셋은
  Saved/Backups/ArmorShieldHUD/WBP_TargetInfoHUD.before-shields.uasset에 보관했다.
- 별도 commandlet에서 저장 에셋을 재로드하여 부모 클래스, 트리 자식 순서, Armor Widget Class
  보존을 확인했고 두 WBP 컴파일에서 Blueprint 오류가 없었다.
- Ter.UI.TargetInfo.ArmorShields 자동화 테스트 1개 통과: 순서·개수·색상, 연속 감소,
  반복 동기화, 디졸브 완료 제거, 증가, 음수 보정, 잘못된 인덱스, 초기화 검증.
- diff 공백 검사 통과. 텍스처/디졸브 머티리얼이 아직 없어 실제 PIE 쉴드 외형은 검증하지 않았다.
- Python의 WidgetTree/RootWidget 비공개 접근 제한 때문에 트리 연결은 Narsha 에디터의
  객체 속성 API로 수행했다. 검증 commandlet에서는 기존 ViewportValue만 비활성화했다.

## 2026-10-03 — 쉴드 색상 BP 노출

- 전용 Armor WBP에 Weak / Hard / Skill 색상 기본값을 각각 노출했다.
- ViewModel 색상 갱신과 이미지/머티리얼 반영 경로를 연결했다.
- Widget.cpp / ViewModel.cpp 단일 파일 컴파일 및 diff 공백 검사 통과.
- 에디터 실행 중이어서 전체 DLL 링크와 BP 설정의 실제 PIE 검증은 수행하지 않았다.
  새 UPROPERTY를 반영하려면 에디터 종료 후 전체 빌드 및 재시작이 필요하다.

## 2026-10-04 — PlayerController C++ 락온 HUD 연결

- 로컬 컨트롤러 HUD 생성, 실제 Combat 락온 대상 이벤트 구독·해제, Pawn 교체 동기화 구현.
- WBP 기본 클래스 지정 및 컨트롤러 BP에서 클래스/인스턴스 참조 설정·조회 가능.
- HUD 인스턴스의 자체 입력 토글을 끄고 Combat 상태로 표시를 제어한다.
- 변경 범위: TerPlayerController.h/.cpp 및 TargetInfo 문서 3개. 기존 에셋은 수정하지 않았다.
- 컨트롤러 단일 파일 컴파일, 전체 -NoLink 빌드, 새 UFUNCTION/속성 UHT 생성, 공백 검사 통과.
- 단일 파일 검사에서 드러난 Pawn 타입 미정의 오류는 GameFramework/Pawn.h 명시 포함으로 수정했다.
- 에디터 실행 중이므로 DLL 링크/PIE 시각 검증은 미수행. 저장·종료 후 일반 전체 빌드가 필요하다.

### 후속 수정 — HUD 클래스 하드코딩 제거

- WBP 경로/FClassFinder 제거. 컨트롤러 BP의 LockOnHUDClass 지정 시에만 HUD 생성.
- 표시·해제는 플레이어 휠클릭 락온 상태로 제어하며 생성 HUD의 Tab 토글은 비활성화한다.
- 전체 -NoLink 빌드 및 공백 검사 통과. DLL 링크·PIE 검증은 미수행이다.

## 2026-10-04 — 최신 develop 통합 검증

- origin/develop 07f07ff에 feat/hud-lockon d99aa93을 일반 머지했다. 충돌 없음.
- TerGameEditor Win64 Development 전체 빌드 및 TerGame/NarshaMCP DLL 링크 통과.
- PC_Character 및 TargetInfo/ArmorInfo WBP 컴파일에서 오류 없음.
- PC_Character의 LockOnHUDClass가 WBP_TargetInfoHUD로 지정된 것을 재로드하여 확인했다.
- Ter.UI.TargetInfo.ArmorShields 자동화 테스트: 성공 1 / 실패 0.
- staged diff 공백 검사 통과. 실제 PIE 휠클릭·표시 연출의 시각 검증은 미수행이다.
- 기존 TransformMotion 코드의 최적화 매크로 deprecated 경고와 NarshaMCP 의존성 경고는 유지했다.

## 2026-10-08 — 3행 정보와 시간차 문자 복원

- 구현: 이름·HP, S/H/W 전체 쉴드 합계, 미터 거리 3행. TargetInfo·장갑 이름에 공통 복원 적용.
- 기존 사용자 WBP/머티리얼 변경은 유지하며, 에셋 트리는 직접 수정하지 않았다.
- BP 조절값: TextRevealDuration, TextRowStartInterval, TextShuffleInterval,
  TextScrambleCharacters. 기존 위젯 글꼴/색을 동적으로 생성한 두 행에 적용한다.
- 추가 테스트 Ter.UI.TargetInfo.TextReveal: 타입별 쉴드 합산·감소, 음수 보정,
  행별 겹침 시작, 최신 원문 갱신, 재활성화, 숨김 시 정지, 0초 복원, 빈 문자 목록,
  한글·이모지 글자 경계와 공백 보존.
- UHT/C++ -NoLink 및 전체 DLL 링크 성공. 초기 테스트는 Slate 패널을 만들지 않아
  UWidget::IsVisible이 false인 문제를 확인했고, 테스트에 실제 Slate 패널을 구성했다.
- 최종 자동화 테스트: ArmorShields, TextReveal 모두 Success (2개 성공 / 실패 0).
- L_HUDTest PIE의 실제 WBP_TargetInfoHUD에서 이름·HP, S4 H5 W23, 거리 3행과
  장갑 이름 표시를 확인했다. 실제 게임 창 캡처에서 문자 복원 중인 모습도 확인했다.
- 시각 확인을 위해 PIE 인스턴스의 복원 시간을 일시적으로 늘렸으며, PIE 종료로 폐기했다.
  에셋 기본값은 변경하지 않았다. 타이밍 겹침과 한글 처리는 자동화 테스트로 검증했다.
- 기존 M_TargetInfoLeader의 오래된 경로를 찾지 못하는 CDO 로그는 별도 기존 문제로 남겼다.

### 후속 요구 — 네모 옆의 임시 소형 정보 위젯

- 기존 리드라인의 이름·HP는 유지하며 새 3행만 MarkerInfoPanel로 분리했다.
- RoundedSquare에서 문자 복원 시작, Shrink에서 함께 페이드, Settled에서 숨김.
- 기본 글꼴 크기 9 / 오른쪽 간격 6을 BP에서 조절한다. 에셋 트리는 수정하지 않았다.
- 두 문자 복원 시계를 분리하고, 네모 단계·축소·독립 시계 자동화 검증을 추가했다.
- 전체 DLL 빌드 성공. ArmorShields / TextReveal 자동화 테스트 모두 Success.
  TextReveal은 원문 복원 외에 네모 단계 시작·리드라인 독립 시계·축소 페이드·Settled 숨김을 검증한다.
- L_HUDTest PIE 시각 검증: 네모 오른쪽 위의 작은 3행과 리드라인 끝의 기존 Monster 1/HP 바를
  동시에 확인했다. 글꼴은 임시 정보 9 / 기존 이름 13.5이며, Settled에서 임시 정보만 숨겨졌다.
  캡처를 위한 Hold 시간 변경은 PIE에만 적용하고 종료했다. 에셋 기본값은 유지했다.

### 후속 요구 — WBP Designer에서 텍스트 디자인 편집

- 별도 WBP_TargetScanInfo를 생성했다. VerticalBox 아래 3개 TextBlock으로 구성한다.
- HUD의 MarkerInfoWidgetClass로 WBP를 선택하고 내부 텍스트를 이름으로 연결한다.
- 코드의 텍스트 생성·스타일 지정 및 MarkerInfoFontSize 속성은 제거했다.
  글꼴·색·행 간격·내부 배치는 WBP에서 조절하며 기존 문자 복원·마커 수명은 유지한다.
- 기존 WBP_TargetInfoHUD를 연결 전 Saved/Backups/TargetInfoWidget에 복사하여 보존했다.
- 전체 DLL 빌드 성공. 에디터에서 ArmorShields / TextReveal 모두 Success를 확인했다.
- WBP_TargetInfoHUD에 MarkerInfoWidgetClass를 지정하여 저장하고 PIE에서
  WBP_TargetScanInfo_C 인스턴스 생성, 3행 데이터, 네모 옆 표시와 Settled 숨김을 확인했다.
- 검증 시 Designer 템플릿과 런타임 글꼴 값 모두 4.5로 일치했다. 편집 중 변경된 스타일은
  초기 9로 되돌리지 않았다. 디자인 값은 C++에서 덮어쓰지 않는다.

### 후속 요구 — 행 내부도 비순차 문자 복원

- 왼쪽부터 복원하던 조건을 글자별 랜덤 복원 시점으로 교체했다.
- 행마다 고정한 시드로 복원 시점을 재현하여 이미 맞춘 글자가 다시 섞이지 않는다.
  새 표시 때는 시드를 갱신하고, 원문 데이터 갱신 때는 유지한다.
- 테스트에 중간 글자 우선 복원·복원 자리 유지·최종 원문을 추가했다.
- 전체 DLL 빌드 성공. NullRHI 자동화에서 ArmorShields / TextReveal 모두 Success를 확인했다.
  비순차 복원·복원 자리 유지·행별 시작 간격·네모와 함께 표시/숨김을 검증했다.

### 후속 요구 — ScanInfo도 정보 패널 회피 대상으로 등록

- 표시 중인 ScanInfo의 현재 위치와 Designer 크기로 기존 ExtraAvoidanceBounds를 채운다.
- 전체 정보와 장갑 정보에 공통 적용하며, 숨김 단계에는 영역을 예약하지 않는다.
- 테스트에 표시 중 영역/위치/크기 일치와 숨김 후 영역 해제를 추가했다.
- DLL 빌드 성공. NullRHI에서 ArmorShields / TextReveal 모두 Success를 확인했다.
  실제 PIE에서 패널 이동의 시각 확인은 아직 수행하지 않았다.

### 표시 방식 / 리드라인 시작 / 상자 유지 enum 추가

- 전체 타겟과 장갑별 표시 구조체와 BP/C++ setter를 추가했다.
- 좌상단 테두리 위 부착, Hold 이후 분리, KeepBox 및 독립적인 장갑 축소를 구현했다.
- Presentation 자동화에 기본 동작, 부착 위치, 분리 대기, 정보 표시, 리드라인 억제,
  재표시 상자 유지, 전체/장갑의 서로 다른 축소 설정을 추가했다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 Success.
- L_HUDTest PIE에서 전체 상자+좌상단 부착, 부착 후 리드라인 분리, 장갑 상자 유지,
  전체 마커만 점으로 축소되는 독립 조합을 시각 확인했다.
  캡처: MCP_20261008_161900 / 161931 / 161938 / 161956 / 162004.png.
- 테스트 설정은 PIE 인스턴스에만 적용했다. 종료 후 성능 설정을 원복하고 L_Main을 다시 열었다.

### 직각 네모 완성 후 모서리 결합

- 전체/장갑 Presentation에 Corners 설정을 추가하고, Square → Hold에 접근 연출을 연결했다.
- 모서리 감속 접근, 이동 중 4방향 점 깜빡임, 완료 후 점 제거 및 반복 방지를 구현했다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 Success.
- Presentation 테스트에서 시작 단계, Hold 진입 잔여 시간, 점의 점멸, 완료 상태 유지,
  0초 즉시 결합 및 비활성화를 확인했다.
- L_HUDTest PIE에서 바깥 모서리/네 방향 점과 결합 후 모서리 유지·점 제거를 시각 확인했다.
  캡처: MCP_20261008_163825 / 163840 / 163845.png. 접근 관찰용 긴 시간은 PIE에만 적용했다.
- PIE 종료 후 에디터 성능 설정을 원복하고 L_Main을 다시 열었다.

### 모서리 커브와 점 깜빡임 개선

- 기본 접근 0.15초, 점 크기 3px, 점멸 주기 0.06초로 조정했다.
- BP/C++ Presentation에 CornerMovementCurve와 CornerDotFinishDuration을 추가했다.
- 결합 직전부터 점을 켜고 결합 후 기본 0.04초 유지한 다음 제거한다.
- 커브 평가, 끝값 보정, 결합 직후 점등과 최종 제거를 기존 Presentation 테스트에 추가했다.
- DLL/UHT 빌드 및 ArmorShields / Presentation / TextReveal 자동화 3개 모두 통과했다.
- WBP_TargetInfoHUD 기본값에 0.15초 / 0.06초 / 3px / 종료 점등 0.04초 반영을 확인했다.
- PIE에서 결합한 모서리와 켜진 네 방향 점, 이후 점 제거를 캡처했다(165746 / 165755).
  관찰용 종료 점등 8초는 PIE에만 적용했다. 종료 후 성능 설정과 L_Main을 복원했다.

### 이름·체력 패널 위치 선택

- 기존 InfoContent를 함께 이동하는 HealthBarPlacement enum과 BP/C++ setter를 추가했다.
- 중앙 상단/적 머리 위 모드는 리드라인을 억제하고 고정 배치한다. 장갑 배치는 유지한다.
- 위쪽 여백과 머리 위 간격을 BP에 노출했다. WBP 스타일이나 계층은 변경하지 않았다.
- Presentation 테스트에 중앙 정렬, 머리 위 정렬, 화면 밖 표시 정책, 리드라인 억제,
  장갑 독립성과 기존 배치 복귀를 추가했다. DLL/UHT 빌드가 통과했다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 Success.
- L_HUDTest PIE에서 중앙 상단 → 적 머리 위 → 기존 리드라인으로 런타임 전환하며
  이름·체력바 동반 이동과 장갑 정보 유지를 시각 확인했다.
  캡처: MCP_20261008_171737 / 171747 / 171758.png.
- 테스트는 PIE 인스턴스에서만 적용했다. 종료 후 성능 설정과 L_Main을 복원했다.

### 마크 박스 부착 정보 테두리

- 부착 상태의 패널에 Slate 테두리를 추가하고, 분리 후 두 번 점멸하며 제거하도록 연결했다.
- 전체/장갑별 두께·여백·소멸 시간을 BP에 노출했다. 머리 위/화면 고정 모드에는 표시하지 않는다.
- Presentation 자동화에 부착 유지, 분리 첫 프레임, 점멸 off/on, 최종 제거,
  내용 유지 및 머리 위 모드 제외를 추가했다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 Success.
- L_HUDTest PIE에서 좌상단 부착 테두리와 자동 분리 후 리드라인·정보 유지/테두리 제거를
  시각 확인했다(캡처 MCP_20261008_174006 / 174015.png).
- PIE 설정은 저장하지 않았다. 종료 후 성능 설정을 원복하고 L_Main을 다시 열었다.

### 부착 정보 보더 좌상단 정렬 보정

- 내용 좌상단 기준으로 테두리를 바깥에 두던 배치를 수정했다.
- 보더 왼쪽/아래쪽을 마크 박스 좌상단에 고정하고 내용에 내부 패딩을 적용한다.
- 기존 패딩 속성은 Inner Padding으로 표시한다. 값 4/12px에서 위치와 접점 유지 테스트를 추가했다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 Success.
- L_HUDTest PIE에서 내부 패딩 4/12px의 보더 좌상단 접점과 내부 여백을 시각 확인했다.
  캡처 MCP_20261008_175318 / 175333.png. 테스트 값은 PIE에만 적용했다.
- 종료 후 성능 설정과 L_Main을 복원했다.

### Shrink to Dot 중심 부착 오류 수정

- 축소 후에도 MarkerBox가 부착 상태로 남아 MarkerExpansion=0인 중심을 따르던 원인을 확인했다.
- Shrink 진입에서 부착을 해제하고 선택한 최종 배치로 전환하도록 수정했다.
- 축소 전 부착 유지, Shrink/Settled에서 세 목적지 전환 회귀 검증을 Presentation 테스트에 추가했다.
- DLL/UHT 빌드 및 ArmorShields / Presentation / TextReveal 자동화 3개 모두 통과했다.
- L_HUDTest PIE에서 ShrinkToDot 이후 머리 위 / 중앙 상단 / 리드라인 전환을 시각 확인했다.
  캡처 MCP_20261008_180227 / 180234 / 180248.png. 현재 WBP의 MarkerHoldDuration=4초를 유지했다.
- 테스트 설정은 PIE에만 적용했다. 종료 후 성능 설정과 L_Main을 복원했다.

### Corner Scan 선택형 마크 연출

- 기존 Scale 모드를 유지하고 Corner Scan enum, 단계별 BP 설정, 런타임 변경 함수를 추가했다.
- 외부 점→ㄱ자 생성, 내부 마름모 점 확장/점멸/소멸, 시간차 시계방향 소멸을 Slate로 구현했다.
- 아머 독립 시계와 누적 랜덤 시작 간격, 내부 소멸 완료 후 ScanInfo 표시 게이트를 연결했다.
- Presentation 자동화에 단계 순서, 정보 표시 게이트, 부모/아머 독립 시계, 재활성화,
  최종 소멸 및 외부보다 늦는 내부 확장값 보정 검증을 추가했다.
- DLL/UHT 빌드 및 ArmorShields / Presentation / TextReveal 자동화 3개 모두 통과했다.

### Corner Scan 커브와 중앙 연결 추가

- 단계별 커브 및 좌상단 보더 토글을 BP/C++ 설정에 추가했다.
- 외부 소멸 중 리드라인 시작점이 중앙으로 수렴하도록 MarkerExpansion을 연결했다.
- 진행 커브의 끝값 보장, 커브 중간값 적용, 실제 GetLeaderPoints의 중앙 연결,
  보더 토글 회귀 검증을 Presentation 자동화에 추가했다.
- DLL/UHT 빌드 및 ArmorShields / Presentation / TextReveal 자동화 3개 모두 통과했다.
- PIE에서 보더 ON/OFF와 내용 유지, Curve Float 연결 후 소멸 및 전체/아머 중앙 연결을 확인했다.
  캡처 MCP_20261008_185154 / 185208 / 185224 / 185234.png.
- 테스트 시간/커브/표시 설정은 PIE 인스턴스에만 적용했다. PIE 종료 후 백그라운드 성능 설정을 원복했다.
- 이번 요청은 위젯 C++/테스트와 3개 문서만 수정했다. 기존 에셋 및 사용자 변경은 유지했다.

### 타겟 / 아머 설정 분리와 Details 카테고리 정리

- 생성 시 기본값 복사와 매 프레임 배치값 복사가 동기화 원인임을 확인하고 제거했다.
- WBP별 표시/연출/머티리얼/문자/배치 설정과 Scale 소멸 시계를 독립화했다.
- Appearance / Target / Armor / HUD / Runtime / Bindings로 카테고리를 정리했다.
- 타겟 연출 변경 후 아머 인스턴스·값·시계 유지 및 자체 리드라인 배치 회귀 테스트를 추가했다.
- 최종 DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 모두 통과했다.
- PIE에서 실제 WBP_ArmorInfoHUD 인스턴스 3개의 연출/시간/두께/문자/배치/머티리얼이
  해당 WBP 기본값과 일치함을 assert로 확인했다. 타겟 유지 시간 4→9초 변경 후에도
  아머의 자체 2초 값과 인스턴스가 유지됐다.
- 반대로 아머 한 개의 연출/보더 변경도 타겟과 다른 아머에 전파되지 않음을 확인했다.
- 테스트는 PIE 인스턴스에만 적용했다. 종료 후 백그라운드 성능 설정을 복원했다.
- WBP에 이미 저장된 자체 값은 변경하지 않았다. 기존 부모의 머티리얼 덮어쓰기를 제거했으므로
  실제 아머 머티리얼 선택은 WBP_ArmorInfoHUD의 Appearance > Materials에서 한다.

### Corner Scan / Scale 설정 동시 노출 수정

- Scale 속성 5개에 연출 enum 조건과 숨김 메타데이터가 누락되어 있던 원인을 수정했다.
- CornerScan의 기존 숨김 조건과 함께 선택한 방식만 노출한다.
- DLL/UHT 빌드 성공. ArmorShields / Presentation / TextReveal 자동화 3개 통과.

- 중첩 Presentation의 기존 모서리 강조 설정은 Scale Corners로 구분하고,
  Scale 선택 시에만 노출한다. Marker End도 Scale에서만 표시한다.
- 중첩 구조체는 외부 enum을 직접 참조할 수 없어 임시 노출 상태를 생성/로드/편집 시 갱신한다.
  저장된 모서리 값과 실제 재생 설정은 보존한다.

### Corner Scan 점의 외곽 확장

- Inner End Ratio로 내부 점의 도착 반경을 조절한다. 기본 1은 기존 테두리 위치를 유지한다.
- 시작/도착 비율은 1 초과를 허용한다. 1.2는 중심 기준 반경의 120%이며, 타겟과 아머가 각각 설정한다.
- 이동 진행률은 기존 Inner Expansion Curve를 적용한다. 블링크/페이드 타이밍은 유지한다.
- DLL/UHT 빌드 성공. 신규 Inner End Ratio의 BP 편집 메타데이터 생성을 확인했다.
- PIE에서 Inner End Ratio=1.35로 네 방향 점이 외부 사각형보다 밖에 표시됨을 확인했다.
  캡처 MCP_20261008_194149.png. 테스트 값은 PIE에만 적용했으며 종료 후 성능 설정을 복원했다.

### 마커 Details 그룹 정리

- Corner Scan: Visual(길이·점 크기·시작/도착 반경), Animation > Inner Square / Outer Square / Dots.
- Animation > Coordination은 아머 시작 간격·리드라인 수렴·스캔 정보 소멸 커브를 모은다.
- Scale: Animation > Shape / Hold / Shrink. Presentation의 Scale도 Visual / Animation > Corners / Dots / Shrink로 구분한다.
- 각 대상의 시간과 커브를 같은 카테고리에서 편집한다. 속성 이름·저장값·노출 조건·동작은 유지한다.
- DLL/UHT 빌드 성공. 생성된 UHT 메타데이터에서 전체 카테고리 매핑을 확인했다.
- 이번 수정은 헤더의 분류/선언 순서와 문서에 한정한다. Details 실제 화면 배치는 미확인이다.

### Appearance 트리 재분류

- Appearance 바로 아래 Marker Animation과 Corner Scan을 두고, Scale 설정도 Appearance > Scale에 둔다.
- Corner Scan은 Inner Dot Appearance / Inner Dot Animation / Corner Appearance / Corner Animation으로 구분한다.
  내부 블링크도 Inner Dot Animation에 포함한다. Leader Converge Curve와 Scan Info Fade Curve는 Corner Scan 직속이다.
- Scale은 Marker Animation으로 변형/유지/축소를 묶고, 기존 Presentation > Scale의 모서리/점 설정도 Appearance와 Animation으로 구분한다.
- 기존 속성 이름, 저장값과 조건부 노출은 유지한다. Dot Size는 내부와 최초 외부 점이 함께 사용하는 값이다.
- DLL/UHT 빌드 성공. 생성 메타데이터의 새 카테고리 및 조건부 노출을 확인했다.
  실제 Details 화면 배치는 미확인이다.

### 역할별 미사용 속성 숨김

- 타겟 전용 속성은 WholeTarget에서만, 아머 전용 속성은 Armor에서만 Details에 노출한다.
- HUD 입력/전체 표시/자식 클래스는 타겟에서만 표시한다. 스캔 정보 간격도 타겟 전용으로 분류한다.
- 중첩 Corner Scan의 Armor Interval은 아머에서만, Scan Info Fade Curve는 타겟에서만 표시한다.
- Armor Reveal Interval은 Scale 아머에서만 표시한다. Corner Scan 아머는 자체 Armor Interval을 사용한다.
- 속성이나 저장값은 삭제하지 않는다. 기존 HideCategories 외에 역할 조건과 중첩 필터를 적용한다.
- DLL/UHT 빌드 성공. 역할별 EditCondition 및 EditConditionHides 생성을 확인했다.

### 보더 설정 누락 원인 수정

- 엔진 GetClassHideCategories는 공백으로 목록을 분리한다. Target Info 경로가 Target 토큰으로 분리되어 타겟 그룹까지 숨겼다.
- 두 위젯의 HideCategories/ShowCategories를 제거하고 역할별 EditConditionHides를 유지한다.
- 좌상단 보더 설정은 Target/Armor Presentation > Info Border의 Show Attached Border다.
- Corner Scan에서는 Erase Duration이 소멸 시간이며 Scale의 Marker Shrink Duration은 숨긴다.

### 스캔 정보 줄별 비동기 소멸

- Shrink 시작부터 세 줄이 독립적으로 깜빡이며 빠르게 소멸한다. 앞줄 완료를 기다리지 않는다.
- Target > Scan Info > Disappear에서 한 줄 시간(기본 0.12초), 시작 간격(0.035초), 깜빡임 주기(0.04초)를 조절한다.
- 시작 간격은 표시마다 줄별 시드로 60~140% 변주한다. 마커 전체 소멸보다 긴 설정은 함께 압축한다.
- Corner Scan의 Scan Info Fade Curve는 각 줄의 로컬 소멸 진행률에 적용한다. 리드라인 이름/체력은 영향받지 않는다.

### 내부 점 도착 시 리드라인 시작

- Corner Scan 리드라인은 Dot Duration + Inner Expand Duration 직후 시작한다. 확장 시간은 외부 Grow Duration의 95% 이내로 제한한다.
- 내부 점의 블링크·페이드와 리드라인을 동시에 진행한다. 부착 후 분리 모드도 내부 점 도착 시 분리를 시작한다.
- Attached Hold Duration은 Scale 전용으로 숨김 처리한다. Scale의 기존 시작/대기 시간은 유지한다.
- 스캔 정보는 내부 점 페이드 종료 후, 아머 연출은 외부 코너 성장 완료 후 시작하는 기존 기준을 유지한다.

### 검증: 줄별 소멸 / 내부 점 도착 리드라인

- UE 5.8 TerGameEditor Win64 Development 빌드 성공.
- Ter.UI.TargetInfo의 ArmorShields / Presentation / TextReveal 자동 테스트 모두 성공(3개).
- 내부 점 도착 전후 리드라인 준비 상태, 외부 코너 완료 전 시작, 부착 패널 분리 시점을 검증했다.
- 실제 UTextBlock 줄의 소멸 중 꺼짐/재점등과 긴 설정의 소멸 시간 압축을 검증했다.
- Computer Use는 사용하지 않았다. 최종 화면 연출 및 Details 화면 배치는 직접 확인하지 않았다.
- 로그: Saved/Logs/ScanInfoLeaderArrival-build.log, ScanInfoLeaderArrival-tests.log.

### 2026-10-08 코드 정리 — 에디터·빌드 실행 제외

- 범위: TargetInfoWidget, ArmorInfoWidget, 마커 Details 커스터마이징과 관련 회귀 테스트.
- 헤더는 BP 속성을 카테고리별로 모으고 공개 함수, 내부 함수, 실행 상태 변수를 차례로 배치한다.
- BP 공개 속성·함수 이름, 기본값, 메타데이터는 유지한다. 블록 주석은 // --- 형식으로 통일하고 핵심 동작 설명을 갱신한다.
- 내부 점 확장/도착 및 코너 소멸 시간 계산을 공통 함수로 모아 렌더링과 시작 판정이 같은 기준을 사용한다.
- 읽히지 않는 bArmorIntroEnabled를 제거한다. 대상 해제 시 대체 배치 상태를 초기화하고, 재사용 텍스트는 원문이 같아도 행 번호와 복원 시계 소속을 갱신한다.
- 무효 아머·쉴드 참조와 플레이어가 없는 투영을 방어한다. 0 크기 뷰포트 배치를 중단하고 DPI 나눗셈의 최소값과 쉴드 간격의 하한을 적용한다.
- Details 커스터마이징은 속성 이름/카테고리를 한 번 읽고 사용하지 않는 소유자가 확인되면 검사를 종료한다.
- Corner Scan 소멸 속도: Appearance > Corner Scan > Corner Animation > Erase Duration. 중앙 수렴은 Erase Duration + Erase Stagger를 사용한다.
- Scale 축소 속도: Appearance > Scale > Marker Animation > Marker Shrink Duration. 두 모드의 설정은 조건에 따라 숨긴다.
- 검증은 소스 수준 API/메타데이터 비교, 선언·정의 및 구분자 검사, diff 공백 검사만 수행한다.
- 대상 해제와 텍스트 재사용 회귀 검증을 테스트 코드에 추가했으나 실행하지 않았다. 이번 정리 이후 컴파일·런타임 검증은 미수행이며 이전 빌드 성공 기록과 구분한다.
- 사용자 요청에 따라 에디터 실행·조작·종료와 빌드를 수행하지 않는다.

### 2026-10-08 스캔 정보 소멸 블링크 보정

- 대상은 마커 종료 시 스캔 정보가 줄별로 사라지는 경로다. Tab 숨김 동작은 이번 변경 범위에 포함하지 않는다.
- 이전의 마커 소멸 시간에 맞춘 줄별 시간 압축을 제거한다. ScanInfoDisappearElapsed로 독립 진행하고 마커가 Settled여도 예정된 줄별 점멸이 끝날 때까지 패널을 유지한다.
- 한 줄의 점멸 주기는 소멸 시간의 절반 이하로 제한한다. 최소 주기는 min(0.06초, 한 줄 시간의 절반)으로 보정하여 기본 30fps 샘플에서도 꺼짐·재점등을 구분한다.
- 첫 점멸 주기는 밝기를 유지하고 이후 Scan Info Fade Curve로 소멸한다. 전체 패널은 최대 행 지연 + 한 줄 소멸 시간 후 숨긴다.
- 기존 BP 속성 이름과 설정값은 보존하며 표시마다 줄별 랜덤 시작 간격은 유지한다. 재표시 시 독립 소멸 시계를 초기화한다.
- 30fps의 꺼짐·재점등, 짧은 마커 종료 후 점멸 유지, 패널 최종 숨김 회귀 테스트 코드를 갱신했다. 실행은 하지 않았다.
- 소스/diff 검사와 기본 시간식의 PowerShell 샘플 검증만 수행했다. 사용자 요청대로 에디터·빌드·Unreal 테스트는 실행하지 않았으며 실행 중 DLL에는 아직 반영되지 않는다.

### 2026-10-08 스캔 정보 생성 점멸

- 소멸과 동일하게 각 줄이 60~140%의 랜덤 시작 간격으로 겹쳐 나타나며 생성 중 켜짐·꺼짐을 반복한다. 생성 점멸 완료 후에는 계속 표시한다.
- Target > Scan Info > Appear에 Scan Info Row Appear Duration(0.12초), Scan Info Row Appear Interval(0.035초), Scan Info Appear Blink Interval(0.04초)을 추가한다.
- 생성·소멸은 GetScanInfoRowDelay와 GetScanInfoBlinkPeriod를 공유한다. 생성 설정과 소멸 설정값은 독립적이다.
- 스캔 정보의 문자 복원도 생성과 같은 줄별 지연을 사용한다. Text Reveal Duration은 문자 복원 시간이며 생성 점멸 시간과 별도로 조절한다. 일반 정보 행은 기존 Text Row Start Interval을 유지한다.
- 생성 중 꺼짐·재점등, 시작 지연, 완료 후 표시 유지, 실제 TextBlock 불투명도 회귀 테스트 코드를 추가했다. Unreal 테스트는 실행하지 않았다.
- 소스 구분자/선언 검사, 기본 30fps 시간식 샘플, diff 공백 검사만 수행한다. 사용자 요청대로 에디터 조작·종료와 빌드는 하지 않는다.

### 2026-10-08 락온 on/off와 타겟 교체 연출 분리

- BP 공개 함수 PlayLockOnAnimation은 기존 모드의 표시 재생 상태를 복원한다. Corner Scan은 다시 시작하고 Scale의 최초 표시/재표시 규칙은 유지한다.
- BP 공개 함수 PlayTargetChangeAnimation은 마커 생성·축소 단계를 생략하고 리드라인 블링크와 정보 텍스트를 다시 시작한다. Scale KeepBox는 정적 상자 상태를 유지한다.
- SetLockOnTarget은 유효한 타겟 A에서 B로 교체하는 경우만 타겟 변경 연출을 선택한다. 같은 타겟 재지정은 연출을 재시작하지 않는다. null을 포함한 락온 획득/해제와 표시 on/off는 기존 전체 연출 경로를 사용한다.
- PlayerController의 기존 호출은 유지한다. 부모 HUD의 타겟 변경 상태를 새 아머 위젯의 최초 지정/활성화에 반영하여 아머 박스 연출도 반복하지 않는다.
- 타겟 이름·HP·아머 이름은 Appearance > Text Reveal의 Text Appear Blink Duration / Text Appear Blink Interval로 생성 점멸을 조절한다. HP는 이름 다음 행으로 시작하며 Text Row Start Interval을 따른다.
- 스캔 정보 3줄도 타겟 교체 때 시간차·점멸·문자 복원으로 나타난다. 마지막 행의 생성/해독 완료 시간을 확보한 뒤 기존 줄별 소멸을 재생한다. 생성/소멸 설정은 Scan Info의 Appear/Disappear를 사용한다.
- ResetLeaderAnimation과 공통 생성 불투명도 계산을 분리하여 전체 재생과 타겟 교체가 같은 블링크 초기화 규칙을 사용한다.
- 일반 텍스트 꺼짐/재점등, A→B 교체, 같은 타겟 반복, 전체 연출 복귀 회귀 테스트를 소스에 추가했다. 테스트 실행은 하지 않았다.
- 선언/정의·구분자 검사와 diff 공백 검사만 수행한다. 에디터와 빌드는 실행하지 않아 컴파일 및 화면 연출은 미검증이다.


## 2026-10-09 — Corner Scan 단일 연출

Scale 제거 구현 완료. 기존 Scale 전용 테스트는 제거하고 Corner Scan 시점·부착 정렬·체력 패널 이동·타겟/아머 독립성·중앙 수렴·타겟 변경 동작을 검증하도록 갱신했다. TerGameEditor 빌드 성공. Ter.UI.TargetInfo의 ArmorShields, Presentation, TextReveal 3개 테스트 통과. WBP_TargetInfoHUD와 WBP_ArmorInfoHUD 컴파일 BS_UP_TO_DATE 확인 및 저장 완료. 기존 CornerScan 크기·시간·커브 설정 유지 확인. HUDTest 에디터 재실행 완료. PIE 시각 검증은 미실행.


## 2026-10-09 — 고정 체력 패널 이동 보간

이름·체력 패널은 적 머리 위/화면 중앙 상단 배치에서도 현재 위치부터 보간한다. SetHealthBarPlacement는 기존 위치를 초기화하지 않는다. Appearance > Layout > Movement Interpolation Speed를 공통으로 사용하며, 머리 위 배치는 적 이동도 부드럽게 추적한다. 최초 위치가 없을 때만 즉시 초기 배치한다. 프레임 시간 0은 현재 위치를 유지한다. TerGameEditor 빌드 성공. Ter.UI.TargetInfo 자동화 테스트 3개 통과. PIE 시각 검증은 미실행.

## 2026-10-09 — 선택형 아머 합류

리드라인 유지/체력바 아래 합류 enum, 대기·이동 커브, 수평 배치/원래 슬롯 복원, 리드라인 페이드, 합류 순서 고정, 체력 패널 상승과 공간 확보 구현. 기존 WBP 기본값은 변경하지 않는다. ArmorDocking 회귀 테스트는 기본 모드, 대기, 위젯 동일성, 커브 이동, 완료 후 추적, 원래 슬롯 복원과 상승 해제를 검증한다. 빌드·테스트 결과는 아래 검증 기록에 추가한다.

검증: TerGameEditor 빌드 성공(Saved/Logs/ArmorDocking-build.log). Ter.UI.TargetInfo의 ArmorDocking, ArmorShields, Presentation, TextReveal 4개 테스트 Success 확인(Saved/Logs/ArmorDocking-tests.log). 테스트용 부모 패널의 Slate 생성 누락을 수정한 뒤 재검증했다. 요청 범위 소스·문서 diff 공백 검사 통과. PIE 시각 검증 및 새 모드로 WBP 기본값 변경은 하지 않았다.

## 2026-10-09 — TargetInfo·ArmorInfo 코드 정리

공개 BP API와 선택형 아머 연출 유지. 중간 함수/미사용 파라미터/파생 상태 제거, 프레임별 정보 문자열 계산 축소, 배열 제거 및 문자열 할당 정리, 공개 속성 우선 헤더 배치와 주석 형식 통일. 검증 결과는 아래 기록한다.

검증 완료: TerGameEditor 빌드 성공(Saved/Logs/TargetInfoCleanup-build.log). ArmorDocking, ArmorShields, Presentation, TextReveal 4개 자동화 테스트 Success 확인(Saved/Logs/TargetInfoCleanup-tests.log). 요청 범위 diff 공백 검사 통과. PIE 화면 검증과 성능 프로파일링은 미실행. 범위 밖 TerScanMarkerWidget.cpp의 기존 C4701 Direction 경고는 수정하지 않았다.

## 2026-10-09 — 복호화 완료 점멸

줄별 완료 점멸과 BP 시간 속성 추가. 원문 유지, 다른 줄과 독립 시점, 완료 후 불투명도 복귀 회귀 테스트 추가. 검증 결과는 아래 기록한다.
검증: TerGameEditor 빌드 성공(TextCompleteBlink-build.log), TargetInfo 자동화 테스트 4개 Success(TextCompleteBlink-tests.log). PIE 시각 검증은 미실행.

2026-10-09 정정: 복호화 완료 연출은 단일 점멸 대신 기존 GetBlinkPulse의 두 번 연속 점멸을 사용한다. Text Complete Blink Duration은 두 번 점멸의 전체 길이이며, 기본 0.16초를 유지한다. 줄별 완료 시점과 원문 유지 동작은 동일하다.
연속 점멸 검증: TextCompleteDoubleBlink 빌드 성공, TargetInfo 자동화 테스트 4개 통과. PIE 시각 검증은 미실행.

## 2026-10-09 — 글자별 완료 블링크

글자별 복원 시점·두 번 점멸, 원문 즉시 반영, 기존 TextBlock 스타일을 사용하는 Slate 그리기 및 완료 후 원래 페인트 복귀 구현. 위젯 에셋 교체 없음. 회귀 테스트를 줄 전체 완료 점멸에서 개별 글자 알파와 네이티브 텍스트 레이아웃 생성 검증으로 변경했다. 검증 결과는 아래 기록한다.
검증: TextGlyphBlink 빌드 성공. ArmorDocking, ArmorShields, Presentation, TextReveal 4개 테스트 Success 확인. TextReveal에서 글자별 알파, 한글·이모지 경계, Slate 레이아웃 생성 및 원래 페인트 복귀를 검증했다. 실제 PIE 화면·성능 측정은 미실행.

## 2026-10-10 — 락온 시작/타겟 변경 복호화 시간 분리

BP 시간 속성 분리, 기존 시작 시간 보존, 글자별 완료 점멸과 스캔 정보 유지 시간 연동. 상황별 선택·음수 클램프와 실제 문자 복원 시간 차이 회귀 테스트 추가. 빌드 및 테스트 결과는 아래 기록한다.
검증: TextRevealModes-build.log 빌드 성공. TextRevealModes-tests.log에서 ArmorDocking, ArmorShields, Presentation, TextReveal 4개 Success 확인. 요청 범위 diff 공백 검사 통과. PIE 화면 검증은 미실행.

## 2026-10-10 — 아머 Ver/Hor 연결 및 스캔 시간 분리

Ver/Hor 에셋 구조 확인 후 BP 클래스 속성, 합류 시작 시 Designer 패널 교체와 복귀, 쉴드 ViewModel·복호화 시계 유지 구현. 스캔 복호화 시간을 시작/타겟 변경별로 분리. Designer 패널 교체·복원 및 스캔 시간 독립성 회귀 테스트 추가. 검증 결과는 아래 기록한다.
검증: ArmorLayoutScanReveal-build.log 빌드 성공. ArmorLayoutScanReveal-tests.log에서 4개 자동화 테스트 Success 확인. 실제 WBP_ArmorInfo_Hor_HUD 클래스 로드·초기화·이름/쉴드 바인딩·패널 교체·Ver 복귀 검증 포함. 원래 패널 패딩 기대값을 현재 배치 값으로 수정한 뒤 통과했다. PIE 시각 검증은 미실행.
에셋 연결: WBP_TargetInfoHUD의 기존 Vertical Armor Widget Class는 이미 Ver 에셋이었다. Horizontal Armor Widget Class에 WBP_ArmorInfo_Hor_HUD를 설정하고 BP 컴파일·저장 성공 및 CDO 값 확인. Ver의 Dock Below Health 값은 이미 설정되어 있어 수정하지 않았다. 에디터 재실행 완료. 스캔 시간은 Target > Scan Info > Text Reveal에 배치하고 아머 BP에서는 숨긴다.

## 2026-10-10 — 생성 시 글자별 시간차 블링크

줄 전체 생성 점멸을 글자별 점멸로 변경하고 최대 지연 BP 속성 추가. 일반·스캔 정보의 독립 글자 시작, 완료 후 원래 렌더러 복귀 회귀 테스트 추가. 검증 결과는 아래 기록한다.
검증: GlyphAppear-build.log 빌드 성공. GlyphAppear-tests.log에서 TargetInfo 4개 자동화 테스트 Success 확인. 일반·스캔 텍스트의 글자별 생성 지연, 생성 종료 후 원래 페인트 복귀 및 기존 완료/소멸 연출 검증. 요청 범위 diff 공백 검사 통과. PIE 시각 검증은 미실행.

## 2026-10-10 — HP 바 생성 점멸

별도 HP 위젯 구조 확인 후 생성 블링크 시간 속성 및 컨테이너 연결 구현. 두 번 점멸, 완료 후 HP/배치 변경 시 유지, 재활성화 초기화 및 0초 생략 회귀 테스트 추가. 검증 결과는 아래 기록한다.
검증: HealthAppear-build.log 빌드 성공. HealthAppear-tests.log에서 TargetInfo 4개 테스트 Success 확인. HP 생성 두 번 점멸·재표시 초기화·0초 생략 및 HP/위치 변경 시 시계 유지 검증 포함. 요청 범위 diff 공백 검사 통과. PIE 화면 검증은 미실행.

## 2026-10-10 — 복호화 글자 70% / 복원 글자 100%

개별 글자 복원 상태를 알파에 반영. 생성·완료 점멸을 비활성화한 경우에도 적용. 복원된 글자와 미복원 글자의 혼합 알파 회귀 검증 추가. 검증 결과는 아래 기록한다.
검증: TextDecryptOpacity-build.log 빌드 성공. TextDecryptOpacity-tests.log에서 TargetInfo 4개 테스트 Success 확인. 점멸 비활성화 상태의 70% 알파 및 같은 줄에서 복원 글자 100%/미복원 글자 70% 공존 검증. 요청 범위 diff 공백 검사 통과. PIE 시각 검증은 미실행.

## 2026-10-10 — 50~100% 구간 복호화 가속

무작위 시점을 균등 순위 기반 가속 분포로 변경하고 글자 위치만 섞는다. 원문·알파·완료 점멸이 공통 시점 계산을 사용한다. 기존 분포를 전제로 한 회귀 검증을 새로운 경계/간격 검증으로 수정했다. 검증 결과는 아래 기록한다.
검증: TextRevealPacing-build.log 빌드 성공. TextRevealPacing-tests.log에서 TargetInfo 4개 테스트 Success 확인. 50% 시작·가속되는 간격·종료 시 완료·원문 유지와 기존 연출 검증. 사용자 수정 미복원 알파 50%는 유지하고 기존 70% 기대 테스트만 현재 값에 맞췄다. PIE 시각 검증은 미실행.

## 2026-10-10 — 복호화 시작 30%로 조정

첫 글자 복원은 duration 30%부터 시작한다. 위치를 섞는 방식과 후반 가속은 유지하며, 시점은 0.3 + 0.7 * sqrt(순위 비율)로 계산한다. 5글자는 약 30/65/79.5/90.6/100%에 복원된다. 기존 독립 duration과 사용자 수정 알파는 유지한다.
검증: TextReveal30-build.log 빌드 성공. TextReveal30-tests.log에서 TargetInfo 4개 테스트 Success 확인. 30% 시작 경계와 기존 가속·일반/스캔 독립 시계 검증. PIE 시각 검증은 미실행.

## 2026-10-10 — 타겟 이름·체력 패널의 상단 임시 고정

원래 배치의 패널 상단이 화면 위쪽 25%에 진입하면 중앙 상단으로 임시 고정한다. Health Bar Placement는 덮어쓰지 않으며, 타겟이 내려오면 리드라인/중앙 상단/타겟 상단 중 설정된 배치로 복귀한다. 임시 고정 위치를 판단 기준으로 사용하지 않아 고정 상태에 갇히지 않는다. 기존 Info Follow Speed로 진입·복귀를 보간한다. Health Bar Top Margin은 모든 전체 타겟 배치에서 노출한다. 아머의 독립 배치 설정은 유지한다.
검증: HealthAutoPin-final-build.log 빌드 성공. HealthAutoPin-final-tests.log에서 TargetInfo 4개 테스트 Success 확인. 세 기본 배치의 진입·설정 유지·복귀, 25% 경계, 마크 박스 부착 해제·보간 복귀를 검증했다. PIE 시각 검증은 미실행.

## 2026-10-10 — 상단 자동 고정 기준 15%

상단 임시 고정 기준을 25%에서 15%로 변경했다. 기존 보간과 기본 배치 복귀는 유지한다. 일반 회피 배치의 Top Excluded Ratio(25%)는 별도 설정이므로 변경하지 않는다. 경계 회귀 검증도 15%에 맞췄다.
검증: HealthAutoPin15-build.log 빌드 성공. HealthAutoPin15-tests.log에서 TargetInfo 4개 테스트 Success 확인. 15% 경계·세 기본 배치 복귀·마크 박스 부착 보간 검증. PIE 시각 검증은 미실행.

## 2026-10-10 — TargetInfo / ArmorInfo 코드 정리

상단 임시 고정 상태와 고정 패널 배치를 별도 함수로 분리하고 반복된 지수 보간 계산을 공통화했다. 원문 글자 경계·시드별 복원 순서·BP 문자 목록을 변경 시에만 계산하고, Tick의 표시 글자를 Paint에서 재사용한다. 원문 길이/시드/문자 목록 변경 및 재시작 회귀 검증을 추가했다. 장갑 아이콘 크기·간격 계산을 루프 밖으로 이동하고 배열 용량을 예약했다. 기존 BP 속성 이름·기본값과 연출 시간을 유지한다. 실제 성능 수치는 프로파일링하지 않았으며 반복 계산 제거를 기준으로 정리했다.
검증: TargetInfoCleanup-build.log 빌드 성공. TargetInfoCleanup-tests.log에서 TargetInfo 4개 테스트 Success 확인. 일반/스캔 독립 복호화, 글자별 생성·완료·소멸, HP 생성, 세 배치의 상단 고정·복귀, Ver/Hor 합류 및 원문 길이/시드/문자 목록 변경 검증. PIE 시각 검증과 성능 프로파일링은 미실행.

## 2026-10-10 — 중앙 상단 도착 후 최소 2초 유지

상단 15% 진입으로 중앙 상단에 임시 고정할 때 목적지 도착 후 최소 2초를 유지한다. 이동 중 타겟이 내려와도 중앙 상단 이동을 끝내고 대기한다. 이동 시간은 유지 시간에서 제외하며 0.5 HUD 로컬 단위 이내를 도착으로 판정한다. 2초 이후 타겟이 내려왔다면 기존 설정 배치로 보간 복귀한다. 계속 상단 영역에 있으면 고정을 유지한다. 새 락온 및 타겟 변경의 기존 초기화 경로에서 유지 시계도 초기화한다.
검증: HealthTopHold-build.log 빌드 성공. HealthTopHold-tests.log에서 Presentation/ArmorShields/TextReveal Success 확인. 이동 시간 제외·도착 후 1초 유지·2초 후 복귀·재활성화 초기화 검증 포함. ArmorDocking은 사용자 에셋 이름 변경 후 남은 WBP_ArmorInfo_Hor_HUD 옛 경로 참조로 실패했다. 기본 M_TargetInfoLeader 생성자 경로도 에셋 이동으로 로드 오류가 발생했다. 이 작업에서는 기존 에셋 경로를 변경하지 않았다. PIE 시각 검증은 미실행.

## 2026-10-10 — HUD Surface / MainHUD 효과 연결

공통 Retainer 탑재 위젯, 타겟·아머 독립 효과 인스턴스, 블러 뒷면·픽셀 단위 색수차 합성을 구현했다. MainHUD 두 호스트의 기존 뒤쪽 Retainer에 블러 효과를 넣고 앞쪽 내용에 SharpHUDRetainer를 추가했다. 기존 자산 이름 변경을 유지하며 이동된 LeaderMaterial과 Hor 아머 테스트 경로를 갱신했다. MainHUD 원본 호스트 자산은 Saved/Backups/HUDSurface에 보관했다.

검증: HUDSurface-build.log 빌드 Succeeded. HUDSurface-tests.log에서 ArmorDocking/ArmorShields/HUDSurface/Presentation/TextReveal 5개 Success. 두 MainHUD Blueprint 컴파일 성공. 에디터 재실행 후 저장 상태·실제 화면 검증은 아래 결과에 기록한다.

추가 검증: MainHUD 효과 지정이 최초 저장에서 누락된 문제를 발견해 effect_material 속성을 직접 설정하고 강제 저장했다. 미저장 패키지가 없는 상태에서 두 MainHUD 패키지를 재로드하여 앞쪽 Sharp·뒤쪽 Blur 인스턴스가 디스크에 유지되는 것을 확인했다. PIE Shot SHOWUI 캡처에서 Retainer 초기 숨김 캐시로 이름·HP가 누락되는 현상을 확인하고 내용 위젯 ForceVolatile(true)로 수정했다. 수정 상태에서 이름·HP·아머·리드라인·스캔 정보가 함께 표시되고 RGB 분리도 보이는 것을 확인했다. MainHUD는 연결·컴파일·저장 검증까지 수행했으며 실제 플레이 배치의 시각 검증과 GPU 프로파일링은 남아 있다.

최종 검증: HUDSurface-final-build.log Succeeded. HUDSurface-final-tests.log에서 TargetInfo 5개 테스트 모두 Success. PIE의 실험 설정은 저장하지 않았고 세션을 종료했다. 사용자 작업 중인 위젯 이름·배치와 다른 미커밋 변경은 유지했다.

최종 에디터 재실행에서도 MainHUD 두 호스트의 Sharp/Blur 인스턴스 로드를 확인했다. Designer 캡처에서 PlayerState·PlayerCharging 내용 표시와 PlayerState 앞면 RGB 분리를 확인했다. 실제 게임 화면의 MainHUD 배치 검증은 수행하지 않았다.

## 2026-10-10 — Designer 공통 효과 위젯 및 Experience 연결

C++ 자동 Retainer 생성 대신 WBP_HUDSurface의 HUDRetainer + HUDContent NamedSlot을 사용하도록 교체했다. 블러 반경·불투명도·오프셋·색수차·효과 활성화를 BP Details와 setter에서 제어한다. SetBlur / SetChromaticAberration은 같은 설정 적용 경로를 공유한다. 타겟/아머 외부 WBP와 PlayerState/Charging 호스트에 공통 효과 위젯을 배치했고, PlayerController 및 아머 생성은 외부 루트와 기존 내용 위젯의 수명을 함께 관리한다.

B_HUDTestExperience의 ActivateHUDTestUI.ExtensionDataAssets가 비어 있어 MainHUD가 생성되지 않는 원인을 확인했다. 기존 DA_HUDTestExtensions를 연결했다. 재실행한 L_HUDTest PIE에서 PlayerStateHUD 1개와 PlayerChargingHUD 1개 생성, 원래 내용 위젯 연결, SetChromaticAberration(0.8)의 실제 MID 반영을 확인했다. ScreenShot00013.png에서 왼쪽 아래 PlayerState와 아래 중앙 Charging 표시를 확인했다. 런타임 검증 값은 저장하지 않고 PIE를 종료했다.

전체 화면 NativePaint 콘텐츠는 외부 HUDSurface 및 내부 Retainer의 Overlay 슬롯이 Fill이어야 한다. Left/Top 기본값에서 HUD가 잘리는 것을 재현했고 Fill로 수정 후 타겟·아머 및 MainHUD가 표시됐다. Blueprint 위젯 삭제 과정의 GUID 매핑은 컴파일 후 강제 저장했고, 재실행 후 해당 Ensure가 재발하지 않았다. 백업은 Saved/Backups/HUDSurfaceBP에 있다.

HUDSurfaceBP-complete-build.log 빌드 성공. 첫 NullRHI 테스트에서 기존 4개는 성공했으나 새 HUDSurface 테스트의 Slate 참조가 즉시 해제되어 MID 확인이 실패했다. 테스트가 Slate 공유 참조를 유지하도록 보완했다. 별도 기본 시작 맵의 미등록 B_TerPhaseTestExperience 오류는 이 작업 범위 밖이며 수정하지 않았다. HUD 검증은 L_HUDTest에서 수행했다.

최종 검증: HUDSurfaceBP-verified-build.log Succeeded. HUDSurfaceBP-verified-tests.log의 ArmorDocking, ArmorShields, HUDSurface, Presentation, TextReveal 5개 모두 Success. git diff --check 통과. 에디터는 L_HUDTest로 다시 열어 두며 PIE는 종료 상태다.

## 2026-10-10 — 공통 Surface AA

공통 Surface 설정·런타임 함수에 AA 활성화/강도 제어를 추가하고 M_HUDSurface에 알파 검사 FXAA를 적용했다. 블러·색수차의 최종 합성 결과를 필터링하며 강도 0은 추가 AA 샘플링을 우회한다. 기존 HUDSurface 테스트에 MID 강도 전달, 비활성화 우회, 범위 제한 검증을 추가했다. 검증 결과는 아래에 기록한다.

검증: HUDSurfaceAA-build.log 빌드 Succeeded. HUDSurfaceAA-tests.log에서 ArmorDocking/ArmorShields/HUDSurface/Presentation/TextReveal 5개 모두 Success. 공통 Surface 및 MainHUD/Target/Armor 외부 WBP 5개 컴파일 성공. 재실행 후 최종 머티리얼의 셰이더 컴파일 오류 없음. PIE에서 초기 MID AA 강도 0.5, 타겟·아머 포함 Surface 7개의 함수 비활성화(0) 및 재활성화(0.5) 전달을 확인했다. ScreenShot00014~00016에서 UI 표시와 AA on/off 화면을 확인했다. AA 품질·GPU 비용의 정량 측정은 하지 않았다. 런타임 검증 설정은 저장하지 않았고 PIE를 종료했다.

## 2026-10-10 — AA Border 생성 및 확인

M_UIBorderAA/MI_UIBorderAA와 재현용 생성 스크립트를 추가했다. 숫자 폰트·Grid 머티리얼·WBP 배치는 수정하지 않았다. 머티리얼 파라미터 5개와 그래프 연결을 확인했고 셰이더 컴파일 오류 없이 저장했다. 실행 중이던 사용자 PIE에서 PlayerState의 HPBarBackground/LeftBorder/RightBorder 3개에 임시 적용해 ScreenShot00017.png로 회전된 HUD 표시를 확인한 후 기존 Brush를 복원했다. PIE 세션은 유지했다. C++ 변경이 없어 DLL 빌드는 하지 않았다. 정량 AA 품질/성능 측정은 미실행이다.

저장 확인: PIE가 에셋 저장을 막아 런타임 Brush 복원 후 플레이를 종료했다. M_UIBorderAA/MI_UIBorderAA 각각 save_loaded_asset=True와 실제 uasset 파일 존재를 확인했다. 생성 스크립트도 저장 실패 시 assert로 중단하도록 보완했다. 최종 에디터 상태는 PIE 종료다.

AA Border 축소 소실 수정: 사용자 증상은 Designer 축소 시 Border 자체가 사라짐이다. 기존 수식에서 3px 이하 크기의 HalfSize가 0이 되는 것을 확인했다. 각 축의 여백 제한과 최소 AA 폭을 수정하고 M_UIBorderAA를 저장(True)했다. 128/16/8/4/2/1/0.5px 수치 검증에서 모든 HalfSize가 양수이고 전체 크기의 75% 이상이 남음을 확인했다. 셰이더 컴파일 오류 없음. Designer 줌의 실제 화면 재현/비교는 아직 수행하지 않았다. 백업: Saved/Backups/UIBorderAA/M_UIBorderAA-before-inset-fix.uasset.

AA Border 뭉개짐 보정: Surface AA가 실제 WBP에서 비활성임을 확인했다. MI 값은 ThicknessPixels=2, InsetPixels=1.5, AAWidth=1이었다. Border 셰이더를 축별 box coverage로 변경하고 저장(True)했다. 내부 coverage=1, 경계=.5, 외부=0 및 0/0.1/0.5/1/2/4px stroke의 적분 면적 보존을 수치 확인했다. 셰이더 컴파일 오류 없음. get_preview는 Designer 대신 주 에디터 화면을 캡처해 사용자 증상인 줌별 품질을 검증하지 못했다. 실제 Designer 확대/축소 품질 확인은 남아 있다. 백업: Saved/Backups/UIBorderAA/M_UIBorderAA-before-coverage-fix.uasset.

## 2026-10-10 — 최초 락온 입장 완료 기록

TerLockOnComponent에 오너별 완료 액터 weak set, IsLockOnComplete, HasCompletedLockOnEntry, OnLockOnCompleted를 추가했다. Controller가 완료 기록에 따라 타겟 전환 중에도 전체 입장을 선택한다. TargetInfoWidget은 Shrink 시작에서 한 번 완료를 통보하고 Controller가 오너 기록을 갱신한다. 취소/이전 대상/중복 알림은 기록하지 않는다. 기존 카메라 타겟 선택과 완료 판정은 분리했다.

빌드: LockOnEntry-build.log Succeeded. 신규 테스트 최초 실행은 추상 TargetInfoWidget 생성 ensure로 실패하여 기존 테스트와 같은 구체 ArmorInfoWidget으로 수정했다. 수정 후 재실행 결과는 아래에 기록한다. 테스트는 취소·이전 대상 알림·Shrink 경계·중복 기록·재락온 즉시 완료·오너별 독립·미방문 타겟 전환·큰 DeltaTime을 확인한다.

최종 검증: 재빌드 Succeeded. LockOnEntry-tests.log에서 ArmorDocking/ArmorShields/HUDSurface/LockOnEntry/Presentation/TextReveal 6개 모두 Success. HUDTest PIE에서 최초 StartLockOn 직후 완료 false, 연출 진행 후 완료 true, 해제 후 동일 액터 재획득 즉시 true를 확인했다. 다른 미방문 몬스터 획득 및 같은 프레임 내 취소/재획득은 false, 이후 실제 HUD 연출 종료 알림으로 true가 됨을 확인했다. 테스트를 위한 몬스터 이동은 PIE 인스턴스에만 적용하고 플레이를 종료했다. 실제 방향 입력에 의한 타겟 교체 화면은 별도로 검증하지 않았으며 동일 SetLockOnTarget 콜백 경로와 신규 자동화 테스트로 확인했다. 에디터는 HUDTest 맵으로 열어두었다.

종료 검증 정정: stop_play 요청 중 에디터가 PlayLevel.cpp:553 assertion으로 종료됐다. TerGame.log의 shortest root path는 UnrealEdEngine.Trans → TransBuffer.AddReferencedObjects → WBP_ArmorInfoVerWidget.InfoContent(VerticalBox) → GameInstance다. 완료 판정 관련 PIE assert는 모두 통과했으나 정상 PIE 종료는 통과하지 않았다. 이 별도 Undo/위젯 수명 문제는 이번 완료 기록 변경에 포함하여 수정하지 않았다. 에디터를 다시 시작했다.

## 2026-10-11 — 락온 해제 블링크 복구

HideLockOnTarget과 숨김 완료 후 정리 플래그를 추가하고 Controller 해제 경로를 연결했다. 기존 시간차/블링크 속성을 재사용하고 BP 툴팁을 수정했다. LockOnEntry 테스트에 표시 보존·어두워졌다 재점등·지연 아머 대기·최종 정리·숨김 도중 재락온 취소 검증을 추가했다. 검증 결과는 아래에 기록한다.

검증: LockOnHide-build.log Succeeded. LockOnHide-tests.log에서 TargetInfo 자동화 테스트 6개(ArmorDocking/ArmorShields/HUDSurface/LockOnEntry/Presentation/TextReveal) 모두 Success. 신규 숨김 검증에서 블링크 알파 재점등, 지연 아머 대기, 종료 후 정리, 동일 타겟 재락온 시 지연 정리 취소가 통과했다. git diff --check 통과. 이번 변경의 PIE 화면 검증은 수행하지 않았다. 사용자 자산은 수정하지 않았다.

## 2026-10-11 — 스캔 인포 소멸 타이밍 수정

현재 TargetInfo WBP의 Row Disappear Duration=0.08, Disappear Blink Interval=0.13을 읽어 기존 주기 압축 원인을 확인했다. 양수 소멸의 최소 두 주기 보장 및 완료 블링크 종료 대기를 구현했다. TextReveal 테스트에 짧은 소멸/긴 주기 조합, 0초 유지, Shrink/Settled에서 완료 블링크 대기 검증을 추가했다. 결과는 아래 기록한다.

검증: ScanInfoBlinkEnd-build.log Succeeded. ScanInfoBlinkEnd-tests.log TargetInfo 자동화 테스트 6개 모두 Success. 0.08초/0.13초 조합의 최소 0.26초 유지, 두 번째 재점등, 즉시 소멸 옵션, Shrink/Settled 완료 점멸 대기 및 소멸 시작을 검증했다. git diff --check 통과. 실제 PIE 화면 품질은 이번 턴에 검증하지 않았다. 에디터를 저장 후 종료해 빌드했으며 검증 후 HUDTest 맵으로 재실행한다.

## 2026-10-11 — 프레임 추적 후 스캔/축소 동기화

Saved/Logs/ScanInfoTiming-before.json에 PIE Slate 프레임별 패널 표시와 3행 알파를 기록했다. 백그라운드 CPU 제한을 측정 중에만 비활성화하고 원래 true로 복원했다. 약 120fps 측정에서 축소 시작 약4.57초, 마지막 행 점등 종료 약4.82초, 패널 숨김4.928초로 확인했다. 박스 축소 종료 예정5.445초보다 스캔이 먼저 끝났다. 별도 WBP 애니메이션은 없고 시계 중복 증가도 코드 경로에 없다. 양수 최초 소멸 시간을 박스 축소 시간으로 하한 연결했다.

PIE 종료에서 이전과 같은 PlayLevel.cpp:553 assertion(TransBuffer → Armor WidgetTree → GameInstance 참조)이 재현됐다. 로그는 ScanInfoTiming-PIE.log에 보존했다. 이 종료 문제는 스캔 시계 수정과 별도이며 원인 수정은 하지 않았다. TextReveal 테스트에 박스 축소 길이 하한 및 타겟 교체의 독립 시간 검증을 추가했다.

최종 검증: ScanInfoShrinkSync-build.log Succeeded. ScanInfoShrinkSync-tests.log TargetInfo 6개 테스트 모두 Success. 최초 소멸 0.88초 하한, 이전 조기 종료 이후 재점등, 타겟 교체 독립 시간 검증을 통과했다. diff --check 통과. 수정 전 PIE 프레임 측정은 수행했으며 수정 후 PIE 화면 재측정은 하지 않았다. 에디터는 HUDTest로 다시 실행한다.


## 2026-10-11 — 스캔 비텍스트 점멸 / 이미 스캔한 대상 재락온

이미지·보더는 기존 TextLines 알파 갱신에서 제외되어 있었고, 재락온은 bTargetChangeAnimation 시간 하한 예외를 사용했다. 스캔 위젯 시각 요소를 행에 연결해 생성·소멸 점멸을 적용하고 재락온 예외를 제거했다. 원래 색상/투명도 보존, Border 자식 텍스트 중복 알파 방지, 재표시 시 알파 누적 방지 및 재락온 0.88초 하한 검증을 TextReveal 테스트에 추가했다.

최종 검증: ScanInfoVisuals-build.log Succeeded. ScanInfoVisuals-tests.log에서 Ter.UI.TargetInfo 자동화 테스트 6개 모두 Success. 이미지/보더 생성·소멸 점멸, Designer 알파 유지, 자식 텍스트 중복 적용 방지, 재표시 알파 복원, 재락온 소멸 시간 하한을 검증했다. 실제 PIE 화면 비교는 이번 턴에 수행하지 않았다. 에디터는 HUDTest로 다시 실행한다.


## 2026-10-11 — 스캔 BP 속성 정리

이미지/보더 독립 점멸 스위치와 박스 축소 시간 일치 스위치를 추가했다. 기존 기본 동작을 유지하고 텍스트·행 시간 설정은 공유한다. TextReveal 테스트에 이미지/보더 독립 제어 및 시간 보정 해제 검증을 추가했다. 검증 결과는 아래 기록한다.

검증: ScanInfoBPControls-build.log Succeeded. ScanInfoBPControls-tests.log에서 TargetInfo 테스트 6개 모두 Success. 새 스위치별 독립 동작과 시간 보정 해제를 검증했다. git diff --check 통과. Designer 화면 확인은 미실행이며 HUDTest 에디터를 재실행했다.


## 2026-10-11 — 스캔 소멸 비동기 시간차 강화

짧은 행 간격에 긴 행별 소멸 구간이 겹치던 원인을 수정했다. 전체 길이 계산을 바꾸지 않고 대기/점멸 구간을 재배분하는 BP 비율 속성을 추가했다. TextReveal 테스트는 비율 변경 전후 전체 시간 동일, 두 점멸 주기 보존, 앞 행 종료 뒤 뒷 행 재점등, 여러 시드/전체 행의 기존 종료 시각 준수를 검증한다.

검증: ScanInfoStagger-build.log Succeeded. ScanInfoStagger-tests.log TargetInfo 자동화 테스트 6개 모두 Success. 전체 소멸 길이 보존, 최소 두 주기, 앞 행 종료 뒤 뒷 행 재점등, 32개 시드의 3개 행 종료 시각 검증 통과. diff --check 통과. 실제 PIE 화면 비교는 미실행. HUDTest 에디터를 다시 실행했다.


## 2026-10-11 — 마지막 소멸 끊김 완화

Narsha 읽기 검사로 실제 WBP의 ScanInfoFadeCurve=C_EaseInOut과 끝 구간 샘플, 이미지/보더 스위치 true를 확인했다. 이진 블링크 전환 경계를 완화하고 전체 시간 안에 최종 페이드를 추가했다. BP 속성 2개와 툴팁을 노출했다. TextReveal에 재점등/소등 경계 밝기, 평탄 커브의 종료 직전 알파, 기존 시간 보존, BP로 기존 즉시 전환 복원 테스트를 추가했다.

검증: ScanInfoSoftEnd-build.log Succeeded. ScanInfoSoftEnd-tests.log TargetInfo 자동화 테스트 6개 모두 Success. 점멸 경계 알파 완화, 평탄 커브에서도 종료 직전 알파 0.001 미만, 기존 전체 길이 및 BP 0값 복원 동작 검증 통과. diff --check 통과. 실제 WBP 커브는 읽기 확인했으며 수정 후 PIE 화면 비교는 미실행. HUDTest 에디터를 다시 실행한다.
# 2026-10-15 — HealthPercent 추가

구현: HealthPercent(0~1) FieldNotify 추가, SetHealth에서 계산.
기존 ViewModel 자동화 테스트에 GAS Health 변경/MaxHealth 변경/ASC 없는 대상의 비율 검증 추가.
검증: TerGameEditor 빌드 성공(TargetHealthPercent-build.log), Ter.UI.TargetInfo.ViewModel
자동화 테스트 성공·종료 코드 0(TargetHealthPercent-tests.log). 실제 Widget BP 바인딩은 변경하지 않았다.

## 2026-10-15 — HUD 레이아웃 BP 이관

구현 완료:

- 네이티브 아머 기본 트리/SizeBox 아이콘 생성 및 세로·가로 재부모화 제거.
- 사용자가 정리한 ArmorInfoLayout 안의 Ver/Hor 계층을 유지하고 데이터·이벤트 연결.
- 스캔 패널을 TargetInfoHUD에 사전 배치하고 네이티브 슬롯 덮어쓰기 제거.
- ArmorInfoHUDSurface의 HUDContent를 새 Layout으로 교체.
- 아이콘 크기·간격을 BP로 이동, 기존 동작 설정은 바깥 Layout으로 이전.

검증 진행:

- TerGameEditor C++ 빌드 성공. 테스트 픽스처의 추상 UserWidget 생성 문제를 수정하여 재빌드 중.
- 관련 WBP 9개 컴파일 성공(error_count=0).
- HUDTest PIE: 실제 락온 완료, 사전 배치 스캔 패널 및 텍스트 3개 바인딩 확인.
- PIE 임시 TEST 모델로 BP 쉴드 엔트리 3개 생성 및 실제 ArmorVM 연결 확인.
- 초기 TargetInfo 회귀 테스트 7개 중 6개 성공. ArmorDocking은 테스트 픽스처 ensure로 실패하여 수정.
- 최종 재빌드/자동화 결과는 아래에 추가한다. 실제 게임의 모든 해상도/전환 화면 비교는 미완료.

최종 검증: `HUDLayoutToBP-build.log` Succeeded. 독립 UnrealEditor-Cmd 실행의
`HUDLayoutToBP-tests.log`에서 TargetInfo 테스트 7개 모두 Success, 종료 코드 0.
ArmorDocking은 실제 사용자 Layout/Ver/Hor/아이콘 WBP를 로드하여 BP 엔트리 생성,
부모 관계·아이콘 크기·복호화 시계 보존과 가로 전환/복귀를 검증했다.
`git diff --check` 통과. PIE TEST 모델은 세션에서만 주입했으며 저장하지 않았다.

## 2026-10-15 — Target HP Percent 연결 복구

- 완료: HP WBP의 Manual MVVM에 실제 락온 TargetVM을 전달하도록 부모 WBP 이벤트 연결.
- 검증: HP/TargetInfo/Surface BP 컴파일·저장 성공. C++ 변경이 없어 재빌드는 수행하지 않았다.
- PIE 최초 락온의 실제 체력 10000/10000, VM 비율 1.0, ProgressBar Percent 1.0 확인.
- 플레이 중 실제 피격 이후 Health=3700, MaxHealth=10000, HealthPercent=0.37,
  ProgressBar.Percent=0.37 및 MVVM 소스와 현재 락온 모델의 동일 경로 확인.
- 결과: Saved/Logs/TargetHealthBPBinding-checks.json. 임의 체력 주입 없이 실제 GAS 값을 읽었다.
- 미검증: 타겟 교체·해제의 별도 실행 검증. 이벤트는 교체 모델과 null을 동일 setter에 전달한다.

## 2026-10-15 — TargetInfo/ArmorInfo 코드 정리

구현 완료: 전환 래퍼 통합, 가로 자식 캐시, 중복 캐시 대입 제거, 목록 메모리 예약,
스캔 바인딩 함수명 정정, HealthPercent 계산 원천 통일, 헤더 기능별 선언 정리.
같은 WBP 재표시 시 구독 복구 누락을 수정하고 ArmorDocking에 회귀 검증을 추가했다.
BP 자산·공개 BP API·애니메이션 파라미터는 수정하지 않았다. 기존 staged 변경은 유지했다.
빌드/자동화 검증 결과는 아래에 기록한다.

검증 완료: TargetHUDCleanup-build.log Succeeded. TargetHUDCleanup-tests.log의 TargetInfo
자동화 테스트 7개 모두 Success, 종료 코드 0. 실제 Layout WBP의 도킹·복귀·부모 관계 보존과
재표시 후 이름 변경 통지를 포함한다. git diff --check 통과. 이번 정리에서는 PIE 시각 비교를
추가 수행하지 않았으며, 작업 시작 시 닫혀 있던 대화형 에디터는 실행하지 않았다.

## 2026-10-15 — 클래스 private 보조 함수 이관

PlayerCombat의 익명 네임스페이스와 ArmorInfo의 Private 네임스페이스를 제거했다.
보조 함수·상수를 각 클래스의 private static 멤버로 이관했으며, 관련 영역에 남은
네임스페이스는 공유 GameplayTag 선언뿐이다. 빌드/회귀 검증 결과는 아래에 기록한다.

검증: ViewModelPrivateHelpers-build.log Succeeded. ViewModelPrivateHelpers-tests.log에서
PlayerCombat 1개와 TargetInfo 7개, 총 8개 테스트 모두 Success 및 종료 코드 0 확인.
관련 ViewModel의 네임스페이스 제거와 클래스 private 선언·정의 일치를 검색으로 확인했다.

## 2026-10-15 — ArmorInfoHUDSurface의 오래된 HUDInfo GUID 복구

스크린샷의 SeenVariableNames Ensure를 엔진 컴파일러 코드와 대조했다. 해당 자산을 백업하고
컴파일러가 정리한 GUID 메타데이터를 강제 저장했다. 재로드 성공, 재컴파일 error_count=0,
복구/재로드 구간의 GUID Ensure 0건 확인. HUDInfoLayout NamedSlot 연결은 유지했다.
기존 Message Log 항목은 과거 기록이므로 자동 삭제하지 않았다. C++ 재빌드와 PIE는 수행하지 않았다.

## 2026-10-20 HUD 갱신 비용 정리

- 구현 완료: 아머 1회 정렬, 작업 배열 용량 재사용, 액터 메시 목록과 프레임 투영 공유.
- 구현 완료: 텍스트/glyph 완료 상태와 변경된 알파만 적용. 늦은 원문 변경·소멸·재진입 보존.
- 구현 완료: 연결선 MID의 변경된 float 입력만 전송, 고정 FName 재사용.
- 검증 진행 중: 최종 빌드 및 TargetInfo 회귀 테스트.
- 미검증: 실제 PIE 시각 비교, 패키징, 대표 부하의 Insights CPU/GPU 측정.
- 검증 완료: 최종 TerGameEditor Win64 Development 빌드 성공(58.65초). 로그 Saved/Logs/TargetHUDUpdateCaches-final-build.log.
- 검증 완료: 최종 DLL로 Ter.UI.TargetInfo 9/9 성공. 신규 TEST.UpdateCaches 및 기존 TextReveal/Presentation/ArmorDocking/ArmorShields/ArmorSignalLoss/HUDSurface/LockOnEntry/ViewModel 포함. 로그 Saved/Logs/TargetHUDUpdateCaches-tests-final.log, 보고서 Saved/TargetInfo/UpdateCacheTestReport.
- 신규 회귀 검사: 연결선 최초 5회→동일 입력 0회, 꺾임만 변경 1회, 두께만 변경 1회, 전체 평행이동 0회, MID 교체 5회. 텍스트 완료·늦은 데이터 갱신·재시작·완료 후 행 소멸 알파 보존 통과. 현재 메시 bounds/가시성 및 같은 개수의 컴포넌트 교체 감지 통과.
- 테스트 구성 수정: 첫 실행의 추상 TerTargetInfoWidget 직접 생성 ensure를 기존 구체 TerArmorInfoWidget 사용으로 수정했다. 최종 실행의 신규 테스트에는 해당 ensure가 없다.
- 정적 최적화 확인: 아머 정렬은 생성 시 1회, 작업 배열 용량 재사용, 액터/투영 키 해시 조회, 안정된 텍스트/연결선 setter 생략. 메시 구성 검증과 이동 중 화면 투영은 여전히 필요하다. 실제 ms 개선 및 PIE 시각 비교는 미측정이다.

## 2026-10-22 아머 리드라인 시작점 부착 수정

- 증상: 아머(부위) 리드라인의 부위 쪽 끝이 ㄱ자 코너스캔에 닿지 않고 떨어져 있음.
- 원인: Armor는 시작점을 HUDLeaderSocketName 소켓의 화면 투영 위치로 덮어썼다(78a9426a).
  907487e3에서 ㄱ자에 Corner Line Padding/Inset Ratio가 추가되면서 소켓 위치와 실제 ㄱ자 영역이 어긋났다.
- 조치(사용자 정의 반영): 시작점은 렌더박스 중앙에서 연결점 방향으로 출발하고, 그려진 ㄱ자 영역 경계에서
  보이기 시작한다(내부 미표시). `GetLeaderStartBounds`가 TerTargetCornerScanWidget::GetCornerBounds와 같은 규칙으로
  아머 ㄱ자 영역을 계산한다. 일반 타겟은 패딩이 없어 기존 결과와 같다.
- 리드라인 시작에 소켓(TryGetLeaderWorldLocation)은 더 이상 사용하지 않는다. 데이터·뷰모델 API는 남겨 두었다.
- 검증: 빌드 성공, Ter.UI.TargetInfo.* 통과(기존 ArmorGauge 1건 실패는 무관). L_HUDTest 락온 스크린샷에서
  네 부위 리드라인이 각 ㄱ자 경계에서 시작함을 확인.

## 2026-10-23 락온 배치 복구 검증

- 완료: 손상된 두 Config를 승인받아 HEAD 바이트로 복구. git diff 없음, 손상본 별도 보존.
- 완료: Full Extension Fill 및 영벡터 SpacingPattern 적용, PC의 별도 HUD 생성 해제.
- 완료: 승인한 ArmorPerCell 75→1000 BP 기본값 변경. 컴파일 error_count=0, 저장 성공.
- PIE 확인: WholeTarget HUD 1개, HP X=708.291의 화면 중앙 상단 배치.
- PIE 확인: 네 아머 모두 10개 엔트리, 패널 HitTestInvisible(표시), Current/MaxArmor=10000 유지.
- 이전 PIE 실험에서 134개/폭1741/Hidden → 10개/폭약213/표시 전환 확인.
- 제한: 최종 스크린샷은 메뉴가 HUD를 가린 상태라 리드라인 시각 확인 증거로 사용하지 않았다.
  합류 전 리드라인의 최종 육안 확인은 남아 있다. 합류 후 리드라인 숨김은 기존 동작이다.
- 검증용 보스·표시 실험은 PIE에서만 수행하고 종료했다. 맵/전투 기본값은 저장하지 않았다.
- C++ 변경이 없어 재빌드는 하지 않았다. 갱신 루프나 캐시 추가 없이 BP 설정으로 해결했다.

### 추가 검증 완료: 기본 HP·아머 아이콘 실제 화면

- 발견/복구: M_TargetInfo_ShieldTile Texture Sample의 Texture=None → 기존 T_TileBlock.
- 런타임 확인: 아이콘 12×12, FillRatio=1, BaseColor 파랑, opacity=1. 기존 HP Percent도 정상 전달.
- 최종 육안 확인: Saved/Screenshots/WindowsEditor/ScreenShot00097.png에서 기존 빨간 타겟 HP 바와
  네 아머 이름·파란 아이콘을 확인했다. 9400/10000, 5380/10000 등 실제 감소량에 따라 오른쪽 표시가 줄어든다.
- 앞선 패널 가시성 확인만으로 아이콘 표시까지 확인했다고 판단한 것은 불충분했다.
  이번에는 실제 게임 화면에서 확인했으며, 기본 HP 바의 제거·재생성은 하지 않았다.
- 머티리얼 재컴파일·저장 성공. C++ 변경 없음, PIE 종료 완료.

## 2026-10-23 아머 게이지 표시 방식

- 구현/빌드 완료: Icons/ProgressBar BP 선택, 보간 재사용, 최대값 알림, 비활성 경로 엔트리 생성 생략.
- BP 연결 완료: Ver/Hor에 공통 WBP_ArmorInfoWidget 배치, BindArmorProgressBars 명시적 연결.
- 검증 완료: TerGameEditor 빌드 성공(79.64초), Ter.UI.TargetInfo.TEST.ArmorGauge Success.
  보간 중간값, 월드 delta=0, 최대값 단독 변경, 가로 전환, 같은 값 setter 생략 및 기존 아이콘 MID 검사 포함.
- BP 4개 컴파일 error_count=0 확인. 기본 모드는 ProgressBar.
- PIE 확인: Hor 게이지 4개와 기존 빨간 HP바(ScreenShot00099), Ver 게이지와 부위 리드라인 4개(ScreenShot00100).
  Icons 런타임 전환 시 각 부위 10개 엔트리 복구 확인. 게이지 모드 엔트리 0개.
- 테스트 종료 및 에디터 백그라운드 CPU 제한 원래 값 복원 완료. 맵/전투 기본값 저장 없음.
- 승인한 손상 소스 23개 복구 완료. 기존 인벤토리 변경 6개는 세션 패치로 복원하여 크기 대조 완료.
- 발견 사항: Git index에도 기존 NUL 손상본이 있다. 이번 작업은 stage/commit을 변경하지 않았다.
- 후속 요구(진행 전 확인 중): 최대 수치에 비례한 폭 100~1500, 높이 BP 값 유지.

### 최대값 기반 폭 구현·검증

- 구현 완료: HP MaxHealth MVVM → BP UpdateGaugeWidth. 아머 MaxArmor 이벤트 → Ver/Hor BP UpdateGaugeWidth.
- BP Width 범위 속성 4개 노출: Minimum/Maximum Capacity, Minimum/Maximum Gauge Width.
- 빌드 성공: Saved/Logs/ArmorGaugeWidth-build.log (47.85초).
- 검증 완료: 실제 BP 함수 입력 0/100/15050/30000/50000에 폭 100/100/800/1500/1500.
  기존 HeightOverride 값 유지 확인. 결과 Saved/TEST_GaugeWidthResults.json.
- 검증 완료: HP MVVM 4개 + 아머 4부위×4개 최대값 알림, 두 레이아웃 폭 모두 일치(20개 검사).
  결과 Saved/TEST_GaugeWidthNotifications.json. 현재 아머 변경 시 전체 폭 불변 확인.
- 최종 관련 BP 5개 컴파일/저장 성공. PIE 종료 완료.
- 발견/확인 요청 중: 아머 외부 높이 20과 내부 SizeBox_57 높이40의 충돌로 실제 화면에서 행 겹침.
  내부 높이 고정 해제는 자동 승인 검토에서 범위 초과로 거절되어 아직 적용하지 않았다.
  사용자에게 외부 BP 높이만 따르도록 정리할지 확인 중이다. 폭 수식 검증과 화면 높이 검증은 별개다.
- 자동화 함수 핀은 real/double을 사용해야 한다. 구형 float/double 카테고리는 연결 실패를 유발했다.
  현재 그래프는 누락 노드·연결만 수정한 후 컴파일 성공을 확인했다.

### 높이 충돌 정리 완료

- 사용자 승인 후 공통 아머 WBP의 내부 SizeBox_57 HeightOverride만 해제했다.
- Ver/ArmorGaugeContainer 및 Hor/SizeBox_64의 높이20 유지. 외부 BP가 최종 높이를 소유한다.
- PIE 최종 패널 높이20 확인, ScreenShot00102에서 네 게이지가 겹치지 않고 표시됨을 확인했다.
- 폭 범위/최대값 기반 동작은 유지. 앞의 높이 확인 요청은 해소되었고 PIE 종료했다.

## 2026-10-23 — 락온 코너스캔·텍스트 복호화 미표시 수정

- 증상: 락온 시 코너스캔과 텍스트 복호화가 보이지 않음. 연출 시계는 진행되나 렌더박스가 화면 밖(X≈-3000)에 계산됨.
- 원인: ProjectWorldBounds가 플레이어 화면 지오메트리 절대좌표와 RetainerBox 안 HUD Tick 절대좌표를 섞음.
  PIE 창 위치에 따라 재현 여부가 달라졌다. 코너스캔 마커도 Tick→Paint 절대좌표를 섞고 있었다.
- 구현 완료: 투영은 뷰포트 픽셀 비율 → HUD 로컬 직접 매핑. 마커는 Tick 공간에서 로컬 좌표 계산.
  진단용 TEST CornerPaint/CornerState 로그 제거.
- 빌드 성공: Saved/Logs/TargetProjection-build.log. Ter.UI.TargetInfo 10개 모두 Success(TargetProjection-tests.log).
- 검증 완료: 사용자가 에디터에서 락온 코너스캔·텍스트 복호화 정상 표시를 확인했다.
- 남은 점: 분할 화면 미지원(shortcut 주석). 회피 영역 수집(ExtraAvoidance)은 아직 절대좌표 변환을 사용한다.

### HP 기준 선택바 정렬 / Signal Loss 페이드
- 구현 완료: 선택바 X=HP 패널 왼쪽, Y=선택 행 상단. BP Offset=(0,0) 저장.
- 구현 완료: 복호화·블링크 및 Hold 이후 기본 0.2초 Fade, 완료 후 Collapse.
  Fade Duration BP 노출, 변경된 알파만 적용, delta=0 유지 및 복구 opacity 초기화.
- 검증 완료: ArmorSelectionFade-final-build.log 빌드 Success(34.74초).
- 검증 완료: ArmorDocking / ArmorSignalLoss / LockOnEntry 자동화 검사 모두 Success.
  중간 페이드, 정지, 완료 후 Collapse, 선택 이동 목표값 포함. 최종 화면 정렬은 별도 PIE 확인 필요.

### 코너스캔 진입 재구성
- 구현 완료: 완성된 길이의 코너가 시작 배율·회전 위치에서 3회 점멸하고 대기한 뒤 렌더박스로 이동.
- 구현 완료: 코너 도착 후 내부 점 생성·이동·3회 점멸·페이드. 내부 이동 시간은 코너 이동과 독립.
- BP 노출: Start Scale, Start Rotation, Corner Blink Duration, Corner Move Delay, Corner Move Duration, Corner Move Curve.
- 검증 완료: CornerArrival-final-build.log 빌드 Success(60.79초), Presentation/LockOnEntry/ArmorDocking 모두 Success.
- BP WBP_TargetInfoHUD와 WBP_ArmorInfoLayout 컴파일 error_count=0 및 새 속성 기본값 확인.
- PIE 화면 검증: 런타임 TEST 배율1.3·회전20으로 시작 → 원래 사각형 도착 → 내부 점과 아머 코너 순차 생성 확인.
  ScreenShot00112~00115. TEST 설정은 맵/BP에 저장하지 않았다.
- 인벤토리의 공통 코너스캔 함수는 변경하지 않았다. 점멸·점 프레임·선 좌표 생성은 기존 공통 함수를 사용한다.

### 코너 시작·종료 변환과 개별 커브
- 구현 완료: Corner Appearance에 Start/End Scale + Scale Curve, Start/End Rotation + Rotation Curve.
- 기존 GrowthCurve 직렬화는 유지하며 Scale Curve로 표시. 기존 두 BP 회전 커브 초기 이관·백업 완료.
- 검증 완료: CornerTransformCurves-final-build.log 빌드 Success(35.49초).
- 검증 완료: Presentation Success. 시작 대기값, 서로 다른 커브의 중간값, 종료 배율0.8·회전360도 검사 포함.
- 두 BP 컴파일 error_count=0 및 저장 후 시작·종료값과 커브 참조 확인. 이번 추가 변경의 PIE 시각 검사는 별도 미실행.

## 2026-10-23 — 코너스캔 중앙 축소 / 아머 합류 순서

- 요청: 아머 텍스트 복호화 후 코너스캔이 중앙으로 모인 뒤 Hor 위젯으로 HP바 합류. 축소는 타겟·아머 모두 적용(사용자 선택).
- 원인: 새 PaintCornerScan이 MarkerExpansion을 박스 크기에 반영하지 않았고, 아머 소멸은 복호화와 무관한 고정 시각이었다.
  합류 시작 시 마커가 즉시 숨겨져 축소가 보이지 않았다.
- 구현 완료: 박스 중앙 축소, 아머 소멸을 Hold 종료까지 지연, 축소 완료(Settled) 후 합류. 테스트 1건 추가.
- 검증 완료: Live Coding 성공, 에디터 내 Ter.UI.TargetInfo 10/10 Success. PIE 0.5초 간격 캡처(ScreenShot00116~140)에서
  6.5초 박스 유지 → 7.0초 축소·합류 시작 → 8.0초 4개 합류 확인. 축소 중간 프레임은 샘플 간격상 1장만 확인.
- 미검증: 전체 빌드(Build.bat)는 에디터 실행 중이라 수행하지 않았다(Live Coding으로만 반영).

### 선택 아머 Hor/Ver 포커스 왕복
- 구현 완료: SelectedArmorEntryId 변화 → 합류 완료 대기 → Ver 이동 → 코너·라인3회 점멸 → Hold → Hor 복귀.
- 다른 부위 선택 시 기존 부위 즉시 복귀, 같은 부위 유지 시 반복 금지. DockOrder 및 BP 위젯 계층 유지.
- BP 설정: WBP_ArmorInfoLayout → Target Info/Armor/Selection Focus (Move Duration/Curve, Blink Duration, Hold Duration).
- 검증 완료: ArmorSelectionFocus-build.log Success(26.43초). ArmorDocking/ArmorSignalLoss/LockOnEntry 모두 Success.
  Docking 검사에 Ver 전환·정지·점멸·표시 종료·원래 순서 복귀·중복 금지·다른 부위 취소 검사 추가.
- PIE: IA_Look 입력으로 Right_Arm 선택 경로 확인. 별도 TEST VM 선택으로 Right_Arm→Left_Leg 연속 변경 검증.
  실제 레이아웃 Ver 인덱스3→0→없음, 모든 프레임 Ver 최대1개 확인. 표시 완료 후 Hor4개 복귀.
  결과 Saved/TEST_ArmorSelectionFocus.json, TEST_ArmorFocusSwitch.json 및 ScreenShot00149.
- 최적화 확인: 선택 불변·Pending 없음 구간은 추가 목록 탐색 없이 반환. Focus 시계만 갱신하고 별도 타이머·위젯 생성 없음.
  실제 CPU/GPU 시간 개선은 측정하지 않았다. PIE 종료, TEST 값 미저장.

## 2026-10-23 — 아머 배치 실패 즉시 합류
- 구현 완료: 공통 배치 실패 상태를 이용해 최초 아머는 Hold/축소 대기 없이 기존 Hor 합류 경로로 전환한다. 선택 펼치기 중 배치 실패는 점멸·Hold 없이 기존 행으로 복귀한다. 화면 투영 불가·안전 높이 부족·회피 후보 없음 경로를 포함한다.
- 검증 완료: UBT Result Succeeded (49.19초), 편집기 자동화 Ter.UI.TargetInfo.ArmorDocking / Ter.UI.TargetInfo.Presentation 각 1개 통과. 배치 실패 세 경우의 초기 합류·선택 표시 복귀·행 순서 보존과 기존 정상 Hold/축소 경로 검증. 수정 소스 diff whitespace 검사 통과.
- 검증 한계: 이번 변경의 실제 PIE 화면 시각 검증 및 CPU/GPU 프로파일링은 수행하지 않았다.
- 비용 검토: 기존 실패 판정과 합류 함수를 사용하고 Tick마다 추가 수집·정렬·쿼리·할당을 넣지 않았다. 배치 실패 시 불필요한 표시 Hold 및 선택 Focus 시간을 건너뛴다. 시간 성능 개선 수치는 측정하지 않았다.

## 2026-10-23 — ArmorInfo 현재 / 전체 아머 텍스트
- 구현 완료: Ver의 기존 ArmorInfo Common Text를 초기 레이아웃 연결에서 찾아 보관. ArmorVM CurrentArmor/MaxArmor FieldNotify에서만 수치 원문을 갱신하며 공통 SetInfoText Row 1 복호화에 등록.
- 검증 완료: Live Coding Success, 최종 UBT Result Succeeded (46.81초). WBP_ArmorInfoLayout / WBP_ArmorInfo_VerWidget 컴파일 error_count 0. Ter.UI.TargetInfo.ArmorDocking 통과(최종 run ef631b82-0271-4d3c-8f74-b2a37e60cfd9): 초기 320/500, 복호화 행 등록 및 완료 최종값, 현재값 150, 최대값 600, 동일 데이터에서 텍스트 행 중복 생성 없음 검증.
- 비용 검토: 수치 포맷은 초기화·관련 FieldNotify에 한정한다. 기존 텍스트 원문 비교와 복호화 완료 setter 생략을 재사용하며 Tick에 별도 데이터 수집·포맷·바인딩 검색을 추가하지 않는다. CPU/GPU 시간은 측정하지 않음.
- 검증 한계: 실제 PIE에서의 최종 화면 시각 확인은 미실행. Live Coding 중 별도 인벤토리 BP의 PlayerPanel 중복 컴파일 오류 및 기존 머티리얼 경로 누락도 로그에 있었으나 이번 아머 범위 밖이므로 수정하지 않았다.

## 2026-10-23 — 아머 배치 완화 및 코드 정리 검증
- 구현 완료: 일반 배치 실패 시에만 겹침48px·가장자리64px(각 축 패널 크기25% 상한)의 완화 배치를 시도한다. 완화 실패는 기존 HP 아래 합류 경로를 사용한다.
- 정리 완료: 불필요한 IsAreaClear 람다 제거, 배치 성공 상태를 bPlacementFound로 통합, 허용량 계산을 min(PanelSize*0.25, Settings/Scale)로 단순화, fallback 상태 중복 대입 제거. 공개 속성·기본값·정상 배치·대기·합류 동작은 유지한다.
- 검증 완료: TEST_ArmorPlacementCleanup-build.log Result Succeeded (8.41초). 별도 UnrealEditor-Cmd NullRHI 자동화 Ter.UI.TargetInfo.ArmorDocking Success, 1 test performed, 프로세스 exit0. 로그는 TEST_ArmorPlacementCleanup-tests-output.log. 엄격/완화 배치, 전체 막힘의 fallback, 선택 복귀·행 순서, 기존 복호화 수치 갱신 회귀를 포함한다. 수정 소스 whitespace 검사 통과.
- 비용 검토: 완화는 기존 탐색 실패 시에만 수행하고 스크래치 배열을 재사용한다. 새 Tick·검색·정렬·캐시를 추가하지 않았다. CPU/GPU 시간 개선은 측정하지 않았으며 시각 동작은 사용자 확인과 별도 자동화 결과를 구분한다.
- 별도 사항: 앞선 편집기 자동화도 13:42:35 로그에서 Success였으나 이후 편집기 종료 중 UTerInventoryPlayerWidget 소멸자 access violation 기록이 있다. 이번 정리 범위 밖이므로 수정하지 않았다. 이번 검증은 새 프로세스에서 실행했고 테스트 종료 exit0을 확인했다. 시작 로그의 기존 머티리얼 참조 누락도 별도 문제로 남는다.
등급별 HP 배치와 Normal 합산 아머 경로를 구현했다. Normal BP의 이전 보스 Hor/Ver 그래프를 제거하고 HUD와 레이아웃을 에디터에서 컴파일·저장했다. PIE에서 등급 전환과 두 바의 화면 폭을 확인하는 검증은 남아 있다.



## 몬스터별 TargetInfo 표시 프로필

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 09:49 KST.

프로필, 소프트 로더, TargetInfo 위젯 연결 및 독립 연출 진행도를 구현했다. 몬스터 BP 및 프로필 에셋은 수정하거나 생성하지 않았다. 적용 절차는 인수인계 문서 참조. 구조와 diff를 정적으로 확인했고 빌드 및 PIE는 미실행이다.


## 기본 TargetInfo DA로 표시 설정 이전

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:11 KST.

DA 속성 이전, 기본 프로필 프로젝트 설정, 의존 에셋의 비동기 적용을 구현했다. WBP와 DA 에셋 자체는 수정하지 않았다. 정적 diff를 확인했고 빌드 및 PIE는 미실행이다.


## 아머 영역 기준 복구

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:28 KST.

프로필 마커 영역이 아머 배치에도 쓰이던 결합을 수정했다. 현재 체크아웃에 프로젝트 기본 프로필 할당은 없으므로 보고된 화면의 실제 원인 재현은 미확인이다. 빌드와 PIE는 미실행이다.


## 아머 마커 몸체 제한 옵션

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:38 KST.

장갑 마커 몸체 제한 옵션 구현 및 정적 검토 완료. 빌드와 PIE 미실행.


## 아머 패널의 TargetInfo 회피 기준

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:47 KST.

아머 정보 패널의 회피 기준 수정 완료. 정적 참조 확인. 빌드와 PIE 미실행.


## TargetInfo DA 카테고리 정리

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 11:26 KST.

DA 카테고리 정리 완료. 변경된 그룹을 정적으로 확인했다. 에디터 UI 및 UHT 빌드는 미실행이다.


## 2026-11-26 — TargetInfo 연출 리팩터링 진행 상태

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 12:27 KST.

- C++ 구현 및 정적 검토 완료. DA 시퀀스와 소프트 커브 연결, 코너/점 그리기, 본 투영 기준 아머 배치, 개별 합류와 타겟 종료 조건을 구현했다.
- 에디터 작업은 기본 DA 생성 및 할당, 초기/최종 체력바 모드, Curve Float, 세로 아머 WBP 참조 설정이다. 기존 위젯 에셋은 이번 작업에서 수정하지 않았다.
- PIE 검증 항목은 코너 팔 비율, 점의 독립 시작, 대상 앞뒤로 이동할 때 아머 배치 재정렬, 최초 합류 순서 유지, 개별 5초 및 배치 실패 시 즉시 합류, 아머 선택 복귀, 아머 유무에 따른 종료 시점, 종료 이후 락온 유지 중 체력바·아머 표시다.
- 빌드·자동 테스트·PIE는 미실행이다.

- 2026-11-26 12:34 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 리드라인의 타겟 박스 내부 표시를 허용했다. 위젯의 타겟 박스 회피를 정적으로 확인했다.

- 2026-11-26 12:37 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 리드라인은 자기 아머 정보 패널 내부만 피하고 가장자리에 연결한다. 다른 아머 정보 패널은 통과할 수 있다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:41 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 패널은 전체 화면에서 위젯·타겟 인포·아머 마커·플레이어 박스가 겹치지 않는 위치를 찾는다. 리드라인 가시성은 배치와 별도로 판정한다. 위치가 확보되면 리드라인이 가려져도 표시 시간을 거친다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:43 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 배치 목표를 현재 위치와 별도로 저장하고 기존 Info Follow Speed로 보간한다. 장애물이 이동을 가로막으면 기존 경유점 검사를 사용한다. 처음 배치하거나 현재 위치가 이미 회피 영역에 겹치면 빈 위치에 즉시 배치한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:50 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 위젯 네 모서리 중 하나를 타겟·아머 마커를 감싸고 화면 안에 들어오는 원 위에 배치한다. 안쪽 원부터 검사해 공간이 부족하면 바깥 원으로 넓힌다. DA의 Armor Ring Padding과 Armor Ring Expansion으로 조정한다. 화면에 원을 맞출 수 없거나 원 위에 빈 위치가 없으면 타겟 측면에서 가까운 빈 위치를 찾는다. 기존 위치 보간을 적용한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:51 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 원 배치의 지역 변수 이름을 RingPadding으로 변경해 상속 멤버 Padding과의 C4458 충돌을 수정했다. 재빌드 미실행.

- 2026-11-26 13:03 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 네 모서리를 모두 원 위의 배치 기준으로 평가한다. PIE 콘솔에서 ter.TargetInfo.DebugArmorRings 1로 안쪽 원(빨강)과 바깥 탐색 한계(파랑)를 표시하고 0으로 끈다. 원 배치가 실패하면 타겟 중심 기준으로 필요한 원을 주황색으로 표시한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 13:07 KST (develop / eb8fdb7b8, 미커밋 작업 포함) Scan Sequence의 Debug Armor Rings 속성으로도 디버그 표시를 켤 수 있다. 활성 중 Slate 페인트를 갱신하고 화면에 맞는 원을 찾지 못한 경우 필요한 크기를 주황색으로 표시한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 13:14 KST (develop / eb8fdb7b8, 미커밋 작업 포함) Armor Ring Aspect Ratio 기본값을 1.2로 추가했다. 1.0은 원이다. 타겟과 아머 마커를 합친 중심부터 화면 중앙까지 후보를 검사해 화면 안에서 더 작은 가로 반경을 고른다. 지정한 비율이 들어오지 않으면 원에 가까운 비율을 시도한다. 디버그에 실제 탐색 타원을 표시한다. 빌드와 PIE는 미실행이다.


## TargetInfo DA 그룹과 기본 프로필

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 14:18 KST.

프로필 속성 그룹과 런타임 적용 우선순위를 변경했다. 에셋 파일 및 프로젝트 설정 미수정. 현재 체크아웃의 Config/DefaultGame.ini에 기본 프로필 할당이 없으므로 에디터에서 공통 DA를 할당하고 기존 몬스터 DA의 그룹 오버라이드를 점검한다. Load 경로·소스 참조·diff를 정적으로 확인했다. 에디터 Details, 빌드 및 PIE는 미확인이다.

- 2026-11-26 14:27 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 패널 연결점은 본의 투영 높이를 기준으로 삼으며 꺾임을 위해 작은 높이 차를 남긴다. 타원 탐색에서 높이와 외부에서 보이는 꺾임, 그릴 수 있는 리드라인을 우선한다. 자기 코너스캔 내부는 잘라내고 자기 패널 내부는 피한다. 본 투영에 실패하면 마커 중심으로 대체한다. 표시를 위해 플레이어·다른 리드라인과의 교차만으로 선을 숨기지 않는다. 위젯 배치의 박스 회피는 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:35 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 중심과 기준 반경은 전체 타겟 인포 박스만 사용한다. Armor Ring Scale 기본값은 1.1이며 과거 Armor Ring Padding 값을 대체한다. 타원이 화면 밖까지 나와도 화면 안에 들어오는 좌우 호를 사용한다. 이 경우 디버그는 주황색으로 표시한다. 타원 계산에 필요한 바운드가 없으면 위 중앙 부착 경로를 사용한다. 타겟 위 체력바도 타겟 박스 중앙 X를 사용한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:40 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 주황 타원도 배치에 사용한다. 위젯 전체가 화면 안에 들어오는 후보만 허용하고, 타원을 향하는 위젯 모서리와 본 높이에 가까운 위치를 우선한다. 정적 확인 완료. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:48 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 타원 배치는 좌우 3, 상하 2, 카메라 기준 앞뒤 1을 합산한다. 가까운 부위는 아래쪽, 먼 부위는 위쪽으로 보정한다. 가중치가 큰 부위부터 바깥 주황 타원의 자리를 먼저 찾고, 화면에 들어오는 자리가 없으면 안쪽 후보를 검사한다. 도킹 행 순서는 최초 투영 정렬을 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:51 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 안내 타원은 하나다. 기본 반경에서 자리를 찾고, 빈자리가 없으면 Armor Ring Expansion 범위 안에서 자리를 찾을 때까지 공유 반경만 확장한다. 디버그에는 현재 반경 하나만 표시한다. 기존 아머 위젯은 재배치·부착·합류·선택 펼치기 및 합류 행 재정렬에서 위치를 보간한다. 첫 표시 위치는 바로 설정한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:52 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원과 일반 아머 탐색 모두 선호 높이 주변으로 제한했다. 허용 높이는 패널 높이 두 배와 타겟 박스 높이 35% 중 큰 값이다. 근처 표시 위치가 없으면 체력바 아래로 보간 합류한다. 정적 확인 완료. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:53 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 펼침 표시 목표를 공유 타원 위로 제한했다. 화면 안에 들어오고 회피 조건을 만족하는 점 중 선호 높이 가까운 쪽을 우선하며, 더는 자리가 없으면 체력바 아래로 보간 합류한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 선호 높이와 같은 측면에 자리가 있으면 타원 탐색을 기존 확장 폭 밖까지 이어간다. 진입 연출 중 실패는 즉시 합류로 처리하지 않는다. 중앙 전체를 가리고 좌우만 비운 재현 좌표로 배치를 확인했다. TerGameEditor C++ 컴파일은 통과했으나 실행 중인 Unreal Editor가 DLL을 잠가 링크가 LNK1104로 실패했다. Unreal 자동화 테스트와 PIE는 실행하지 못했다.

- 2026-11-26 15:09 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 확장 상한을 Armor Ring Expansion과 기본 반경의 15% 중 작은 값으로 변경했다. 가까운 자리는 탐색하고 멀리 있는 화면 가장자리까지 타원을 키우지 않는다. 회귀 테스트를 가까운 슬롯과 먼 슬롯으로 수정했다. 빌드·자동화·PIE 미실행.

- 2026-11-26 15:11 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 배치 목표는 최초 배치와 선택 펼치기, 이후 Armor Reorder Interval(기본 1.3초)에 재계산한다. 이전 목표가 여전히 유효하고 새 목표까지의 거리가 Armor Reposition Threshold(기본 12 HUD 좌표 단위) 미만이면 그대로 유지한다. 프레임별 보간은 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:12 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타겟 코너스캔 박스가 아머 패널의 현재 위치나 저장된 목표를 침범하면 주기 전에도 새 배치를 탐색한다. 위치 이동에는 기존 보간을 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:18 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원에 닿는 모서리와 각도를 저장하고 매 프레임 현재 타원으로 다시 투영한다. 안착 위치의 큰 재선택은 Armor Reorder Interval(기본 1.3초)마다 진행하며 같은 시간을 이동 보간에 사용한다. 미세한 타원 추종은 기존 Info Follow Speed를 사용하고 타겟 박스 침범 시에는 주기 전에도 다시 찾는다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:24 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 추종에서는 슬롯의 화면 높이를 유지하고, 그 높이에서 기존 측면 타원과 만나는 X만 다시 구한다. 해당 높이에 교점이 없으면 가까운 타원 꼭짓점을 사용한다. 1.3초는 가중치 기반 자리 재선택 주기에만 사용하고 추종과 재배치는 모두 기존 Info Follow Speed로 보간한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:29 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 스토커 DA를 에디터 브리지로 읽어 Armor Placement=Inherit, Armor Leader Hold=5초, 주기=1.3초를 확인했다. 타원 배치 실패 시 등장 연출 완료 후 한 배치 주기 동안 다시 시도한다. 배치 없이 합류한 아머도 등장 블링크와 이름 복호화를 실행한다. 에셋 미수정. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:44 KST (develop / eb8fdb7b8, 미커밋 작업 포함) HUDTest에서 Etasphera37을 락온해 원본 아머 투영 박스가 빈 공간을 막는 원인을 확인했다. 실제 코너스캔 경계로 회피하고, 보간·등장 중에는 목표 자리를 다음 위젯에 예약한다. 같은 측면의 타원 호를 탐색하며 선호 높이가 막힌 경우 타겟 주변의 다른 높이까지 허용한다. Live Coding 적용 후 정면 및 사선 PIE 캡처에서 아머 여섯 개가 겹치지 않고 좌우에 표시됐다. ArmorDocking 자동화는 기존 WBP_ArmorInfoLayout 경로의 에셋 로드에서 실패했다. 전체 빌드는 미실행이다.

- 2026-11-26 18:57 KST (develop / eb8fdb7b8, 미커밋 작업 포함) TargetInfo DA의 Scan Sequence 속성을 영역, 코너·점 등장, 종료, 아머 패널 배치·리드라인 모양·등장 및 합류, 체력바로 묶었다. 카테고리 메타데이터만 변경했다. 빌드와 에디터 Details 확인은 미실행이다.

- 2026-11-26 19:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 닷의 종료 블링크 뒤 페이드 아웃을 추가했다. Target Entrance > Dots의 Dot Fade Out Duration 기본값은 0.15초이며 Dot Fade Out Curve를 비우면 선형으로 감소한다. 커브는 기존 비동기 에셋 로딩에 연결하고, 완료 시간에는 페이드까지 포함한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 19:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) DA의 Target Entrance > Corners에 Corner Length (px)를 추가했다. 타겟과 아머의 각 가로·세로 팔은 화면 기준 절대 길이이며 기본 40px이다. 기존 비율 필드는 저장 호환용으로 보존한다. 필요 시 기존 DA에서 새 값을 설정한다. 빌드와 PIE는 미실행이다.


## DA 프로필 선택 단순화

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:00 KST.

앵커, 표시 방식, 스캔, 타겟 리드라인 그룹의 오버라이드를 소스에서 제거했다. 에셋 편집과 빌드 및 PIE는 미실행이다. 에디터 재빌드 후 DA Details에서 그룹 토글 제거를 확인하고, 몬스터 DA 유무에 따른 설정 선택을 락온으로 검증한다.

## DA 편집 카테고리

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:13 KST.

타겟인포 DA의 연출 속성을 Animation 하위에 모으고 배치 속성을 기능별 카테고리에 정리했다. 에디터 실행과 빌드는 미실행이다. 다음 빌드 후 프로필 DA의 Details에서 각 카테고리와 기존 값 표시를 확인한다.

## 아머 배치 설정 통합

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:20 KST.

Armor Placement 통합과 로드 시 전환을 소스에 적용했다. 빌드, 에셋 재저장, PIE는 미실행이다. 기존 DA를 다시 열어 옵션과 각 배치 모드를 확인한다.

## 타겟 리드라인 타이밍

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:21 KST.

타겟 리드라인 커스텀 타이밍 제거 완료. 정적 참조 점검 완료. 빌드 및 PIE 미실행. DA를 다시 열어 항목 제거를 확인하고 타겟과 아머의 리드라인을 각각 확인한다.

## 텍스트 복호화 시간 편집

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:38 KST.

DA 편집 경로로 변경했다. 빌드 및 PIE 미실행. 에디터에서 DA의 Target, Armor, Scan Info에 서로 다른 값을 넣고 락온 시작과 변경에 적용되는지 확인한다.

## 통합 아머와 파괴 표시

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:47 KST.

통합 아머 표시 타이밍과 Signal Loss 위치를 변경했다. 빌드 및 PIE 미실행. 여러 부위가 동시에 복호화되는 상황과 서로 반대쪽 부위 파괴를 확인한다.

## 통합 아머 도킹 후 남는 텍스트

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 21:05 KST.

TerGameEditor 빌드 성공. 반복 도킹을 3회 검증하는 CombinedArmorTextDocking과 기존 ArmorShields 및 ArmorSignalLoss 자동화 성공. 기존 ArmorDocking 테스트는 삭제된 WBP_ArmorInfoLayout 경로를 참조해 해당 항목에서 중단됐다. Small Elite 실맵의 락온 화면은 확인하지 않았다.

## Signal Loss 표시 위치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:28 KST.

파괴 안내 표시 위치 enum과 세 가지 UI 경로를 구현했다. 빌드 및 PIE 미실행.

## 아머 배치 및 락온 애니메이션

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:36 KST.

최종 아머 배치와 락온 애니메이션 활성화를 분리했다. 빌드/PIE 미실행. Combine과 Below Health에서 토글을 각각 켜고 끈 뒤 락온과 재락온을 확인하고 None에서 아머 위젯이 생기지 않는지 확인한다.

## Below Health 파괴 표시

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:41 KST.

화면 상단으로 옮기던 코드를 제거했다. 빌드 및 PIE 미실행. Below Health 도킹 후 파괴해 행 위치에서 문구가 표시되고 사라지는지 확인한다.

## 타겟인포 변수 선언 정리

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:43 KST.

선언 순서와 주석 정리를 완료하고 diff 공백 검사를 통과했다. 빌드와 PIE는 미실행이다.

## 파괴 연출 중 아머 수치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:45 KST.

Signal Loss 중 아머 수치 숨김을 소스에 반영했다. 빌드 및 PIE 미실행.

## 완료한 대상 재락온

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:19 KST.

완료 대상 재락온의 즉시 표시를 소스에 반영했다. 정적 참조 및 공백 검사 완료. 빌드와 PIE는 미실행이다. 완료 전후 해제 및 재락온을 각각 확인한다.

## 락온 포스트 프로세스

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:33 KST.

카메라 modifier, 락온 이벤트 연결, 프로젝트 기본 설정 및 머티리얼 생성 작업 완료. 열린 Ter 에디터에서 M_PP_LockOnHighlight 저장을 확인했다. C++ 빌드, 패키징 및 PIE 검증은 미실행이다.

## 최초 락온 쉴드 홀로그램

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:46 KST.

첫 락온 전체 쉴드 마스크와 만료 블링크를 소스에 반영했다. 기존 머티리얼 파라미터를 사용한다. 빌드 및 PIE 미실행.

## 락온 화면 효과 라이브러리 이관

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:00 KST.

기존 열린 에디터에서 플레이어 화면 효과 DA에 등록하고 저장을 확인했다. 신규 네이티브 태그와 채널은 C++ 빌드 후 사용한다. 빌드와 PIE 미실행.

## 아머 포커스 코너스캔과 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:03 KST.

완성 코너스캔 표시와 PP 페이드아웃을 소스에 반영했다. 빌드 및 PIE 미실행. 아머 선택·전환·복귀와 페이드 종료 시점을 확인한다.

## 락온 월드 보정과 홀로그램 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:08 KST.

락온 화면 효과의 밝기·채도·홀로그램 종료 경로를 통합했다. 빌드 및 PIE 미실행.

## 락온 화면 효과 코드 정리

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:10 KST.

락온 화면 효과 코드 정리 완료. 공백 검사 통과. 빌드 및 PIE 미실행.

## 락온 효과 이벤트 종료

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:13 KST.

프레임 만료 검사 제거와 채널 조회 비용 감소를 소스에 반영했다. 빌드·PIE 및 성능 측정은 미실행이다.

## 아머 포커스 점멸 및 PP 등록 복구

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:19 KST.

열린 에디터에서 잘못 저장된 빈 키를 확인하고 정상 태그로 교체했다. 디스크의 DA에 Ter.ScreenEffect.Player.LockOn이 포함되어 있는지 확인했다. 코너 점멸 코드는 정적 검토했고 빌드 및 PIE는 미실행이다.

## 아머 포커스 유지 시간 DA 설정

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:34 KST.

DA 속성 및 양쪽 참조 연결을 정적 검토했다. 빌드·PIE 미실행. 값을 변경해 선택 부위의 코너스캔과 PP 유지 시간을 확인한다.

## 아머 포커스 유지 시간과 배치 실패

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:39 KST.

포커스 유지 조기 종료 경로를 수정하고 기존 회귀 테스트의 예상 동작을 갱신했다. 빌드·자동화·PIE는 미실행이다.

## 락온 포스트 프로세스 합성 순서

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 11:02 KST.

에디터에서 Blendable Priority를 0에서 30으로 변경하고 저장했다. 중첩 증상의 PIE 재현과 수정 후 검증은 미실행이다.

## 락온 중 체력바 위치

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:25 KST.

DA 속성과 런타임 선택 로직을 연결했다. 공백 검사 통과. 이번 변경의 빌드 및 PIE는 미실행이다. 일반 또는 엘리트 적의 DA에서 시작과 최종 위치를 각각 다르게 설정해 확인한다.

## 상시 체력바 표시

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:27 KST.

DA 체크박스와 상단 체력바 등록·해제 경로를 구현했다. 공백 및 참조 검사 완료. 빌드·PIE 미실행.

## 상태별 체력·아머 게이지 폭

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:04 KST.

게이지 네 폭 범위와 상태별 선택 경로를 추가했다. 빌드·PIE 미실행. 서로 다른 최대 HP와 아머를 가진 적에서 락온, 도킹, 부위 재선택 시 폭을 확인한다.

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:20 KST.

체력 폭 선택을 체력 배치에 연결했다. Above Target 유지, Screen Top Center 전환, 쉴드 도킹 경로의 소스 참조를 확인했다. 빌드·PIE 미실행.
