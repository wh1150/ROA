# 락온 대상 정보 HUD — AI 개발 명세

현재 코드 계약과 후속 개발 계약을 구분한다.
요구사항은 [인수인계](01_Requirements_Handoff.ko.md), 검증 근거는 [진행도](03_Development_Progress.ko.md)다.

## 범위와 파일

- C++: `Source/TerGame/UI/TargetInfo/TerTargetInfoComponent.h/.cpp`, `TerTargetInfoWidget.h/.cpp`.
- WBP: `/Game/Ter/UI/TargetInfo/WBP_TargetInfoHUD`.
- 기존 기반: `UTerUIUserWidget`, `UTerUIExtensionData`, `Ter.UI.Extension.HUD.Full`.
- 몬스터가 정보를 공급하고, 플레이어가 HUD를 소유한다. 별도 모듈·플러그인·탐색 시스템은 추가하지 않는다.
- BP는 데이터 설정·HUD 생성·대상 요청·내부 디자인, C++은 구독·투영·배치를 담당한다.
- 기존 TerUI·Experience·GAS·캐릭터 BP의 무관한 변경을 포함하지 않는다.
- 프로젝트 EngineAssociation은 5.8이다. 일반 5.7 지침을 이유로 엔진 연결을 변경하지 않는다.

## P0 — 정보 공급과 대상 연결: 구현됨

`UTerTargetInfoComponent`는 Tick하지 않는다. DisplayName, Health, MaxHealth, TrackedMeshes를 제공한다.
SetHealth는 MaxHealth >= 1, Health = Clamp(Health, 0, MaxHealth)로 보정하고 OnInfoChanged를 발행한다.
SetDisplayName도 이벤트를 발행한다. GetTrackedMeshes는 유효한 같은 Actor의 메시만 중복 없이 반환한다.
체력은 러프 데이터다. GAS 연결은 다른 담당자의 공급 계층에서 처리한다.

`SetLockOnTarget`은 이전 구독 해제 → 유효 대상의 약한 참조 저장 → 화면/배치 초기화 → 새 구독 → 갱신 순서다.
ClearLockOnTarget은 null 대상 설정이다. HandleInfoChanged는 선택적 BindWidget 필드를 갱신하고
OnTargetInfoChanged BP 이벤트를 발행한다. 해제 시 이름 공백·체력 0·표식 캐시 무효 상태가 된다.
NativeDestruct에서 구독을 해제하고 NativeConstruct에서 복원한다. 약한 참조는 대상 수명을 연장하지 않는다.

## P1 — 바운드, 배치, 입력: 구현됨

### 프레임 흐름과 좌표

NativeTick → UpdateScreenBounds → UpdateMarker → UpdateInfoPlacement → UpdateLeader.
NativePaint → MID 표식/리드라인.
화면 수평은 HUD 로컬 X, 세로는 HUD 로컬 Y다. 사용자 표현의 높이 Z는 몬스터 높이의 화면 세로 보정이다.
최소 간격·최대 수평 거리·표식 두께는 화면 픽셀 기준이다. 패널 크기는 WBP의 DesiredSize다.

UpdateScreenBounds는 명시적 등록·가시 메시의 월드 AABB를 합치고 8개 모서리를 화면에 투영한다.
PlayerScreenGeometry.LocalToAbsolute(Pixels / ViewportScale) → HUDGeometry.AbsoluteToLocal로 변환한다.
GetTargetScreenBounds는 HUD 로컬 Min/Max와 유효 여부를 반환한다.
몬스터의 투영 모서리가 하나라도 실패하면 바운드를 무효화한다. 정밀 근평면 클리핑은 P4다.
로컬 Pawn의 가시 MeshComponent도 합산한다. 숨겨진 Pawn·OwnerNoSee·HiddenInGame·캡슐은 제외한다.
플레이어는 카메라 앞 모서리의 투영점만 사용한다. 부분 투영은 근사 바운드이며 실루엣 보장이 아니다.

### 배치 순서

1. InfoPanel이 Canvas의 직접 자식인지, 바운드·크기·표시 공간이 유효한지 확인한다.
2. SafeTop/Bottom을 제외 비율로 계산한다. InfoGap / Geometry.Scale로 모든 회피 바운드를 확장한다.
3. 최초 위치는 몬스터 우상단이다. 이후 InfoPositionRatio * HUDSize로 기존 위치를 복원한다.
4. 수평 간격이 Limit = Max(InfoFollowDistance, InfoGap) / Scale보다 크면 초과분만 보간한다.
   signed TowardTarget은 패널과 몬스터 사각형의 수평 분리 거리다.
   Excess = Sign(TowardTarget) * (Abs(TowardTarget) - Limit), Goal = Current + (Excess, 0).
5. 접촉 시 모든 회피 영역의 경계 X/Y 조합을 안전 영역에 보정해 최소 이동 후보로 밀어낸다.
   N개 영역일 때 각 축 후보는 1+2N개다. 등록 개수는 필요한 소수 대상으로 유지한다.
6. PreferredY = Clamp(TargetBounds.Min.Y - Gap - PanelHeight, SafeTop, SafeBottom - PanelHeight).
   수평 임계값과 무관하게 세로를 보간한다. 경로가 막히면 안전한 측면을 먼저 거친다.
7. 최종 위치의 접촉을 다시 해소하고 위치 비율을 저장한다. 패널 Canvas 위치를 갱신하고 표시한다.

InfoFollowSpeed를 수평/세로 보간에 사용한다. 0은 즉시 적용한다. 목적지까지 0.5px 이내면 정렬한다.
사각형 겹침과 이동 경로 검사는 같은 회피 영역 판정을 사용한다. 경로 검사는 swept panel AABB다.
접촉만으로 숨기지 않는다. 바운드 무효·전체 화면 이탈·안전 영역/배치 공간 부족에서 숨긴다.
세로 경로가 없지만 현재 위치가 안전하면 표시를 유지한다. 대상 교체는 최초 위치 상태를 초기화한다.
배치 상태는 bHasInfoPosition과 InfoPositionRatio뿐이다. 과거 추적 플래그·후보 인덱스는 사용하지 않는다.

### Designer와 데이터

InfoPanel=Border(Canvas 직접 자식), TargetName=TextBlock, TargetHealth=ProgressBar,
TargetHealthText=TextBlock. BindWidgetOptional이므로 없는 요소는 갱신하지 않는다.
HandleInfoChanged는 이름·Percent·현재/최대 체력 문자열을 갱신한다. WBP 내부 디자인은 C++에서 만들지 않는다.
P2부터 NativePaint는 전체 적 바운드에 UI 머티리얼 표식을 그린다. 내부 정보 디자인은 WBP가 유지한다.

### Tab

NativeConstruct에서 로컬 Owning Player의 입력 스택에 전용 EnhancedInputComponent를 Push한다.
ToggleInputAction의 Started → ToggleTargetInfo를 바인딩한다. NativeDestruct에서 해당 컴포넌트만 Pop한다.
WBP 기본값은 `/Game/GASP/Input/IA_LockOn`, IMC_Sandbox의 Tab 매핑을 재사용한다.
NativeConstruct 중복 호출 시 입력 컴포넌트를 중복 생성하지 않는다.
Off=Hidden, On=SelfHitTestInvisible. 숨김 중에도 대상·구독·입력을 유지한다.
입력 모드가 게임 입력을 허용하고 IMC가 활성 상태여야 한다. 대상 선택/카메라 전환은 하지 않는다.

## P2 — 전체 적 연출: 구현됨

ETerTargetMarkerPhase: None → Dot → Circle → RoundedSquare → Square → Hold → Shrink → Settled.
대상 설정/숨김→표시 전환 시 ResetMarkerAnimation을 호출한다. None은 대상 없는 대기 상태다.
bHasPlayedIntro=false이면 Dot, true이면 Settled에서 시작한다. 시작 이력은 HUD 인스턴스 단위로 유지한다.
위젯별 Elapsed와 MID를 소유한다. 큰 DeltaTime은 잔여 시간을 다음 단계로 넘기고 0초 단계는 건너뛴다.
Dot~Square는 각각 MarkerStageDuration, Hold는 MarkerHoldDuration, Shrink는 MarkerShrinkDuration이다.
Square 완료 시 Hold에 진입하며 정보/리드라인을 표시한다. Settled는 점·정보·리드라인을 유지한다.
SetHealth 이벤트는 연출을 재시작하지 않는다. 첫 연출 이후 대상 교체/재설정도 Settled로 시작한다.
HUD Hidden 중에는 Tick이 멈춘다. 화면 이탈/바운드 실패 중에는 시계가 계속 진행한다.
유효 화면 바운드의 첫 UpdateMarker에서 bHasPlayedIntro=true가 된다. 이후 재표시는 이전 단계를 재개하지 않는다.
MarkerElapsed/Expansion과 Leader 표시/Elapsed/Alpha를 초기화해 점부터 리드라인만 다시 나타난다.
bTargetInfoEnabled 기본값=false. 같은 상태의 SetTargetInfoEnabled 호출은 연출을 재설정하지 않는다.
항목 종류 enum과 장갑별 시계/MID는 실제 장갑 소비자가 생기는 P3에서 추가한다.

MarkerMaterial은 UI/Translucent M_TargetInfoMarker이고 NativeConstruct에서 MID를 생성한다.
SlateBrush가 MID를 참조하고 UPROPERTY가 GC 수명을 유지한다. WBP에는 별도 Image가 필요 없다.
머티리얼 파라미터: Size=물리 픽셀 크기, Thickness=픽셀 두께, MarkerColor, Expansion, Shape, Corner.
SDF로 점/타원/둥근 박스를 보간한다. 바운드 비율을 유지하므로 비정방형 바운드는 타원/직사각형이다.
표식 양쪽 패딩은 Thickness+2px로 머티리얼과 Slate가 동일하게 사용한다.
NativePaint는 몬스터 중심과 가장 가까운 패널 모서리를 선택한다.
표식 경계→대각선 절점→가로선→모서리 순서다. 기본 45도이며 가로 거리가 부족하면 각도를 높인다.
가로 구간은 Min(24px, 가로 거리의 35%), 대각선 가로 이동은 남은 거리 이하로 제한해 역방향 꺾임을 방지한다.
축소에 따라 시작점은 경계에서 중심으로 이동한다. 연결 끝점은 패널 모서리다. 선은 UI 표시 관계를 나타내므로 메시 위를 지날 수 있다.
정보 패널의 캐릭터 회피는 P1과 동일하다. 선 경로의 플레이어 우회는 현재 구현하지 않는다.
GetLeaderPoints가 표시 판정/렌더링에서 동일한 Start/Elbow/End를 계산한다.
매 프레임 패널 중심 X와 몬스터 중심 X로 로컬 LeaderSide(+1 우측/-1 좌측)를 계산한다.
bShouldShow = LeaderSide * (End.X - Start.X) >= 0. 수직(90도)은 표시, 반대편(90도 초과)은 숨김이다.
목표 표시가 바뀌면 LeaderBlinkDuration 동안 Cos(4πt) 펄스 두 번과 알파 보간을 적용한다.
중간 반전은 현재 알파에서 시작한다. Tab 재표시는 알파만 초기화하며 방향은 현재 배치에서 계산한다.
방향 캐시는 사용하지 않는다. 우측에서 시작했더라도 좌측으로 이동하면 대칭 판정한다. 면적/직상단 판정은 사용하지 않는다.
정보 패널과 표식은 유지하고 리드라인만 숨긴다. 배치 불가 시 선은 즉시 숨긴다.
MarkerMaterial 미지정 시 표식/리드라인은 그리지 않으므로 새 WBP의 설정을 확인한다.
생성 스크립트: Tools/TargetInfo/create_marker_material.py. 기존 머티리얼은 덮어쓰지 않는다.

## 후속 개발 계약: 미구현

### P3 — 장갑

시작 본의 자식 목록을 대상 설정 시 캐시한다. Physics Asset + BP 로컬 박스로 현재 부위 바운드를 추적한다.
부위 월드 Z를 전체 적 월드 바운드 Min.Z~Max.Z 비율(0~1)로 구하고 현재 화면 Max.Y~Min.Y에 대응시킨다.
수평은 정적/초과분 보정, 세로는 부위 비율을 갱신한다. 높이 범위는 전체 적 높이를 넘지 않는다.
전체 적 정보 우선, 같은 높이는 화면상 왼쪽 장갑 우선이다. 몬스터·플레이어·다른 정보 패널 가림을 검사한다.
전체 적 네모 완료 후 장갑 순서를 한 번 섞는다. 연출 순서와 배치 우선순위는 분리한다.

### P4 — 이탈과 근평면

안전 영역 경계 보정과 Actor 화면 이탈 판정은 별도다. 부분 이탈 기준은 구현 전 확정한다.
상하 이탈은 전체 적 정보를 중앙 상단으로 전환하고 나머지를 숨긴다. 좌우 이탈은 방향 화살표다.
동시 이탈은 상하 우선, 복귀는 기존 연출 상태 유지. 카메라 뒤 방향·근평면·DPI/해상도를 검증한다.

### P5 — 생명주기와 러프 락온

장갑 파괴 표시 후 항목 제거. 대상 삭제 자동 정리, 교체·해제·HUD 재등록의 잔여 표시/구독을 검증한다.
러프 대상 선택과 카메라 보간은 별도 책임이다. HUD에 체력 원본이나 전투 로직을 복제하지 않는다.

## 검증 계약

빌드·PIE 데이터·중간 프레임·시각 검증을 구분한다. diff 검사는 빌드/PIE 성공 근거가 아니다.
최신 플레이어 회피·세로 독립 보정의 PIE는 아직 미검증이다. 이전 배치 버전의 테스트로 대체하지 않는다.
필수 사례: 최초 배치, 수평 유지/초과분 보정, 반대편 위치 유지, 높이 복귀, 두 캐릭터 접촉,
공간 없음/복구, DPI·해상도 변경, Tab 재표시, 대상 교체·해제, 데이터 변경.
멀티플레이·실제 전투 시스템·정밀 스키닝 바운드는 현재 범위 밖이다.

## 추가 회피 목록 계약

- 위젯별 Transient TArray<TWeakObjectPtr<AActor/UWidget>>. BP Register/Unregister 및 Clear 함수 제공.
- 등록은 AddUnique, 삭제된 참조는 UpdateScreenBounds 시작 시 RemoveAll. 숨김은 등록을 유지하고 검사만 제외.
- 기본 몬스터·플레이어 회피는 기존 경로 유지. 추가 Actor 중 같은 대상/플레이어는 중복 검사하지 않음.
- 같은 월드의 등록 Actor에서 가시·등록 메시를 합산. Pawn과 같은 부분 화면 투영을 재사용한다.
- 위젯은 HUD와 같은 Slate 창인지 검사해 제거된 위젯/다른 창을 제외한다. Slate 조상 가시성도 검사한다.
- CachedGeometry 네 모서리 → 절대 좌표 → HUD 로컬 좌표 → 화면 AABB. 회전/스케일을 반영한 보수적 영역이다.
- CachedGeometry는 이전 레이아웃 값일 수 있다. 생성·이동 직후 한 프레임 지연을 허용한다.
- ExtraAvoidanceBounds를 매 Tick 재생성하여 몬스터/플레이어와 같은 Obstacles 목록에 합친다.
- 접촉 밀어내기·상단 복귀의 swept AABB 판정 모두 이 목록을 사용한다. 별도 탐색 시스템/비동기는 추가하지 않는다.
- HUD 자신·InfoPanel 및 자식을 등록하지 않는다. 다른 전체 화면 WBP 루트 등록은 호출자의 책임이다.
- 목록은 락온 교체/해제·Tab 토글로 초기화하지 않는다. ClearAvoidanceTargets는 추가 목록만 비운다.
- 현재 회피는 패널 배치 전용. 리드라인/표식 회피나 대상별 우선순위는 추가하지 않는다.
- 등록/중복/해제, 숨김 부모, 제거 후 재추가, Actor 파괴, DPI 변경, 복수 영역/공간 부족을 PIE에서 검증할 것.

## 마커 역순 변형·커브 계약

Stage 진행률은 Clamp(Elapsed / StageDuration, 0, 1)을 MarkerTransitionCurve로 평가한다.
Shrink는 ShrinkDuration 전체 정규화 진행률을 MarkerShrinkCurve로 평가한다. 커브 미지정은 선형이다.
커브 결과는 0~1로 제한하고 시간 0초는 해당 단계를 건너뛴다. 유지 시간은 MarkerHoldDuration이다.
Shrink P에서 Corner=Clamp(3P,0,1), Shape=1-Clamp(3P-1,0,1),
Expansion=1-Clamp(3P-2,0,1). 네모→둥근 네모→원→점의 역순 변형이다.
리드라인 시작점은 마지막 원→점 구간에서 중심으로 이동하고 정보 표시 상태는 유지한다.
CurveFloat는 BP에서 지정하는 에셋 참조이며, 테스트/임시 커브 에셋은 자동 생성하지 않는다.

## 리드라인 UI 머티리얼 렌더링

MakeLines 직접 렌더링을 제거하고 LeaderMID + LeaderBrush + MakeBox로 교체했다.
기본 LeaderMaterial은 생성자 FObjectFinder가 `/Game/Ter/UI/TargetInfo/M_TargetInfoLeader`를 지정한다.
BP EditDefaultsOnly로 교체 가능. NativeConstruct에서 위젯별 MID를 생성하며 Transient UPROPERTY가 수명을 유지한다.
UpdateLeader는 경로 세 점의 AABB를 두께+2px로 확장하고 LeaderBounds를 캐시한다.
StartPoint/BendPoint/EndPoint=(HUD 점-LeaderBounds.Min)*Geometry.Scale, Size=Bounds 크기*Scale.
머티리얼은 UV*Size에서 두 선분의 최소 거리 SDF를 구해 1px smoothstep으로 Opacity를 만든다.
각 선분 길이가 0이면 dot 분모를 0.0001 이상으로 제한한다. 색은 MarkerColor, 두께는 Thickness 파라미터다.
NativePaint가 캐시된 영역의 material box를 그린다. Tint 알파에 LeaderAlpha*MarkerColor.A를 곱한다.
각도 판정/경로/Tab/커브/블링크 알고리즘은 기존과 동일. 머티리얼 미지정 시 리드라인은 표시하지 않는다.
에셋 생성 스크립트는 Tools/TargetInfo/create_leader_material.py이며 기존 머티리얼은 덮어쓰지 않는다.
