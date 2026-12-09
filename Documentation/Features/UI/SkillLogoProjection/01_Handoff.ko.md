# 스킬 배경과 원형 투영
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-18 KST. 사용자 변경 포함 미커밋 상태.

## 현재 적용
사용자가 재구성한 WBP_HUDLoadingReference에서는 배경과 중앙 원이 루트 ProjectedLayers 효과 안에 함께 들어 있었고, WBP_SkillScreen 외부 LogoProjection에도 같은 효과가 활성화되어 있었다. 배경 사각형 경계가 노출되는 구성이다.
배경용 ScaleBox_174/SizeBox_17(6000×6000)은 현재 레이아웃 그대로 ProjectedArtwork에 유지했다. 중앙 원 SizeBox_16(300×300)만 새 RingProjection > RingArtwork에 감쌌다. 중앙 원의 크기, ScaleBox, 그룹별 배치/슬롯은 유지했다.
루트 ProjectedLayers와 외부 LogoProjection은 EffectMaterial=None, retain=false인 컨테이너로 변경했다. 투영 MI는 RingProjection 한 곳에서만 사용한다. 배경 이미지 자체의 Warp 설정은 보존되며 스크롤에 의한 투영 텍스처 사각형 경계는 배경에 적용되지 않는다.

## BP 조절
/Game/Ter/UI/FrontEnd/Skill/WBP_SkillScreen > Class Defaults:
- Skill UI > Logo Projection > Logo Projection Retainer Name: RingProjection으로 연결 완료.
- Strength / Movement Scale / Offset / Ring Index: 기존 조절값 유지. 원을 배경 링에 정확히 맞추는 기본 조합은 Strength=1, Scale=(1,1), Offset=(0,0).
- Skill UI > Background Parallax > Background Pan Eye: (0.5,0.3)에서 (-0.5,-0.3)으로 반전 적용. X는 좌우, Y는 상하 시점 이동 크기와 방향이다. 배경과 로고가 같은 시점을 공유한다.
데이터나 ViewModel/View Binding 변경 없음. 에디터 추가 할당 작업 없음. 이전 Units="px" UHT 오류는 메타데이터 제거로 수정된 상태다.

## 검증/테스트
두 WBP 컴파일과 저장/참조 재조회 진행. C++ 변경은 이번 작업에 없음. PIE는 실행하지 않았다.
화면을 다시 열어 상하좌우 노드 이동과 드래그/줌을 확인한다. 배경은 가장자리까지 남고 중앙 원이 함께 확대되지 않아야 한다. 상단/좌측 노드에서 로고 기울기가 해당 방향을 향하는지 확인한다. 기존 실행 중 위젯에는 변경이 소급 적용되지 않으므로 다시 열거나 PIE를 다시 시작한다.


## 2026-11-19 스킬 화면 단계 연출/습득 회전 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 기존 사용자 미커밋 변경 포함.
사용자가 적용 대상을 스킬 화면으로 확정했다. 현재 참조 WBP 경로는 /Game/Ter/UI/FrontEnd/Skill/WBP_HUDLoadingReference로 이동된 상태임을 확인했다.
열기 순서: 기존 HexTransition 완성 → 해당 WBP의 Background 면 등장 → 라인·닷 진행/블링크 → RingArtwork의 직접 자식 그룹들이 시간차로 블링크 등장. 각 그룹은 다른 그룹이 끝나기를 기다리지 않고 독립 지연으로 겹쳐 재생된다. 기존 절대 LineDelay/DotDelay가 배경 완성보다 빠르면 배경 완성 시간까지 자동으로 늦춘다. ContentDelay도 배경 완성보다 앞서지 않는다. 닫기는 동일 시간축을 역재생하고 종료/중복 열기 때 원래 opacity/아크 각도를 복구한다.
배경 면은 BackdropBackgroundName으로 찾은 Background를 사용한다. 기존 Background_Base는 해당 참조가 없을 때만 사용. WBP 계층/재질/레이아웃 변경 없음. 참조 WBP의 그리드 이미지들은 opacity 등장/블링크를 하고 기존 Background_Grid는 머티리얼 LineProgress/DotProgress의 공간적 등장도 유지한다.

### BP 조절 위치
/Game/Ter/UI/FrontEnd/Skill/WBP_SkillScreen (부모 TerSkillScreenWidget) > Class Defaults:
- Skill UI > Open Transition: 기존 Hex/Base/Line/Dot 단계 길이/커브. DotBlinkDuration/Count/Low는 완성된 라인·닷의 공통 블링크에도 사용.
- Skill UI > Ring Entrance: RingRevealDelay(라인·닷 블링크 끝난 뒤 지연), Stagger(그룹 간 간격), Duration, BlinkCount, BlinkLow.
- RingRevealOverrides: WidgetName으로 그룹을 지정해 Delay/Duration/BlinkCount 개별 설정. Delay는 링 단계 시작 기준 초. 비우면 WBP 자식 순서와 공통 간격 사용.
- Skill UI > Learn Spin: LearnSpinDuration(기본1.2초), LearnSpinTurns(기본4), LearnSpinSpeedCurve(CurveFloat soft reference).
속도 커브 X=시간0~1, Y=0 이상인 상대 각속도. 높이의 면적을 정규화해서 지정 회전 수를 유지한다. 비우면 빠르게 시작해 감속. 음수는0, 전체가0이면 등속으로 대체한다. 아크 MI의 원래 Spin(현재4도/초)은 변경하지 않으며 빠른 구간만 Image의 추가 회전으로 적용한다. 완료 후 기본 느린 회전이 이어지고 위상은 튀지 않게 유지한다. 연속 습득은 현재 각도에서 새4회전을 시작한다.
- Skill UI > Backdrop: 이름 매핑. Background, RingArtwork, Grid_Fine/Grid_Main, Overlay_9를 현재 WBP에서 확인했다. LearnSpinImageName=Arc_Progress_Cyan. 그룹명은 RedBox/BigCircle/SpinArch/MidCircle/MidDash/SmallCircle/BigDash/VectorShapes/Logo.
새 속성은 C++ 빌드/재시작 후 표시된다. 별도 WBP 부모 변경, 노드 연결, ViewModel/View Binding 변경, 필수 커브 할당 없음. 선택 커브만 사용자가 연결한다.

### 검증
정적 호출/참조/종료 처리 검토 및 엔진 GetRenderTransform API 확인. 에디터로 실제 WBP 경로/계층/Spin4 설정을 읽었다. C++ 빌드/UHT/PIE는 미실행이며 실제 회전 방향·속도와 화면 연출은 확인 필요.
빌드/재시작 후 스킬 화면 열기 순서를 확인하고 RingRevealStagger/Overrides를 바꿔 각 그룹 겹침을 확인한다. 습득 후4회전→느린 회전, 속도 커브 변경 후 회전 수 유지, 회전 중 다시 습득/닫기/다시 열기를 확인한다. UI 시간 배율/정지 조건에서 실제 shader RealTime과 Tick 델타 일치 여부도 미검증이다.


## 2026-11-19 헥사 Progress 연동/비순차 링 (이전 타이밍 설명 대체)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 변경 포함.
참조 Background 면은 실제 HexCurve 적용 후 머티리얼 Progress0.85에서 opacity0, Progress1에서 opacity1로 보간한다. 그동안 RingProjection 전체는 opacity0이라 링이 먼저 보이지 않는다. Progress1에 도달하는 헥사 종료 시점 뒤 RingRevealDelay를 기다려 각 링 그룹 블링크를 시작한다. 라인·닷 완료를 추가로 기다리지는 않으며 라인·닷의 기존 등장/블링크는 병행한다.
WBP_SkillScreen > Class Defaults > Skill UI > Open Transition > Backdrop Fade Start Progress: 기본0.85. BaseCurve는 이0.85~1 정규화 구간의 opacity 곡선으로 사용(미할당=S자). BaseDelay/BaseDuration은 이제 참조 Background가 없을 때만 쓰는 기존 바탕 fallback이다. HexDuration/HexCurve가 배경 전환 구간을 결정한다.
Ring Entrance > Randomize Ring Reveal Order: 기본true. 매번 열 때 그룹의 기본 시작 슬롯을 섞어 비순차적으로 겹쳐 블링크. Stagger/Duration/Blink 설정 유지. 이름별 RingRevealOverrides는 자동 순서보다 우선한다. false면 원래 WBP 순서.
현재 C++ 구현/정적 검토만 완료. 빌드/PIE 미실행. 빌드·재시작 후 HexDuration을 길게 두고0.85 이전 배경/링 숨김,0.85~1 배경만 보간,1 이후 링 비순차 등장과 재오픈/역재생 닫기를 확인한다.

## Idle 전체 보기 범위

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

WBP_SkillTree의 Skill UI > View > Idle Framing에서 Idle Fit Min/Max로 전체 보기 화면 범위를 설정한다. Use Idle Canvas Anchor로 트리 기준점을 지정하고 Idle Anchor에서 화면 목표점을 잡는다. 세 갈래의 배치는 NodeCanvas 디자이너의 원래 좌표를 따른다.

## 세 시작 노드의 원호 배치

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

WBP_SkillTree의 NodeCanvas에서 대시·버스트·실드 시작 노드를 원호에 맞춰 이동했다. PIE에서 전체 보기로 열어 로고 주변의 원호와 각 갈래의 연결을 확인한다.

## WBP Skill Tree 고정 배치 경계

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

WBP_SkillTree > NodeCanvas > SkillTreeLayoutBounds의 Canvas Slot 위치와 크기를 조정한다. 현재 기준 크기는 1810×780이다. 노드를 영역 안에서 이동하고 전체 보기의 위치와 줌이 유지되는지 확인한다.

2026-12-10 KST · develop / 266a89c99 · 미커밋. SkillTreeLayoutBounds는 Canvas Slot의 고정·스트레치 앵커와 Size To Content를 해석한다. Size Box의 Width Override 및 Height Override는 Size To Content를 켜면 사용한다. WBP 에셋 복원 및 빌드·PIE는 미수행.
