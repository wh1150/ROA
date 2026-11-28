# 락온 대상 정보 HUD — AI 개발 명세

현재 코드 계약과 후속 개발 계약을 구분한다.
요구사항은 [인수인계](01_Requirements_Handoff.ko.md), 검증 근거는 [진행도](03_Development_Progress.ko.md)다.

## 현재 회피 판정 계약 (4영역)

- `ScaledBounds`: 원본 중심 ± (원본 크기 × Ratio / 2 + 개체 Gap).
- `ImmediateAvoidanceRatio`는 0~1, 기본 0.8. 즉시 영역에는 Gap을 더하지 않는다.
- `DelayedAvoidanceRatio`는 최소 1, 기본 1. 외곽에 Monster/Player Gap을 각각 더한다.
- `Obstacles`는 전체 외곽과 기존 등록 Actor/Widget 회피 영역. 목적지·경유점·이동 경로 검사에 사용한다.
- `ImmediateObstacles`는 내부 영역과 등록 Actor/Widget. 화면 안전 영역 이탈도 즉시 회피 조건이다.
- 각 패널의 `MonsterAvoidanceElapsed` / `PlayerAvoidanceElapsed`는 표시 중 연속 겹침만 누적한다.
  겹침 해제·새 대상 연결 시 초기화한다. 두 개체의 접촉을 합산하지 않는다.
- 외곽만 겹치고 타이머 미만이면 `bWaitForAvoidance`로 현재 위치를 유지한다.
  이때 수평 거리 보정과 세로 재배치도 잠시 보류한다.
- 내부 접촉 또는 타이머 만료 후 `bAvoidanceMoving`을 유지하여 외곽 탈출 중 재대기를 막는다.
- 초기 배치에는 대기를 적용하지 않는다. 모든 이후 회피는 기존 지수 보간을 유지한다.
- 이미 겹친 상태의 보간 탈출은 잠시 겹칠 수 있다. 안전한 상태에서 시작한 이동은 외곽을 회피한다.
- 일반 목적지는 기존 안전 영역으로 제한하되, 경유점은 기존처럼 패널 전체가 화면 안이면 허용한다.
  상하 제외 영역의 경유까지 막았던 추가 제약은 철회했다.
- 부모의 3가지 설정을 Armor 위젯에 매 프레임 공유한다. 타이머/탈출 상태는 패널별이다.
- 중앙 상단 대체 TargetInfo만 기존 예외를 유지한다. 리드라인/마커 판정은 변경하지 않는다.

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

NativeTick → 루트/자식 UpdateToggleAnimation → 활성 시 UpdateDisplay → UpdateArmorWidgets.
UpdateDisplay는 UpdateScreenBounds → UpdateMarker → UpdateInfoPlacement → UpdateLeader → UpdateInfoReveal 순서다. 비활성 요청 중에는 숨김 블링크 시계만 진행하고 배치를 고정한다.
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

1. InfoPanel 컨테이너의 바운드·크기·표시 공간이 유효한지 확인한다. Canvas/Overlay의 직접 자식이 지원되는 구조다.
2. SafeTop/Bottom을 제외 비율로 계산한다. 갭은 물리 화면 px를 Geometry.Scale로 나누어 적용한다.
   몬스터/등록 Actor=InfoGap(Monster Bounds Gap), 플레이어=PlayerBoundsGap,
   등록 Widget/상위 정보 패널=WidgetGap이다. 세 값 모두 음수는 0으로 제한한다.
3. InfoPositionRatio * HUDSize로 기존 위치를 복원한다. 같은 방향의 기존 수평 위치를 후보에 재사용한다.
4. 수평 간격이 Limit = Max(InfoFollowDistance, InfoGap) / Scale보다 크면 초과분만 보간한다.
   signed TowardTarget은 패널과 몬스터 사각형의 수평 분리 거리다.
   Excess = Sign(TowardTarget) * (Abs(TowardTarget) - Limit), Goal = Current + (Excess, 0).
5. 전체 정보 후보는 우상단, 좌상단 순서다. TopY=Monster.Min.Y-Gap-PanelHeight.
   우/좌 후보는 안전 영역 안에 패널 전체가 들어가야 한다. 실패하면 일반 표시 영역에서 추가 탐색한다.
   X 후보=현재/우측/좌측/화면 양끝/모든 장애물 좌우 경계, Y 후보=TopY/현재/안전 영역 양끝/
   모든 장애물 상하 경계다. 조합을 안전 영역에 Clamp하고 전체 회피 영역을 검사한다.
   유효 후보 중 (현재 X,TopY)에 가장 가까운 위치를 선택한다. 일반 후보가 전혀 없을 때만 고정 HUD다.
6. 장갑은 아래 P3의 방향/높이 우선순위로 유효 Goal을 선택한다. 모든 후보에 동일 회피 판정을 적용한다.
7. 직선 swept AABB가 막히면 두 직교 절점과 장애물 경계 모서리를 후보로 검사한다.
   현재→절점→Goal 모두 안전한 경로 중 가장 짧은 절점을 선택한다. 없으면 현재 위치를 유지한다.
   현재 위치가 이미 회피 대상과 접촉한 경우 Goal로 보간 탈출하며 순간 이동하지 않는다.
   유효 후보가 없으면 장갑은 숨기고 전체 정보는 UpdateFallbackInfoPlacement로 전환한다.
   전체 이름·체력의 최초 내용 표시는 아래 패널 시작 연출을 따른다. 장갑 배치는 Hold 이후다.

UpdateFallbackInfoPlacement: 유효 락온 대상/활성 HUD/전체 항목에서만 실행한다.
바운드 무효, 화면 전체 이탈, 패널 크기 부족, 일반 표시 영역의 모든 후보 실패에서 호출한다.
X=Max(0,(HUDWidth-PanelWidth)/2), Y=Min(InfoGap/Scale,Max(0,HUDHeight-PanelHeight)).
동일 지수 보간으로 이동하고 InfoPanel을 표시한다. TopExcludedRatio/회피 영역으로 후보를 거절하지 않는다.
bInfoFallback 동안 UpdateLeader는 선을 숨긴다. 정상 후보가 복구되면 일반 배치로 복귀한다.

수평 초과분은 Goal에만 반영하고 최종 위치 이동은 한 번 보간한다.
Alpha=1-Exp(-Max(0.1,InfoFollowSpeed)*Max(0,DeltaTime)), Position=Lerp(Previous,Goal,Alpha).
0 설정도 즉시 이동하지 않는다. 최초 배치만 위치를 초기화하고 이후 Clamp/미세 거리 스냅을 사용하지 않는다.
기존 위치가 접촉한 상태에서 보간 탈출하는 동안 일시 겹침을 허용한다.
사각형 겹침과 이동 경로 검사는 같은 회피 영역 판정을 사용한다. 경로 검사는 swept panel AABB다.
전체 이름·체력은 락온 유효/HUD 활성 중 공간 문제로 숨기지 않는다. 장갑의 기존 숨김 규칙은 유지한다.
대상 교체는 최초 위치 상태를 초기화한다.
배치 상태는 bHasInfoPosition과 InfoPositionRatio뿐이다. 과거 추적 플래그·후보 인덱스는 사용하지 않는다.

### Designer와 데이터

InfoPanel=UWidget(Canvas/Overlay 직접 자식), 없으면 NativeConstruct에서 WidgetTree의 InfoContent를 사용한다. TargetName=TextBlock, TargetHealth=ProgressBar,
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
P3의 ETerTargetInfoKind(WholeTarget/Armor)로 항목 종류를 구분하고 장갑 위젯별 시계/MID를 사용한다.

MarkerMaterial은 UI/Translucent M_TargetInfoMarker이고 NativeConstruct에서 MID를 생성한다.
SlateBrush가 MID를 참조하고 UPROPERTY가 GC 수명을 유지한다. WBP에는 별도 Image가 필요 없다.
머티리얼 파라미터: Size=물리 픽셀 크기, Thickness=픽셀 두께, MarkerColor, Expansion, Shape, Corner. Thickness는 C++에서 Max(0.1, MarkerThickness)로 전달한다. BP 최소값과 같으며 1px 미만을 허용한다. 리드라인·패널 최초 선·마커 패딩·장갑 클리핑 패딩도 같은 최소값을 사용한다.
SDF로 점/타원/둥근 박스를 보간한다. 바운드 비율을 유지하므로 비정방형 바운드는 타원/직사각형이다.
표식 양쪽 패딩은 Thickness+2px로 머티리얼과 Slate가 동일하게 사용한다.
GetLeaderPoints는 ETerInfoLinePlacement에 따라 연결 가장자리를 선택한다. AboveLine=패널 하단(Y 비율 1), BelowLine=패널 상단(Y 비율 0), 기본 BelowLine. 루트는 TargetWidgetLinePlacement, 자식 Armor는 부모의 ArmorWidgetLinePlacement를 매 프레임 읽는다. 따라서 BP 런타임 설정 변경도 반영된다.
표식 경계→대각선 절점→가로선→모서리 순서다. 기본 45도이며 가로 거리가 부족하면 각도를 높인다.
가로 구간은 Min(24px, 가로 거리의 35%), 대각선 가로 이동은 남은 거리 이하로 제한해 역방향 꺾임을 방지한다.
축소에 따라 시작점은 경계에서 중심으로 이동한다. 선택한 상단/하단의 가까운 연결점으로 시작점·절점을 계산한 뒤 최종 End.X를 같은 높이의 반대편 모서리로 연장한다. 연결점과 최종 끝점은 같은 보간 비율의 반대 방향을 사용해 좌우 전환을 보간한다. 각도 블링크는 최종 End가 아니라 가까운 Connection 기준으로 판단한다. 선은 UI 표시 관계를 나타내므로 메시 위를 지날 수 있다.
연결 X/Y 비율은 `1-exp(-speed*dt)`로 보간한다. 기본 LeaderConnectionInterpSpeed=12이며 Armor 생성 시 공유한다. 최초 연결은 즉시 초기화하고 마커 재시작 시 초기화 상태를 지운다. 보간된 끝점에서 시작점·절점을 재계산하여 마지막 구간의 수평을 유지한다. 최초 패널 선과 확장 pivot도 같은 Y 비율을 사용하여 연결 가장자리에서 위젯 안쪽으로 확장한다.
정보 패널의 캐릭터 회피는 P1과 동일하다. 선 경로의 플레이어 우회는 현재 구현하지 않는다.
GetLeaderPoints가 표시 판정/렌더링에서 동일한 Start/Elbow/End를 계산한다.
매 프레임 패널 중심 X와 몬스터 중심 X로 로컬 LeaderSide(+1 우측/-1 좌측)를 계산한다.
bShouldShow = LeaderSide * (End.X - Start.X) >= 0. 수직(90도)은 표시, 반대편(90도 초과)은 숨김이다.
목표 표시가 바뀌면 LeaderBlinkDuration 동안 Cos(4πt) 펄스 두 번과 알파 보간을 적용한다.
중간 반전은 현재 알파에서 시작한다. Tab 재표시는 알파만 초기화하며 방향은 현재 배치에서 계산한다.
방향 캐시는 사용하지 않는다. 우측에서 시작했더라도 좌측으로 이동하면 대칭 판정한다. 면적/직상단 판정은 사용하지 않는다.
정보 패널과 표식은 유지하고 리드라인만 숨긴다. 배치 불가 시 선은 즉시 숨긴다.
MarkerMaterial 미지정 시 마커만 생략한다. 리드라인은 LeaderMaterial을 독립적으로 검사한다.
생성 스크립트: Tools/TargetInfo/create_marker_material.py. 기존 머티리얼은 덮어쓰지 않는다.

## P3 구현 및 후속 개발 계약

### P3 — 장갑: 구현됨

TerTargetInfoComponent 하나가 전체 적과 ArmorBindings의 모든 항목을 관리한다.
GetArmorWorldBounds(ArmorIndex,Min,Max)는 같은 Actor의 ArmorSocketMesh를 사용한다.
인덱스별 FTerArmorBoundsCache에 메시·소켓 키, 본/버텍스 경로와 오류를 저장한다.
GetArmorBoundsError로 오류를 읽으며 무효 인덱스/소켓은 바운드를 실패 처리한다.
서로 다른 소켓은 소켓→본 매핑, 두 본의 공통 조상까지 연결 경로를 구한다. 양 끝 포함, 별도 가지 제외.
LOD0 섹션 BoneMap/유효 스킨 웨이트로 경로 본에 영향을 받는 버텍스 인덱스를 한 번 캐시한다.
매 표시 프레임 해당 인덱스만 GetSkinnedVertexPosition으로 평가해 월드 AABB를 만들고 소켓 위치/부착 메시를 합산한다.
CPU position/weight 버퍼가 없으면 실패. 전체 메시/Physics Asset 바운드로 몰래 대체하지 않는다.
CPU 스키닝은 Morph/Cloth/WPO/GPU Deformer 최종 변형을 반영하지 않는다. LOD0 CPU 데이터를 유지해야 한다.
동일 소켓은 그 소켓에 부착된 가시 MeshComponent들을 합산하며, 없으면 MinimumBoundsSize 로컬 박스를 변환한다.
메시/소켓 변경은 캐시 키로 감지하며, 프로필 변경은 RebuildBoundsCache를 호출한다.

전체 적 HUD는 ArmorBindings 인덱스를 섞어 ArmorWidgetClass(없으면 현재 WBP)의 인스턴스를 만든다. 모든 위젯은 같은 TargetInfoComponent를 약하게 참조하고 ArmorIndex로 항목을 구분한다. 루트 인덱스는 INDEX_NONE이다.
ParentHUD가 있는 장갑 위젯은 입력을 바인딩하지 않고 자체 NativeTick의 계산을 하지 않는다.
전체 적 NativeTick이 자신의 배치를 먼저 계산한 뒤 장갑을 높이 내림차순/동일 높이 화면 X 오름차순으로 갱신한다.
장갑별 MID·시작 시계·초기 위치는 독립. 축소 시계는 전체 마커에 동기화한다.
루트의 하단 선 대체 색상/공통 두께/시간/Curve/간격 설정을 장갑에 전달한다.
머티리얼은 루트 ArmorMarkerMaterial/ArmorLeaderMaterial을 각각 사용하고 미지정은 전체 적 설정으로 대체한다.
Target/Armor 모두 MarkerColor 파라미터를 코드에서 덮어쓰지 않는다. 각 머티리얼의 기본값 또는 머티리얼 인스턴스 오버라이드를 유지한다. MarkerColor C++ 필드는 저장 호환을 유지하며 리드라인 없는 패널 하단 선의 대체 색상으로만 사용한다.
전체 MarkerMaterial/LeaderMaterial의 필드 이름은 유지하고 BP 표시명은 Target Marker/Leader Material이다.
SetInfoMaterials(TargetMarker,TargetLeader,ArmorMarker,ArmorLeader)가 루트 및 기존 장갑의 MID/Brush를
갱신한다. 자식에서 호출해도 부모로 전달하며 이후 생성 장갑도 부모의 현재 설정을 받는다.
RefreshMaterials는 이전 MID/Brush 리소스를 먼저 비운다. 대상·시계·표시 상태는 재설정하지 않는다.
전체 적 Hold 진입 후 섞은 순서의 Index*ArmorRevealInterval 지연을 적용한다. 배치 순서와 연출 순서는 별개다.
전체 적이 Shrink/Settled이면 장갑 MarkerPhase/MarkerElapsed를 부모 값으로 복사한다.
Shrink Duration/Curve도 부모의 현재 설정을 사용한다. 자식 UpdateMarker의 DeltaTime을 중복 누적하지 않는다.
부모가 아직 Hold이면 장갑만 먼저 Shrink/Settled가 되는 것을 Hold로 제한한다.
부모 Shrink 이후에는 ArmorStartDelay를 무시하여 모든 유효 장갑이 같은 프레임에 점으로 수렴한다.
장갑 ScreenBounds.Center.Y <= 몬스터 Center.Y이면 상단 부품으로 판정한다.
상단 PreferredY=Part.Min.Y-Gap-PanelHeight, 하단 PreferredY=Part.Max.Y+Gap이다.
장갑 ScreenBounds.Center.X와 전체 몬스터 ScreenBounds.Center.X를 비교해 기본 좌우 방향을 선택한다.
초기 X는 몬스터 회피 바운드 왼쪽-패널 너비 또는 오른쪽이다.
장갑 ScreenBounds는 전체 ScreenBounds에서 MarkerPadding=(Max(0.1,Thickness)+2)/Geometry.Scale을
안쪽으로 제외한 영역과 교차시킨다. 교집합이 없으면 무효 처리한다. TargetWorldBounds는 유지한다.
기본 방향에서 원하는 부품 위/아래 조건을 만족하는 높이 후보를 먼저 검사한다.
그 조건을 만족하는 후보가 없을 때만 같은 방향의 다른 높이, 이후 반대 방향으로 검사한다.
높이 후보는 PreferredY/현재Y/안전 영역 경계/장애물 상하 경계이고 PreferredY에 가장 가까운 것을 선택한다.
화면 Clamp 후에도 해당 좌우 방향에 완전히 위치해야 한다.
같은 방향의 기존 수평 위치는 유지하고 기존 초과 거리 보정을 적용한다. 장갑은 전체 적 전용
상단 복귀의 측면 탐색을 사용하지 않는다. 양쪽 후보가 없으면 패널을 숨긴다.
장갑 SafeTop은 화면 SafeTop과 전체 정보 패널 하단+WidgetGap/Scale 중 큰 값이다.
SafeBottom은 화면 안전 경계다. 전체 마커와 부품 배치의 거리에는 몬스터용 InfoGap을 사용한다.
장갑을 몬스터 화면 높이 안쪽으로 제한하던 규칙은 폐기했다. 전체 이름·체력보다 위로 배치하지 않는다.
장갑은 몬스터 전체 ScreenBounds를 회피하며, 공유 플레이어/추가 회피 영역과 상위 정보 패널을 검사한다.
시작 연출/Tab 정책은 루트와 동일하고 대상 교체/해제/Destruct 시 장갑 위젯을 해제·구독 정리한다.
장갑 목록은 ArmorBindings(TArray<FTerTargetArmorBinding>, BP 표시명 Armor List) 단일 배열이다.
항목은 DisplayName, Shields, StartSocket, EndSocket, MinimumBoundsSize다.
Shields는 FTerArmorShieldValue(ArmorType, ShieldValue int)의 배열이다.
ArmorSocketMesh는 공통 Robot 메시 참조이며 미지정이면 TrackedMeshes의 첫 SkeletalMeshComponent를 선택한다.
Armor 컴포넌트 클래스, 자동 생성/등록/파괴, Legacy 참조 배열과 외부 원천 주입은 제거했다.
BeginPlay는 장갑 초기 HP를 보정하며 추가 컴포넌트를 만들지 않는다.
SetArmorList는 데이터 배열을 교체하고 HP를 보정한 후 캐시를 비우고 OnArmorListChanged를 발행한다.
빈 배열은 장갑 전체 제거다. GetArmorList는 현재 데이터 배열의 복사본을 반환한다.
SetArmorShieldValue/SetArmorDisplayName은 인덱스 항목을 변경하고 공통 OnInfoChanged를 발행한다.
잘못된 인덱스는 false이며 전체 적의 이름·HP에는 영향을 주지 않는다.
루트 HUD만 목록 변경 이벤트를 구독한다. 목록 교체는 장갑 구독/위젯을 정리하고 다음 갱신에 재구성한다.
루트와 장갑은 같은 OnInfoChanged를 구독하며 HandleInfoChanged에서 ArmorIndex에 맞는 값을 읽는다.
장갑 세계 바운드도 GetArmorWorldBounds의 같은 인덱스를 사용한다. 전체 바운드는 GetWorldBounds다.
항목 삭제/전체 대상 소멸 시 관련 위젯을 제거한다. 장갑 파괴 표시 연출은 P5다.
### P4 — 이탈과 근평면

안전 영역 경계 보정과 Actor 화면 이탈 판정은 별도다. 부분 이탈 기준은 구현 전 확정한다.
전체 이탈/배치 실패의 이름·체력 중앙 상단 전환은 구현했다. 좌우 방향 화살표는 미구현이다.
동시 이탈은 상하 우선, 복귀는 기존 연출 상태 유지. 카메라 뒤 방향·근평면·DPI/해상도를 검증한다.

### P5 — 생명주기와 러프 락온

장갑 파괴 표시 후 항목 제거. 대상 삭제 자동 정리, 교체·해제·HUD 재등록의 잔여 표시/구독을 검증한다.
러프 대상 선택과 카메라 보간은 별도 책임이다. HUD에 체력 원본이나 전투 로직을 복제하지 않는다.

## 검증 계약

빌드·PIE 데이터·중간 프레임·시각 검증을 구분한다. diff 검사는 빌드/PIE 성공 근거가 아니다.
P3 DLL 빌드와 PIE 장갑 바운드·높이 제한·몬스터/패널 회피·체력·토글·해제 검증을 통과했다.
플레이어/추가 회피 대상의 모든 이동 사례와 최종 시각 품질은 별도 검증이 필요하다.
필수 사례: 최초 배치, 수평 유지/초과분 보정, 반대편 위치 유지, 높이 복귀, 두 캐릭터 접촉,
공간 없음/복구, DPI·해상도 변경, Tab 재표시, 대상 교체·해제, 데이터 변경.
멀티플레이·실제 전투 시스템·Morph/Cloth/WPO/GPU Deformer 반영은 현재 범위 밖이다.

## 추가 회피 목록 계약

- 위젯별 Transient TArray<TWeakObjectPtr<AActor/UWidget>>. BP Register/Unregister 및 Clear 함수 제공.
- 등록은 AddUnique, 삭제된 참조는 UpdateScreenBounds 시작 시 RemoveAll. 숨김은 등록을 유지하고 검사만 제외.
- 기본 몬스터·플레이어 회피는 기존 경로 유지. 추가 Actor 중 같은 대상/플레이어는 중복 검사하지 않음.
- 같은 월드의 등록 Actor에서 가시·등록 메시를 합산. Pawn과 같은 부분 화면 투영을 재사용한다.
- 위젯은 HUD와 같은 Slate 창인지 검사해 제거된 위젯/다른 창을 제외한다. Slate 조상 가시성도 검사한다.
- CachedGeometry 네 모서리 → 절대 좌표 → HUD 로컬 좌표 → 화면 AABB. 회전/스케일을 반영한 보수적 영역이다.
- CachedGeometry는 이전 레이아웃 값일 수 있다. 생성·이동 직후 한 프레임 지연을 허용한다.
- ExtraAvoidanceBounds는 Widget/상위 정보 패널, ExtraActorAvoidanceBounds는 등록 Actor 영역이다.
  매 Tick 각각 재생성하고 해당 갭으로 확장하여 같은 Obstacles 목록에 합친다.
  부모 HUD는 장갑 위젯에 세 갭과 두 추가 영역 목록을 전달한다. 세 갭의 런타임 변경도 전달한다.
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

Tab 시간차: SetTargetInfoEnabled는 요청 값이 바뀔 때만 ToggleElapsed/ToggleDelay를 초기화한다. 루트 지연은 0, 각 Armor는 부모의 ToggleBlinkTimingVariation 범위에서 재추첨한다. NativeTick에서 루트가 모든 자식의 UpdateToggleAnimation을 진행하며 비활성 요청 중에는 배치 갱신을 멈춘다. 켜기는 지연 동안 opacity=0 및 리드라인 시계 정지 후 기존 블링크를 사용한다. 끄기는 현재 opacity에서 LeaderBlinkDuration 동안 두 번 펄스와 감쇠 후 Hidden. 루트는 모든 자식의 전환 완료까지 표시 상태로 Tick을 유지한다. 반대 토글은 이전 타이머를 덮어쓰며 반복 활성 호출은 재시작하지 않는다.

MakeLines 직접 렌더링을 제거하고 LeaderMID + LeaderBrush + MakeBox로 교체했다.
기본 LeaderMaterial은 생성자 FObjectFinder가 `/Game/Ter/UI/TargetInfo/M_TargetInfoLeader`를 지정한다.
BP EditDefaultsOnly로 교체 가능. NativeConstruct에서 위젯별 MID를 생성하며 Transient UPROPERTY가 수명을 유지한다.
UpdateLeader는 경로 세 점의 AABB를 두께+2px로 확장하고 LeaderBounds를 캐시한다.
StartPoint/BendPoint/EndPoint=(HUD 점-LeaderBounds.Min)*Geometry.Scale, Size=Bounds 크기*Scale.
머티리얼은 UV*Size에서 두 선분의 최소 거리 SDF를 구해 1px smoothstep으로 Opacity를 만든다.
각 선분 길이가 0이면 dot 분모를 0.0001 이상으로 제한한다. 색은 MarkerColor, 두께는 Thickness 파라미터다.
NativePaint가 캐시된 영역의 material box를 그린다. 모든 리드라인은 Tint에 LeaderAlpha만 곱하고 머티리얼의 색상/알파를 유지한다.
각도 판정/경로/Tab/커브/블링크 알고리즘은 기존과 동일. 머티리얼 미지정 시 리드라인은 표시하지 않는다.
에셋 생성 스크립트는 Tools/TargetInfo/create_leader_material.py이며 기존 머티리얼은 덮어쓰지 않는다.

## 최초 정보 패널 연출

- EInfoRevealPhase: Waiting → Line → Box → Info → Complete. 위젯별 상태/경과 시간.
- UpdateDisplay 및 장갑 갱신에서 UpdateLeader 다음 UpdateInfoReveal을 호출한다.
- Hold 이후 표시 가능한 패널에서 리드라인 LeaderElapsed가 LeaderBlinkDuration을 채운 후 Line 진입.
- Line(기본 0.08초): 패널은 RenderOpacity=0, NativePaint의 선택한 연결 가장자리 선 너비를 증가시킨다.
  패널이 마커 오른쪽이면 왼쪽부터, 왼쪽이면 오른쪽부터 그린다. 색은 LeaderMID의 MarkerColor(없으면 공통 MarkerColor), 두께는 Thickness다.
- Box(0.08초): InfoPanel 컨테이너를 연결 가장자리 pivot (0, Y 비율) 기준 RenderScale.Y 0→1로 확장한다.
  UPanelWidget의 직접 자식들은 RenderOpacity=0이다. 박스 배경은 WBP가 소유하며 Border 없는 구조에는 배경을 자동 추가하지 않는다.
- Info(0.13초): 박스 크기를 유지하고 InfoPanel이 UPanelWidget이면 직접 자식 전체에 진행률×두 번의 코사인 점멸을 적용한다.
- Complete: 패널 scale/opacity와 내용 opacity=1. 0초 단계는 while로 건너뛰며 시간을 이월한다.
- ResetMarkerAnimation 시 bHasPlayedIntro가 이미 true이면 Complete로 시작하여 Tab/교체 재연출을 생략한다.
- 중앙 상단 대체 HUD는 즉시 Complete. 리드라인 머티리얼이 없거나 각도상 숨겨진 경우에도 기다리지 않는다.
- 레이아웃/회피는 전체 DesiredSize를 유지한다. 연출은 RenderScale/Opacity만 변경한다.
  InfoPanel의 RenderScale/Pivot 및 내용 RenderOpacity는 C++ 연출 소유이며 WBP 동시 애니메이션을 중복 적용하지 않는다.

## BP 메타데이터 분류

Category는 Ter|Target Info|Target, Armor, Widget 아래 책임별 하위 그룹이다. UPROPERTY DisplayName/ToolTip을 명시하며 주요 설정의 툴팁은 한국어다. 메타데이터 정리로 필드/함수명이나 저장값을 변경하지 않는다.

## 장갑 리드라인 방향 및 높이 분리 계약

- `ETerLeaderAngleMode`: ScreenDiagonal / InfoToMarkerDirection. 두 모드의 배치 로직은 동일하다.
- GetArmorLeaderDirection = abs(장갑 ScreenBounds 중심 - 부모 ScreenBounds 중심).
  영벡터는 기존 대각선 (1,1). 방향 기반 각도·보간·이동 중 되꺾임 방지 길이 제한은 유지한다.
- 먼 X/화면 경계 후보, 기준선 대칭 높이 후보, 기울기 적합성 배치 조건은 롤백했다.
- UpdateArmorWidgets의 Panels는 실제 사각형 대신 X=0~HUDWidth, Y=패널 세로 구간이다.
  전체 정보와 먼저 배치한 Armor의 구간을 다음 Armor의 ExtraAvoidanceBounds에 추가한다.
- 각 구간에 기존 WidgetGap을 확장한다. 다른 좌우에 있는 정보 패널도 같은 높이를 쓰지 않는다.
- 등록 외부 Widget/Actor의 회피 영역은 변경하지 않는다. 패널 배치 순서와 기존 숨김 조건도 유지한다.
- 마커·리드라인 자체의 선분 교차 검사는 추가하지 않는다. 가로 리드라인의 높이 분리 목적이다.

## 함수별 책임과 호출 흐름 정리

헤더는 함수/속성을 분리하고 Target/Armor/Widget 책임별로 구분한다. cpp는 생명주기→제어/데이터
→프레임 갱신→바운드→배치→애니메이션→리드라인 순서다. public BP 시그니처·저장 필드는 유지한다.

- UpdateArmorWidgets → 필요 시 CreateArmorWidgets(Target) → 기존 인덱스 정리·정렬·순차 갱신.
  생성 함수로 옮긴 초기 설정과 셔플 순서, bArmorWidgetsCreated 시점은 동일하다.
- UpdateScreenBounds → ProjectWorldBounds → Armor 부모 바운드 클립/공유 또는
  UpdatePlayerScreenBounds + UpdateExtraAvoidanceBounds.
  ProjectWorldBounds는 기존 8코너 투영 루프와 bAllowPartial 정책을 사용한다.
- UpdateInfoPlacement → 기존 장애물/후보 구성 → ShouldWaitForAvoidance → 기존 후보 선택
  → FindInfoMovementWaypoint → 기존 지수 보간 → SetInfoPanelPosition.
- ShouldWaitForAvoidance는 PanelBounds를 받아 개체별 접촉 시간을 갱신한다.
  기존 초기화·지연 만료·연속 탈출 상태를 그대로 처리한다.
- IsPlacementAreaClear는 후보와 이동 영역이 공유하는 AABB 교차 검사다.
  FindInfoMovementWaypoint는 기존 보수적인 sweep AABB와 모서리 경유점 탐색을 사용한다.
- GetArmorWorldBounds → 기존 메시/소켓·캐시 검증 → GetAttachedArmorBounds
  → 단일 소켓의 기존 최소 박스 또는 UpdateSkinnedArmorBounds → Min/Max 반환.
  본 경로/정점 캐시, 부착 소켓 판정, CPU 데이터 요구 조건은 변경하지 않는다.

새 함수는 C++ 내부 구현이며 Blueprint API를 추가하지 않았다. 리팩터링으로 회피 규칙·갭·기본값·
위젯 소유권·머티리얼 또는 에셋을 바꾸지 않는다. Armor Leader Angle Mode의 오래된 툴팁만 현재
계약에 맞춰 수정했다: 현재는 배치 확장이 아닌 선의 각도만 선택한다.

## Armor Shield MVVM 계약

- ETerArmorShieldType: WeakShield / HardShield / SkillShield. 화면 표시 순서는 역순이다.
- FTerTargetArmorBinding::Shields는 타입별 정수 개수. 기본 Skill/Hard/Weak 각 1개.
- Component::SetArmorShieldValue는 유효 인덱스만 갱신한다. 같은 타입 항목을 통합하고 음수를 0으로 보정한다.
- 전체 Component Health/MaxHealth/SetHealth 및 바운드 캐시는 유지한다. 장갑 Health/MaxHealth/SetArmorHealth 제거.
- UTerArmorInfoViewModel: FieldNotify DisplayName, Shields(아이콘 VM 배열).
- UTerArmorShieldViewModel: FieldNotify ArmorType, ShieldColor, bBroken, DissolveAmount.
- 색상은 지정 sRGB RGBA 값을 FLinearColor::FromSRGBColor로 변환한다.
- SetArmorData는 살아 있는 타입별 아이콘 개수와 새 개수를 비교한다. 감소분만 bBroken=true,
  증가분만 새 VM으로 생성하고 Skill→Hard→Weak로 StableSort한다. 반복 동기화는 재파괴하지 않는다.
- AdvanceDissolve는 깨진 VM만 갱신하고 완료된 항목을 제거하여 Shields 변경을 알린다.
- UTerArmorInfoWidget은 기존 TargetInfoWidget을 상속하여 모든 마커·리드라인·배치·토글를 공유한다.
- HandleInfoChanged를 protected virtual로 열고 장갑 View에서 ViewModel 동기화를 수행한다.
- Native FieldNotify delegate로 ArmorName/ShieldRow/아이콘 Image를 구독한다. Construct에서 등록,
  Destruct/배열 재생성에서 해제한다. WBP는 ViewModel 및 아이콘 VM의 FieldNotify 값을 사용할 수 있다.
- NativeTick에서 깨진 VM 연출만 진행한다. 화면에서 숨겨진 위젯의 연출은 재표시 시 이어진다.
- 전용 WBP 또는 빈 C++ View에 Overlay→InfoContent→ArmorName/ShieldRow 구조를 제공한다.
- ShieldMaterial MID는 아이콘별로 생성하며 ShieldTexture/ShieldColor/DissolveAmount를 갱신한다.
  UI 머티리얼 미지정은 페이드, 이미지 미지정은 Hidden. 이미지 제작/머티리얼 제작은 사용자 작업이다.
- ArmorWidgetClass 미지정 시 기존 전체 HUD 복제가 아닌 전용 C++ Armor View를 사용한다.
- Build.cs에 ModelViewViewModel 공개 의존성을 추가했다. 프로젝트 플러그인은 이미 활성화되어 있다.

검증 결과: 전체 TerGameEditor 빌드, Ter.UI.TargetInfo.ArmorShields 테스트, 저장 WBP의
별도 프로세스 재로드·부모/트리/클래스 연결 및 컴파일 확인 통과. 실제 PIE 시각 검증은 미수행.

### BP 쉴드 색상 설정

TerArmorInfoWidget의 타입별 EditDefaultsOnly FLinearColor 3개를 아이콘 생성 시
ShieldViewModel.SetShieldColor에 전달한다. FieldNotify를 통해 이미지 tint와
UI 머티리얼 ShieldColor가 같은 값으로 갱신된다. 기본 sRGB 색상은 유지한다.

## 2026-10-04 — PlayerController C++ 락온 HUD 연결

- ATerPlayerController가 로컬 플레이어에만 WBP_TargetInfoHUD를 생성·소유한다.
- LockOnHUDClass는 EditDefaultsOnly, LockOnHUD 참조는 Transient BlueprintReadOnly다.
- BeginPlay에서 생성/PlayerScreen 등록 후 현재 Pawn의 CombatComponent를 구독한다.
- SetPawn에서 이전 구독을 해제하고 새 Pawn의 락온 상태를 즉시 동기화한다.
- OnLockOnTargetChanged로 대상 Actor의 TargetInfoComponent를 HUD에 전달하고 표시를 갱신한다.
- 대상에 TargetInfoComponent가 없으면 HUD만 숨긴다. 전투 대상 선택 규칙은 변경하지 않는다.
- EndPlay에서 구독 해제/대상 정리/위젯 제거한다. Pawn 종료 이벤트와 순서가 달라도 안전하다.
- 생성 인스턴스의 ToggleInputAction만 null로 지정하여 컨트롤러 락온 입력과 중복 토글을 방지한다.
- BP에서 추가 CreateWidget/Extension 등록으로 같은 HUD를 중복 생성하지 않는다.

### 2026-10-04 — HUD 클래스 수동 지정 및 플레이어 락온 기준

- PlayerController 생성자의 WBP 경로/FClassFinder를 제거했다.
- 컨트롤러 BP Class Defaults의 LockOnHUDClass에 사용할 HUD 클래스를 직접 지정한다.
  지정하지 않으면 생성하지 않는다. GameMode는 해당 컨트롤러 BP를 사용해야 한다.
- 컨트롤러가 만든 HUD는 Tab 입력을 구독하지 않는다. 기존 CombatComponent의
  Ter.Player.Input.LockOn 액션(휠클릭)과 대상 변경 이벤트로 표시·해제를 제어한다.
- HUD 자체 입력 토글 설정은 다른 독립 인스턴스용으로 남아 있으며 WBP 에셋은 변경하지 않는다.

## 2026-10-08 — 3행 정보·시간차 텍스트 구현

### 데이터와 표시 경로

기존 TargetInfoComponent의 DisplayName/Health/MaxHealth/ArmorBindings를 읽는다.
MakeShieldSummary는 모든 장갑의 쉴드 개수를 int64로 합산하며 음수는 0으로 보정한다.
RefreshTargetInfoRows는 이름·체력, S/H/W 합계, 거리(m, 소수점 1자리)를 갱신한다.
플레이어나 대상 Actor가 없으면 거리는 `DISTANCE: -- m`이다.

기존 InfoContent와 이름·HP 바는 유지한다. NativeConstruct에서 MarkerInfoWidgetClass로
UUserWidget을 생성하여 전체 화면 Overlay/Canvas의 직접 자식으로 연결한다.
기본 에셋은 WBP_TargetScanInfo이며 별도 C++ 뷰 클래스는 추가하지 않는다.
GetWidgetFromName으로 MarkerNameText/TargetShieldText/TargetDistanceText를 찾는다.
3행의 글꼴·색·간격·내부 계층은 Designer에서 편집한다. TextBlock을 코드로 생성하거나
스타일을 덮어쓰지 않는다. 초기 글꼴 크기는 WBP에서 9로 설정한다.
MarkerInfoWidgetClass를 비우면 임시 정보는 생성하지 않고 기존 리드라인만 유지한다.
UpdateMarkerInfo는 ScreenBounds.Max.X + MarkerInfoGap(기본 6), ScreenBounds.Min.Y에
배치한다. 리드라인 패널의 회피 배치와 독립적이다. RoundedSquare부터 표시하고,
Shrink 중 투명해지며 Settled에서 숨긴다. 재활성화 시 네모 연출이 생략되는 기존 동작은 유지한다.

### 문자 복원 시계

FTerTargetTextLine은 TextBlock, 최종 FText, 행 순서, 네모 정보 여부를 보관한다.
SetInfoText는 원문만 갱신하고 진행 중 시계를 리셋하지 않는다. 리드라인 텍스트는
UpdateInfoReveal의 Info 단계 이후, 네모 텍스트는 MarkerInfoPanel 표시 이후에
서로 독립된 시계를 진행한다. 행 시작은 Row × TextRowStartInterval,
완료는 시작 + TextRevealDuration이며 이전 행 완료 이벤트와 연결하지 않는다.

각 행에 고정한 RevealSeed로 글자별 복원 시점을 전체 복원 시간의 5~95% 사이에 분산한다.
TextShuffleInterval마다 아직 시점에 도달하지 않은 자리만 무작위 문자로 표시한다.
같은 시드를 다시 사용하므로 복원된 글자는 다시 섞이지 않는다. HUD 재활성화 때 시드를
새로 정하며, HP·거리 등 원문 변경 중에는 유지한다.
FBreakIterator의 글자 경계로 한글·UTF-16 이모지를 분리하고 공백을 보존한다.
완료 후에는 원본 FText를 반환하여 지역화 정보를 유지한다. 0초 복원은 해당 행 시작
시점에 즉시 원문을 표시한다. 빈 문자 목록은 물음표를 사용한다.

장갑 이름은 ViewModel의 직접 SetText 대신 공통 SetInfoText를 사용한다. 부모 HUD가
장갑 위젯을 갱신할 때 같은 복원 설정을 전달하며, 각 장갑은 자기 패널 표시 이후 시작한다.
마커/토글 초기화에서 복원 상태도 초기화한다. 체력 등 자주 바뀌는 정보 이벤트에서는
초기화하지 않는다. Armor List 교체 시 합계 행도 다시 갱신한다.

## ScanInfo 회피 영역

- UpdateMarkerInfo에서 현재 RenderTranslation과 GetDesiredSize로 HUD 로컬 FBox2D를 만든다.
- 표시 중이고 크기가 유효할 때만 ExtraAvoidanceBounds에 추가한다.
- UpdateDisplay는 UpdateMarkerInfo 후 UpdateInfoPlacement를 호출하므로 전체 정보부터 적용된다.
  장갑 위젯은 부모의 ExtraAvoidanceBounds를 복사하여 같은 영역과 WidgetGap을 회피한다.
- UpdateScreenBounds가 매 프레임 목록을 초기화하므로 숨긴 ScanInfo 영역은 남지 않는다.

## 표시 조합 구현 계약

- FTerTargetInfoPresentation은 DisplayMode / LeaderStart / MarkerEnd / AttachedHoldDuration이다.
  부모 HUD는 TargetPresentation / ArmorPresentation을 소유한다. 장갑 자식의 GetPresentation은
  부모 ArmorPresentation을 조회하므로 런타임 설정 복제 지연이 없다.
- IsInfoAttached는 MarkerBox 또는 AttachedThenDetach의 미분리 상태를 판정한다.
  UpdateInfoPlacement에서 실제 마커 확장률에 따른 좌상단 - 패널 높이 위치에 부착한다.
- Hold 이후 AttachmentElapsed가 지정 시간에 도달하면 bInfoDetached를 설정한다.
  기존 위치 초기화를 유지한 채 회피/경유점/지수 보간으로 분리한다.
- 부착 중에는 UpdateLeader 및 리드라인 페인트를 억제하고 정보 내용을 즉시 표시한다.
  문자 복원은 기존 행별 비순차 연출을 유지한다. 화면 밖 대체 HUD는 기존 동작을 따른다.
- KeepBox는 마커 단계 진행을 Hold에서 멈춘다. 재표시도 Hold로 복귀한다.
  부모와 장갑이 모두 ShrinkToDot일 때만 기존 축소 시계를 공유한다.
- SetTargetPresentation은 전체 패널 시작 상태를, SetArmorPresentation은 소유한 장갑들의
  시작 상태를 초기화한다. 단독 Armor 위젯도 Armor setter로 초기화한다.
- 기존 첫 표시 이후 인트로 생략 정책은 유지한다. 명시적 설정 변경은 인트로를 재생한다.

### 모서리 결합 구현

- Square → Hold 진입 시 CornerElapsed를 시작하고, Hold 진입 시 남은 프레임 시간을 보존한다.
- 접근 진행률에는 cubic ease-out을 적용한다. NativePaint에서 Slate 사각형 두 개로 각 ㄱ자를
  그리고, 4방향 점은 주기의 전반부에만 표시한다. 기존 머티리얼은 수정하지 않는다.
- 픽셀 설정을 Geometry.Scale로 나누어 로컬 좌표로 변환하고, 길이는 상자 짧은 변의 절반으로 제한한다.
- 자체 Hold 시간은 MarkerHoldDuration과 CornerDuration 중 큰 값이다. 전체/장갑이 모두 축소하는
  기존 조합에서는 부모의 공유 축소 시계를 유지한다.
- 기존 재표시 정책은 유지한다. 이미 등장한 KeepBox는 완성된 모서리로 표시하고,
  Presentation setter로 재설정한 경우에는 처음부터 재생한다. Duration=0이면 즉시 결합하며 점은 없다.

### 모서리 이동 커브 / 마지막 점등

- CornerMovementCurve(UCurveFloat)를 Presentation에 노출한다. 중간 진행률은 커브 평가 후
  0~1로 제한하며, 시간 양 끝은 0/1로 고정하여 커브의 끝값과 무관하게 정확히 결합한다.
- IsCornerDotVisible은 마지막 반 주기와 결합 후 CornerDotFinishDuration에서 true다.
  이 종료 점등 시간까지 자체 Hold에 포함한다. 이미 등장한 상자의 재표시 시에는 종료 시간까지
  완료한 상태로 초기화하여 점이 다시 켜지지 않는다. 접근 시간 0은 기존처럼 점을 생략한다.

### 이름·체력 배치 경로

- ETerTargetHealthPlacement 및 HealthBarPlacement BP setter를 추가한다. 기본 LeaderLine은 기존 경로다.
- UpdateInfoPlacement의 전체 적 고정 분기는 회피/부착 처리 전에 실행한다. ScreenTopCenter는
  화면 크기와 패널 DesiredSize로 중앙을 계산하고 AboveTarget은 ScreenBounds 상단 중앙을 따른다.
- 여백은 Geometry.Scale로 보정한다. 패널 위치는 화면 안으로 제한한다.
- 고정 모드는 정보 표시를 Complete로 처리하여 없는 리드라인을 기다리지 않고,
  UpdateLeader와 NativePaint의 정보 밑줄을 억제한다. 기존 문자 복원은 유지한다.
- 모드 전환 시 위치 보간 초기화와 부착 대기 상태만 초기화한다. 마커 연출은 다시 시작하지 않는다.

### 부착 정보 테두리 상태 및 렌더링

- UpdateInfoReveal에서 UpdateInfoBorder를 호출하므로 전체/장갑이 같은 경로를 사용한다.
- 실제 부착 상태는 IsInfoAttached && !IsHealthInfoFixed && !bInfoFallback이다.
  숨긴 패널에는 테두리가 없고 상태를 초기화한다. 부착 중 alpha=1, 분리 첫 프레임 elapsed=0,
  이후 alpha=(1-t)*GetBlinkPulse(t)로 기존 두 번의 점멸 파형을 재사용한다.
- NativePaint에서 패널 위치/DesiredSize에 픽셀 여백을 더한 닫힌 사각형을 Slate MakeLines로
  그린다. 색상은 리드라인 색을 따르고 패널 투명도와 HUD tint를 반영한다.
- 타겟/시작 연출 초기화는 테두리 상태도 초기화한다. Presentation setter는 직전 부착 여부를
  보존하여 런타임 표시 조합 변경도 다음 갱신에서 소멸 전환을 판정할 수 있게 한다.

### 부착 보더 정렬 수정

- 부착 내용 위치를 (Corner.X + Padding, Corner.Y - ContentHeight - Padding)로 변경한다.
  PaintInfoBorder의 외곽은 (Corner.X, Corner.Y - ContentHeight - 2*Padding)부터
  (Corner.X + ContentWidth + 2*Padding, Corner.Y)까지다. Corner는 기존 마커 확장 좌상단이다.
- 패딩은 Geometry.Scale로 나눈다. 속성 이름을 유지하고 표시명만 Inner Padding으로 변경했다.
  분리 후 테두리 점멸과 기존 내용 배치는 유지한다.

### Shrink 부착 해제 수정

- IsInfoAttached는 MarkerEnd=ShrinkToDot && MarkerPhase>=Shrink이면 false를 반환한다.
  MarkerBox가 축소 이후까지 무조건 true를 반환하던 것이 중심 부착의 원인이었다.
- IsHealthInfoFixed는 MarkerBox+ShrinkToDot의 Shrink 이전에 false를 반환한다.
  이 조합의 상자 부착이 우선하며, Shrink 이후 선택된 화면 상단/머리 위 분기로 전환한다.
- 배치/리드라인/보더는 기존 공통 판정을 사용하므로 축소 후 부착 경로가 함께 해제된다.

### Corner Scan 구현 계약

- ETerTargetMarkerAnimation(Scale=0, CornerScan=1)과 FTerTargetCornerScanSettings를 추가한다.
  기존 에셋은 Scale 기본값을 유지하며, 새 모드에서는 머티리얼 상자와 기존 모서리 강조를 생략한다.
- ScanElapsed는 유효한 ScreenBounds에서만 진행한다. DotDuration 후 생성하고,
  DotDuration + GrowDuration에서 Hold(아머 시작 게이트)에 진입한다.
- 내부 확장은 GrowDuration*0.95 이하로 제한해 외부 생성 완료 전 도착한다.
  GetScanInnerEndTime = DotDuration + Expand + Blink + Fade. IsScanInfoReady로 표시를 지연한다.
- EraseStart = max(외부 생성 완료, 내부 점 소멸 완료) + HoldDuration.
  각 ㄱ자의 소멸 지연은 EraseStagger * {0, .65, .25, 1}이며,
  사각형 둘레를 시계방향으로 샘플링해 선 조각의 위치/길이를 변경한다.
- 모든 소멸 완료 시 Settled에서 아무 마커도 그리지 않는다. 선 조각은 고정 바운드에서 소멸한다. MarkerExpansion은 리드라인 중앙 수렴에 사용한다.
  Shrink 진입 시 기존 공통 배치 판정을 통해 정보 패널을 선택 목적지로 분리한다.
- 자식 아머는 MarkerAnimation/CornerScan 설정을 복사하되 ScanElapsed는 독립적이다.
  부모와 축소 시계를 공유하지 않으며 부모 소멸 후에도 아직 시작하지 않은 아머의 지연을 유지한다.
- ArmorStartDelay는 생성 순서를 한 번 섞은 뒤 랜덤 간격을 누적한다. 범위 역전/음수는 보정한다.
  활성화 시 아머를 먼저 숨겨 두고 외부 ㄱ자 완료 이후 지연 조건을 통과한 항목만 활성화한다.
- Scale은 기존 최초 연출 정책을 유지한다. Corner Scan은 재활성화 시에도 처음부터 재생한다.

### 독립 커브와 중앙 연결 보정

- GrowthCurve는 외부 생성에만 적용하고 내부 확장은 InnerExpansionCurve로 분리한다.
  미지정 확장/생성은 기존 EaseOut, 나머지 진행은 선형, 점멸은 기존 BlinkInterval을 사용한다.
- EvaluateScanProgress는 시간/결과를 0~1로 제한하고 시간 양 끝에서 정확한 0/1을 반환한다.
  DotOpacityCurve와 InnerBlinkCurve는 불투명도 곡선이므로 끝값을 강제하지 않는다.
- UpdateCornerScan의 MarkerExpansion은 1 - LeaderConvergeCurve(전체 소멸 진행률)이다.
  PaintCornerScan은 ScreenBounds를 직접 사용하므로 선 조각 크기는 바뀌지 않는다.
  기존 GetLeaderPoints가 MarkerExpansion을 사용해 바운드 접점에서 중앙으로 연결점을 옮긴다.
- bShowAttachedBorder=false이면 GetInfoBorderAlpha=0. 내용·배치·패딩 및 분리 시계는 변경하지 않는다.

### WBP별 독립 설정 (이전 부모 복사 계약을 대체)

- CreateArmorWidgets는 ParentHUD / ArmorIndex / 시작 지연만 연결한다.
  기존 Marker/CornerScan/머티리얼/두께/연출/텍스트/배치 기본값 복사는 제거했다.
- UpdateArmorWidgets의 배치/회피 변수 상시 복사, GetPresentation과 GetInfoLinePlacement의
  부모 설정 조회, Scale 부모 축소 시계 공유를 제거했다. 아머는 자기 설정과 시계를 사용한다.
- 부모가 재생을 다시 시작해도 이미 활성화된 아머의 시계는 계속 진행한다.
  아직 비활성인 아머만 부모 Hold 이후의 누적 지연을 기다린다.
- GetArmorLeaderDirection 및 실제 회피 대상 바운드는 화면 배치 협력을 위해 부모 좌표를 사용한다.
  이는 설정값 공유가 아니다. 아머 리드라인 각도 모드는 자신의 ArmorLeaderAngleMode를 사용한다.
- SetMarkerAnimation은 호출한 위젯만 초기화한다. SetArmorPresentation도 호출한 아머에만 적용한다.
- SetWidgetMaterials는 호출한 위젯만 변경한다. 기존 SetInfoMaterials는 BP 호환용 deprecated wrapper로
  남겼으며 부모로 전달하거나 자식 머티리얼을 덮어쓰지 않는다.
- UTerArmorInfoWidget 생성자에서 InfoKind=Armor로 초기화한다. 아머 BP는 Target/HUD 카테고리를
  숨기고 Armor를 표시하며, 타겟 BP는 Armor/Legacy를 숨긴다.

### 마커 연출 메타데이터 노출 조건

- MarkerStageDuration / MarkerHoldDuration / MarkerShrinkDuration / MarkerTransitionCurve /
  MarkerShrinkCurve에 EditCondition=MarkerAnimation == ETerTargetMarkerAnimation::Scale,
  EditConditionHides를 추가했다. CornerScan의 기존 반대 조건과 상호 배타적으로 표시한다.
- 런타임 동작/직렬화된 값/타겟과 아머의 독립 설정은 변경하지 않는다.

- 중첩 Presentation의 기존 모서리 강조 설정은 Scale Corners로 구분하고,
  Scale 선택 시에만 노출한다. Marker End도 Scale에서만 표시한다.
- 중첩 구조체는 외부 enum을 직접 참조할 수 없어 임시 노출 상태를 생성/로드/편집 시 갱신한다.
  저장된 모서리 값과 실제 재생 설정은 보존한다.

### Corner Scan 점의 외곽 확장

- Inner End Ratio로 내부 점의 도착 반경을 조절한다. 기본 1은 기존 테두리 위치를 유지한다.
- 시작/도착 비율은 1 초과를 허용한다. 1.2는 중심 기준 반경의 120%이며, 타겟과 아머가 각각 설정한다.
- 이동 진행률은 기존 Inner Expansion Curve를 적용한다. 블링크/페이드 타이밍은 유지한다.

### 마커 Details 그룹 정리

- Corner Scan: Visual(길이·점 크기·시작/도착 반경), Animation > Inner Square / Outer Square / Dots.
- Animation > Coordination은 아머 시작 간격·리드라인 수렴·스캔 정보 소멸 커브를 모은다.
- Scale: Animation > Shape / Hold / Shrink. Presentation의 Scale도 Visual / Animation > Corners / Dots / Shrink로 구분한다.
- 각 대상의 시간과 커브를 같은 카테고리에서 편집한다. 속성 이름·저장값·노출 조건·동작은 유지한다.

### Appearance 트리 재분류

- Appearance 바로 아래 Marker Animation과 Corner Scan을 두고, Scale 설정도 Appearance > Scale에 둔다.
- Corner Scan은 Inner Dot Appearance / Inner Dot Animation / Corner Appearance / Corner Animation으로 구분한다.
  내부 블링크도 Inner Dot Animation에 포함한다. Leader Converge Curve와 Scan Info Fade Curve는 Corner Scan 직속이다.
- Scale은 Marker Animation으로 변형/유지/축소를 묶고, 기존 Presentation > Scale의 모서리/점 설정도 Appearance와 Animation으로 구분한다.
- 기존 속성 이름, 저장값과 조건부 노출은 유지한다. Dot Size는 내부와 최초 외부 점이 함께 사용하는 값이다.

### 역할별 미사용 속성 숨김

- 타겟 전용 속성은 WholeTarget에서만, 아머 전용 속성은 Armor에서만 Details에 노출한다.
- HUD 입력/전체 표시/자식 클래스는 타겟에서만 표시한다. 스캔 정보 간격도 타겟 전용으로 분류한다.
- 중첩 Corner Scan의 Armor Interval은 아머에서만, Scan Info Fade Curve는 타겟에서만 표시한다.
- Armor Reveal Interval은 Scale 아머에서만 표시한다. Corner Scan 아머는 자체 Armor Interval을 사용한다.
- 속성이나 저장값은 삭제하지 않는다. 기존 HideCategories 외에 역할 조건과 중첩 필터를 적용한다.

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

MarkerAnimation과 Scale 전용 enum/property/state/render path를 제거했다. SetCornerScanSettings(Settings)가 호출한 위젯의 설정과 시계만 갱신한다. UpdateMarker는 UpdateCornerScan만 호출하고 NativePaint는 PaintCornerScan만 그린다. MarkerMaterial은 코너 색상 참조에 계속 사용한다. ArmorInterval은 CornerScan 설정만 사용한다. Corner Scan 값은 기존 직렬화 이름을 유지하여 WBP 설정을 보존한다.


## 2026-10-09 — 고정 체력 패널 이동 보간

이름·체력 패널은 적 머리 위/화면 중앙 상단 배치에서도 현재 위치부터 보간한다. SetHealthBarPlacement는 기존 위치를 초기화하지 않는다. Appearance > Layout > Movement Interpolation Speed를 공통으로 사용하며, 머리 위 배치는 적 이동도 부드럽게 추적한다. 최초 위치가 없을 때만 즉시 초기 배치한다. 프레임 시간 0은 현재 위치를 유지한다. TerGameEditor 빌드 성공. Ter.UI.TargetInfo 자동화 테스트 3개 통과. PIE 시각 검증은 미실행.

## 2026-10-09 — 아머 합류 구현

ETerArmorInfoEndMode 기본값은 StayOnLeader이다. DockBelowHealth만 UpdateArmorDocking을 통해 표시 완료/리드라인 완료 후 대기 시간을 누적한다. 자식 아머는 Leader → Moving → Docked 상태를 사용한다. 원래 자식·VerticalBoxSlot을 보관하고, 같은 ArmorName/ShieldRow를 HorizontalBox에 배치한다. 합류 순서를 부모가 할당하여 이미 합류한 행의 순서가 바뀌지 않는다.

이동은 시작 화면 비율에서 부모의 실제 체력 패널 위치+높이+행 간격으로 보간한다. 합류 후 매 프레임 목적지를 갱신해 체력 패널을 따라간다. Moving 동안 리드라인 알파를 줄이고 Docked에서는 마커와 리드라인을 그리지 않는다. 위젯 소유권/MVVM 구독은 유지한다. 부모는 실제 행 높이 합만큼 별도 커브로 상승한다. ResetMarkerAnimation은 합류 상태와 Designer 배치를 복원한다.

## 2026-10-09 — 정리 및 계산량 축소

UpdateMarker에서 Corner Scan을 직접 갱신하도록 합쳐 미사용 Geometry 파라미터와 UpdateCornerScan 중간 함수를 제거했다. 소멸 경과 시간은 ScanElapsed에서 계산하는 지역 값으로 바꿔 MarkerElapsed 멤버를 제거했다. 상태를 읽지 않는 FindInfoMovementWaypoint는 static으로 명시한다.

RefreshTargetInfoRows는 정보 이벤트에서 이름/HP/쉴드를 포맷한다. 매 프레임 UpdateTextReveal에서는 표시 중인 스캔 패널의 거리만 RefreshTargetDistanceText로 갱신한다. 아머 생성에서 공통 클래스 선택을 반복문 밖으로 옮기고 인덱스 배열 용량을 확보한다. 문자 팔레트 중복 계산을 제거하고 복원 문자열 용량을 미리 확보한다. 완료 쉴드는 RemoveAll의 안정적 배열 압축으로 한 번에 제거하며 목록 변경 통지는 한 번 유지한다. BP 서명/에셋/배치 로직은 변경하지 않는다.

## 2026-10-09 — 완료 점멸 처리

UpdateTextReveal에서 줄별 Age - TextRevealDuration을 기준으로 0~1 진행률을 계산하고 한 주기 코사인 알파를 생성/소멸 알파에 곱한다. 별도 상태/타이머 없이 기존 줄별 지연과 시계를 사용한다. 원문이 복원된 상태에서 점멸하며 종료 후 알파는 1이다. 타겟 교체의 스캔 정보 유지 시간에는 완료 점멸 시간을 더한다.

2026-10-09 정정: 복호화 완료 연출은 단일 점멸 대신 기존 GetBlinkPulse의 두 번 연속 점멸을 사용한다. Text Complete Blink Duration은 두 번 점멸의 전체 길이이며, 기본 0.16초를 유지한다. 줄별 완료 시점과 원문 유지 동작은 동일하다.

## 2026-10-09 — 글자별 Slate 페인트

SplitTextCharacters는 ICU 글자 경계로 한글 조합과 UTF-16 이모지를 분리한다. UpdateGlyphBlink는 기존 행 시드와 같은 복원 임계값을 사용하여 글자별 알파를 계산하고, 복원 시점에는 셔플 간격을 기다리지 않고 원문을 반영한다. 미복원 문자는 마지막 셔플 내용을 유지한다. 줄별 완료 알파는 제거한다.

일부 글자 알파가 1 미만인 동안 기존 TextBlock의 실제 페인트만 억제한다. 같은 TextBlock의 배치 좌표와 스타일로 FSlateTextLayout/FSlateTextRun을 그려 글자별 알파를 적용한다. 레이아웃과 폰트 렌더링은 Slate에 맡긴다. 부모 가시성/알파와 행 생성·소멸 알파도 반영한다. 전부 완료되거나 완료 점멸 시간 0이면 원래 TextBlock 그리기로 복귀한다. ResetTextReveal은 글자 페인트 상태도 비운다.

## 2026-10-10 — 복호화 시간 선택

기존 TextRevealDuration의 직렬화 이름은 유지하고 BP 표시명만 Lock On Text Reveal Duration으로 변경한다. TargetChangeTextRevealDuration을 추가하고 GetTextRevealDuration에서 bTargetChangeAnimation으로 선택·음수 클램프한다. 문자 복원, 갱신 중 원문 판정, 글자별 완료 점멸 시작 시점, 타겟 변경 스캔 정보 유지 시간 모두 동일한 선택 함수를 사용한다. 아머 자식은 기존 타겟 변경 상태 전달을 사용하며 부모의 시간 값을 복사하지 않는다.

## 2026-10-10 — 아머 Designer 패널 교체

ArmorWidgetClass 직렬화 이름을 보존하고 세로 표시명만 변경. HorizontalArmorWidgetClass를 자식 HUD에 연결한다. SetDesignedLayout은 화면에 추가하지 않은 가로 BP의 InfoContent를 기존 Overlay에 삽입하며 원래 패널을 보관한다. 이름·쉴드 바인딩을 활성 패널로 변경하고 TextLines의 시드·시간을 유지한다. ViewModel, 타겟, 이동/리드라인 상태는 기존 HUD에 남기며 Hor의 쉴드 이미지·머티리얼·색·크기를 사용한다. 재표시 시 Ver 패널 복원. Hor 미지정 시 기존 SetCompactLayout 사용.

GetTextRevealDuration(bScanInfo)은 상황 및 텍스트 종류별 네 가지 시간을 선택한다. 스캔 유지·복원·글자 점멸 판정에서 스캔 전용 시간을 사용한다.

## 2026-10-10 — 생성 알파를 글자별로 적용

UpdateTextReveal의 PaintAlpha는 행 시작 여부와 기존 소멸 알파만 반영한다. UpdateGlyphBlink에서 RevealSeed xor 0x45A1의 별도 고정 난수열로 글자별 생성 지연을 계산하고 생성 점멸 알파와 완료 점멸 알파를 곱한다. 기존 복원 난수열은 유지하며 한글/이모지 경계도 동일하다. 생성/완료 효과 종료 후 원래 TextBlock 페인트로 복귀한다. 타겟 변경의 스캔 정보 유지 시간에는 마지막 생성 지연도 포함한다.

## 2026-10-10 — HP 생성 알파

NativeConstruct에서 선택적 TargetHealthPanel, 이름이 WBP_TargetHPInfoWidget인 자식, 기존 TargetHealth 순으로 연결한다. ResetTextReveal은 해당 컨테이너를 숨긴다. UpdateTextReveal에서 bInfoReady 및 TextRevealElapsed 기반의 GetBlinkPulse를 적용한다. 기존 패널 생성 단계 뒤에 적용하여 고정/부착 배치에서도 두 번 점멸을 유지한다. HP 갱신 및 배치 함수에서는 시계를 초기화하지 않는다.

## 2026-10-10 — 미복원 글자 알파

UpdateGlyphBlink에서 bRestored 판정에 따라 각 글자 알파에 1.0 또는 0.7을 곱한다. 블링크가 비활성화되어도 복호화 중에는 글자별 Slate 페인트를 유지하고 종료 후 원래 TextBlock으로 복귀한다. 기존 복원 난수열·타이밍·HP 생성 블링크는 유지한다.

## 2026-10-10 — 순위별 복원 시간

GetGlyphRestoreProgress는 비공백 글자 위치를 시드 기반 Fisher-Yates로 섞은 뒤 rank/(count-1)의 제곱근을 0.5~1.0으로 매핑한다. MakeScrambledText와 UpdateGlyphBlink가 같은 시간 배열을 사용해 원문 표시·100% 알파·완료 점멸의 판정을 일치시킨다. 생성 지연 난수열은 변경하지 않는다. 50% 전 미복원, 50% 첫 복원, 종료 전 밀도 증가, 원문 유지 회귀 검증 추가.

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

## 2026-10-10 — HUD Surface 구현 계약

- UTerHUDSurfaceWidget.SetHUDContent: WidgetTree 루트 URetainerBox에 원래 UUserWidget을 연결. Texture 파라미터, Phase=0/PhaseCount=1. 별도 복제 상태 머신을 만들지 않는다.
- UTerTargetInfoWidget.AddHUDToPlayerScreen: Surface를 생성하고 내용 연결 후 호스트 소유 참조를 보관한다. SetContent가 호출하는 RemoveFromParent와 재귀하지 않도록 연결 순서를 지킨다. RemoveFromParent는 호스트 참조를 먼저 비운 뒤 화면·내용을 제거한다.
- PlayerController의 락온 HUD 및 CreateArmorWidgets 경로가 AddHUDToPlayerScreen을 사용한다. 기존 Layout/InfoContent 부모와 NativePaint는 유지하여 Ver/Hor 교체·좌표 계산·글자별 Paint를 모두 캡처한다.
- M_HUD_Surface: UI/AlphaComposite. TextureObjectParameter(Texture) → Custom. 실제 텍스처 크기로 픽셀 단위 오프셋을 계산한다. RGB 채널별 샘플과 최대 알파로 앞면을 구성하고, 3×3 가중 블러의 premultiplied 색·알파를 뒤에 합성한다. 샘플 경계 밖의 블러는 0으로 처리한다.
- 앞면 + 뒷면 × (1 - 앞면 알파)로 합성한다. RGB/알파를 함께 처리하여 투명 배경이 사각 배경으로 변하지 않게 한다.
- 독립 MI_TargetInfo_Surface_Target/MI_TargetInfo_Surface_Armor. MainHUD는 기존 후면 Retainer의 MI_HUDSurfaceBlur와 새 SharpHUDRetainer의 MI_HUDSurfaceSharp를 사용한다.
- Scripts/Editor/CreateHUDSurfaceMaterial.py는 없는 공통 머티리얼·인스턴스만 생성하며 이미 저장된 자산을 덮어쓰지 않는다.
- 에셋 이동 이후 남아 있던 기본 LeaderMaterial과 ArmorDocking 테스트의 Hor WBP 참조를 현재 경로로 수정했다.
- Retainer는 HUD별 매 프레임 렌더 타겟을 갱신한다. 다수 아머 표시 시 GPU 비용은 별도 프로파일링이 필요하며, 현재 성능 수치를 주장하지 않는다.
- 내용 위젯은 ForceVolatile(true)로 지정한다. Retainer의 무효화 캐시에 초기 숨김 상태가 남아 이름·HP가 빠지는 현상을 PIE에서 재현했고, 이 설정으로 앞면·블러·색수차를 켠 상태에서도 표시되는 것을 확인했다.

## 2026-10-10 — BP가 소유하는 HUD Surface

UTerHUDSurfaceWidget은 HUDRetainer(RetainerBox), HUDContent(NamedSlot)를 BindWidget으로 연결한다. C++에서 트리를 생성하지 않는다. SetHUDContent는 UE의 SetContentForSlot을 사용하므로 Designer 배치와 같은 NamedSlotBinding 경로를 사용한다. NativePreConstruct/BlueprintSetter에서 효과 설정을 각 Retainer의 MID에 적용하며 같은 머티리얼이면 기존 MID를 재사용한다. FTerHUDSurfaceSettings는 BlueprintType이며 블러 반경·불투명도·오프셋·색수차를 제공한다.

FindHUDContent는 직접 배치한 내용 위젯 또는 공통 효과 위젯이 포함된 외부 HUD WBP의 내용을 반환한다. PlayerController와 아머 생성은 외부 UUserWidget을 생성하고 원래 UTerTargetInfoWidget 내용에 기존 게임 로직을 연결한다. 외부 루트는 별도 참조로 수명을 유지하고 RemoveFromParent 때 함께 제거한다. 기존 직접 내용 WBP 설정도 지원하되 자동 효과는 적용하지 않는다. 효과·레이아웃 선택은 BP 자산이 담당한다.

MainHUD/WBP_PlayerStateHUD와 WBP_PlayerChargingHUD도 WBP_HUDSurface를 직접 배치하고 기존 내용 WBP를 NamedSlot에 연결한다. B_HUDTestExperience의 ActivateHUDTestUI.ExtensionDataAssets에 기존 DA_HUDTestExtensions를 명시적으로 등록한다. 이 목록이 비어 있고 전역 확장 목록도 없으면 HUDScreen만 생성되고 PlayerState/Charging은 생성되지 않는다. Experience 종료 시 기존 TerUI 등록 해제 경로를 사용하며 별도 AddToViewport 경로를 만들지 않는다.

SetBlur와 SetChromaticAberration은 BlueprintCallable로 제공하고 SetEffectSettings의 값 검증·MID 적용 경로를 공유한다. 외부 Overlay의 HUDSurface 슬롯 및 공통 Overlay의 Retainer 슬롯을 Fill로 두어 전체 화면 좌표로 그리는 NativePaint 콘텐츠가 작은 DesiredSize로 잘리지 않게 한다.

## 2026-10-10 — HUD Surface AA 구현

FTerHUDSurfaceSettings에 bAntiAliasingEnabled=true, AntiAliasingStrength=0.5를 추가한다. SetAntiAliasing은 기존 SetEffectSettings를 공유하며 강도를 0~1로 제한한다. ApplyEffectSettings는 비활성 시 MID의 AntiAliasingStrength를 0으로 전달한다.

Scripts/Editor/HUDSurface.hlsl은 M_HUD_Surface Custom 노드에 삽입되는 소스다. premultiplied RGB/알파 블러·색수차를 Composite로 합성한 뒤 FXAA를 수행한다. 대각 4샘플의 luminance + alpha로 방향을 구하고, 저대비 영역을 우회한다. 방향 샘플 A/B 중 이웃 범위를 벗어나지 않는 결과를 선택해 강도만큼 혼합한다. 강도 0에서는 중심 합성만 수행한다. AA는 샘플 수를 늘리므로 다수 아머 표시 성능은 별도 프로파일링이 필요하다.

CreateHUDSurfaceMaterial.py는 기존 파라미터와 인스턴스 오버라이드를 유지하며 공통 Custom 코드 및 AA 입력을 갱신한다. MaterialExpressionCustom 1개임을 확인한 뒤 AA Scalar를 중복 생성하지 않는다. 백업 M_HUDSurface는 Saved/Backups/HUDSurfaceAA에 보관한다.

## 2026-10-10 — AA Border 머티리얼 계약

Scripts/Editor/CreateUIBorderAAMaterial.py는 없는 M_UIBorderAA와 MI_UIBorderAA만 생성한다. UI/Translucent 머티리얼에 UV 도함수로 측정한 캡처 픽셀 크기와 사각형 signed distance를 사용한다. fwidth(distance)로 AA 폭을 계산해 Outer/Inner coverage를 구하고 테두리/채움 RGBA를 합성한다. 최종 RGB는 straight color로 반환한다. 투명 여백은 max(InsetPixels, AAWidth × 1.5)이다. ThicknessPixels=0이면 테두리를 제거하고 FillColor만 남는다. 별도 렌더 타깃이나 전체 화면 샘플링을 추가하지 않는다.

AA Border 축소 보정: Inset은 float2 min(max(InsetPixels, AAWidth × 1.5), Size × 0.125)로 변경한다. Width는 max(fwidth(Distance), 1) × Feather로 계산해 도함수가 작아지는 축소/퇴화 영역의 보정 폭이 0에 수렴하지 않도록 한다. 기존 고정 여백 수식은 이 변경으로 대체된다.

AA Border coverage 변경: 이전 signed distance/SmoothStep 구현을 대체한다. pixel footprint와 outer/inner rectangle의 축별 교집합 길이를 적분하여 coverage를 계산한다. 축별 coverage 곱으로 outer/inner 알파를 구한다. 회전된 픽셀 footprint를 축별 박스로 근사하므로 회전된 사각형과 픽셀의 정확한 다각형 교집합 계산은 아니다. 형태/AA 폭을 분리하고 얇은 선의 면적 기여를 보존한다. 추가 텍스처 샘플이나 렌더 타깃은 없다.

## 2026-10-10 — LockOn entry history

UTerLockOnComponent.CompletedLockOnTargets는 TSet<TWeakObjectPtr<AActor>>이며 오너별 완료 인스턴스만 보관한다. 대상 선택 시 무효 weak key를 정리한다. CompleteLockOnEntry는 현재 대상·유효성·중복을 검사하고 기록 후 OnLockOnCompleted를 통보한다. 재선택한 완료 대상도 OnLockOnTargetChanged 이후 OnLockOnCompleted를 통보한다.

PlayerController.HandleLockOnTargetChanged는 HUD 대상/가시성을 갱신한 뒤 오너 기록에 따라 PlayLockOnAnimation 또는 PlayTargetChangeAnimation을 명시적으로 호출한다. 미완료 대상 교체에도 전체 연출을 다시 시작한다. HUD ResetMarkerAnimation은 전체 타겟에만 완료 대기를 설정하고, PlayTargetChangeAnimation은 이를 해제한다. UpdateMarker에서 ScanElapsed >= GetScanEraseStartTime이면 완료 대기를 먼저 해제하고 OnLockOnEntryFinished(TargetActor)를 통보한다. Controller가 이를 오너 CompleteLockOnEntry로 전달한다. 프레임이 Shrink를 건너뛰어도 완료 판정은 누락되지 않는다. 아머/숨긴 HUD는 완료를 통보하지 않는다.

IsLockedOn의 기존 카메라/입력 선택 의미는 유지한다. 완료가 필요한 게임 로직은 IsLockOnComplete 또는 OnLockOnCompleted를 사용한다. 기록은 비복제·비저장 로컬 오너 상태이며 HUD 없는 서버의 완료 동기화는 이 작업 범위에 포함하지 않는다.

## 2026-10-11 — Deferred lock-on hide

Controller의 null/정보 없는 타겟 콜백은 SetLockOnTarget(nullptr) 대신 HideLockOnTarget을 호출한다. 기존 즉시 Clear는 아머 삭제·바운드 초기화·텍스트 초기화로 숨김 연출 내용을 없애던 원인이었다. Hide는 bLockOnEntryPending=false, bClearTargetAfterHide=true를 설정하고 기존 SetTargetInfoEnabled(false)/UpdateToggleAnimation 시간차·공통 GetBlinkPulse를 재사용한다. 비활성 HUD는 표시 갱신을 멈추고 마지막 프레임을 페이드한다. 부모는 모든 아머의 숨김 종료까지 기다린 뒤 ClearLockOnTarget을 실행한다. 새 대상 지정 또는 재활성화는 지연 정리 플래그를 취소한다. 게임플레이 타겟 및 완료 판정은 해제 즉시 종료되고 HUD에만 이전 표시가 잠시 남는다.

## 2026-10-11 — Scan info completion timing

GetScanInfoRevealEndTime은 실제 marker text 행의 최대 GetTextRowDelay에 max(생성시간+글자지연, 복원시간+완료블링크시간)를 더한다. UpdateMarkerInfo는 이 시점과 마커 Shrink 진입을 모두 만족해야 소멸을 시작한다(타겟 교체는 텍스트 시점만 적용). 소멸 대기 중 이미 시작한 marker text는 Settled에서도 표시한다. GetScanInfoRowDisappearDuration은 양수 설정에 max(설정시간, 2*max(0.01,설정주기))를 적용하며, 행 알파와 패널 숨김 시계 모두 같은 보정 시간을 사용한다.

## 2026-10-11 — Shrink duration lower bound

GetScanInfoRowDisappearDuration의 최초 입장 경로는 max(ScanInfoRowDisappearDuration, GetScanEraseDuration(), 2*BlinkInterval)를 사용한다. bTargetChangeAnimation 경로는 박스 시간 하한을 적용하지 않는다. 소멸 알파와 패널 종료는 기존 공통 getter를 사용하므로 같은 시간 하한을 따른다. 실제 사용자 값의 행 소멸 0.26초와 박스 축소 0.88초의 독립 실행이 조기 종료 인상을 만들었다.


## 2026-10-11 — Scan visual row binding and reacquisition

CreateTargetInfoRows에서 스캔 WBP 루트를 재귀 순회해 UImage/UBorder, 원래 색상, 가장 가까운 텍스트 행을 ScanInfoVisuals에 캐시한다. UpdateTextReveal의 행 시계 갱신 후 UpdateScanInfoVisuals에서 GetScanInfoRowAppearAlpha * GetScanInfoRowDisappearAlpha를 원래 색상 알파에 곱한다. UImage::SetColorAndOpacity / UBorder::SetBrushColor만 사용하여 Designer RenderOpacity와 자식 텍스트 opacity를 유지한다. 시드와 행 지연은 현재 TextLines에서 읽어 재락온 초기화에도 일치시킨다.

GetScanInfoRowDisappearDuration에서 bTargetChangeAnimation 예외를 제거한다. 최초·재락온·타겟 교체 모두 같은 양수 시간 하한을 사용한다. 앞 절의 교체 경로 제외 설명을 대체한다.


## 2026-10-11 — Scan visual BP controls

bScanInfoBlinkImages / bScanInfoBlinkBorders: EditAnywhere, BlueprintReadWrite, Scan Info|Visuals. UpdateScanInfoVisuals가 매 갱신 때 값을 읽으며 false이면 캐시된 BaseColor를 그대로 복원한다. bScanInfoMatchMarkerShrinkDuration: Scan Info|Disappear. GetScanInfoRowDisappearDuration에서 GetScanEraseDuration 하한만 조건부 적용한다. 전체/재락온 경로 모두 같은 설정을 따른다. 새 설정은 WholeTarget EditConditionHides로 제한한다.


## 2026-10-11 — Fixed-budget disappearance staggering

GetScanInfoDisappearDuration은 기존 계산을 유지한다. Window=min(Total*clamp(StaggerRatio,0,0.8),max(0,Total-2*BlinkInterval)). 행 점멸 길이는 Total-Window, 지연은 GetScanInfoRowDelay(clamp(Row,0,2),Seed,Window/2.8)이다. 기존 60~140% 시드 변주를 유지하고 최대 지연을 Window 안에 제한해 모든 행이 기존 Total 이전에 종료된다. 소멸 설정 0은 행 알파를 즉시 0으로 만든다. 헤더 BP 메타데이터와 툴팁에 시간 예산 배분 의미를 반영했다.


## 2026-10-11 — Smooth blink edges and terminal fade

실제 WBP_TargetInfoHUD의 C_EaseInOut은 X=0.9에서 약0.9895, 0.99에서 약0.99987, 1에서1이었다. 커브 종료값보다 GetScanInfoRowDisappearAlpha의 이진 점멸 게이트가 밝기 불연속을 만드는 코드 경로를 확인했다. Phase>=0.5는 0으로 유지한다. 켜짐 구간의 시작/끝은 Softness 폭으로 SmoothStep을 적용하고 최초 점등은 밝게 시작한다. 최종 알파는 Pulse * EndAlpha * (1-EvaluateScanProgress). Tail=clamp(EndFadeDuration,0,Duration*0.25), EndAlpha=1-SmoothStep(Duration-Tail,Duration,Age). 원래 Total/Window/Delay 계산과 패널 숨김 시점은 유지한다. 끝까지 밝기를 유지하는 사용자 커브도 종료 직전에0에 접근한다.
# 2026-10-15 — HealthPercent

`UTerTargetInfoViewModel.HealthPercent`는 BlueprintReadOnly/FieldNotify float다.
기존 SetHealth가 Health와 MaxHealth를 안전한 범위로 제한한 뒤 비율을 갱신한다.
체력뿐 아니라 최대 체력 변경도 같은 GAS 콜백 경로를 사용하므로 비율을 재계산한다.
기존 메시지/위젯 레이아웃 변경 없이 ProgressBar Percent에 연결하는 표시 데이터만 추가했다.

## 2026-10-15 — 사용자가 조립한 WBP 기반 레이아웃 전환

목표: TargetInfo/ArmorInfo의 런타임 레이아웃 생성·재부모화·슬롯 덮어쓰기를 제거한다.
MainHUD의 SizeBox/ScaleBox는 이미 BP에 있으므로 변경하지 않는다. 별도 Companion/Scan/Dialogue
시스템은 이번 TargetInfo/MainHUD 변경 범위에 포함하지 않는다.

최종 구조는 ArmorInfoHUDSurface → HUDSurface.HUDContent → ArmorInfoLayout(native ArmorInfo)
→ 사용자가 배치한 Ver/Hor(UserWidget)이다. 사용자의 위젯 계층·자식 순서·크기·패딩을 유지했다.
기존 Ver의 편집 가능한 네이티브 설정은 Layout으로 복사하고 Ver/Hor는 표시 전용으로 전환했다.
자식에도 네이티브 HUD 로직이 남아 중복 Tick/구독하는 구조를 피하기 위한 부모 클래스 변경이다.

`NativeConstruct`는 먼저 BP `InitializeArmorLayouts`를 호출한다. BP는 배치된 두 위젯을
`BindArmorLayouts`에 전달한다. C++은 내부 ArmorName/ShieldEntries를 찾고 첫 세로 패널을 연결한다.
`SetDesignedLayout`은 부모·슬롯을 변경하지 않고 표시 대상, 변환, 복호화 시계·시드를 이어받는다.
`RebuildShieldImages`는 구독을 해제하고 모델 배열을 BP 이벤트에 전달한다. 실제 엔트리 생성과
풀 리셋은 BP가 담당하며 `BindShieldImage`만 데이터·머티리얼·FieldNotify를 연결한다.

TargetInfo의 MarkerInfoPanel은 BindWidgetOptional로 사전 배치한다. CreateTargetInfoRows는
연결만 하며 CreateWidget/AddChild를 사용하지 않는다. SetInfoPanelPosition은 RenderTranslation만
갱신하고 Canvas/Overlay 슬롯은 건드리지 않는다. ArmorWidgetClass로 작성된 HUD 루트를
장갑 개수만큼 인스턴스화하는 코드는 유지하되 bare C++ 위젯 폴백은 제거했다.
HorizontalArmorWidgetClass, MarkerInfoWidgetClass, 네이티브 아이콘 크기·간격 속성 및
HUDSurface.SetHUDContent 래퍼는 제거했다. 효과 위젯의 내용은 BP Designer에서 조립한다.

회귀 테스트는 부모·자식·패딩 유지, 도킹 커브, 체력 패널 공간 확보와 실제 Layout WBP의
바인딩·BP 엔트리 생성·복호화 시드/시각 보존을 검사한다. C++에서 테스트 픽스처를 구성하는
코드는 런타임 레이아웃 정책의 대상이 아니다. 이전 자산과 사용자 정리본은 각각
Saved/Backups/HUDLayoutToBP-20261015, HUDLayoutToBP-UserLayout-20261015에 보관했다.

## 2026-10-15 — HP Manual ViewModel 주입 누락 수정

실제 HP WBP의 MVVMBlueprintView를 검사하여 SourcePath=TerTargetInfoViewModel.HealthPercent,
DestinationPath=ProgressBar_367.Percent, CreationType=Manual을 확인했다. 위젯 분리 후
바깥 TargetInfo의 BindWidgetOptional TargetHealth는 null이며 자식 MVVM에 모델을 넘기는
이벤트도 없었다. 원인은 비율 계산이 아니라 Manual 모델의 주입 누락이다.

기존 OnTargetInfoChanged BP 이벤트에서 HP 자식의 MVVM 생성 setter
SetTerTargetInfoViewModel을 호출한다. 네이티브 ViewModel을 새로 만들거나 Tick으로
Percent를 덮어쓰지 않는다. 값 변경은 기존 GAS → TargetVM FieldNotify → MVVM 바인딩을 따른다.
위젯 계층·레이아웃·스타일과 기존 Percent 바인딩 및 C++ 소스는 변경하지 않았다.
백업: Saved/Backups/TargetHealthBinding-20261015.

## 2026-10-15 — HUD 정리와 바인딩 수명 관리

기존 SetDesignedLayout 래퍼를 SetCompactLayout에 합쳤다. BindArmorLayouts에서 두 패널의
필수 자식을 검증·캐싱하고 전환 시 재검색·세로 캐시 재대입을 제거했다. 캐시는 Transient
UPROPERTY로 보관하며 런타임 레이아웃을 새로 만들지 않는다. 쉴드 모델 배열은 목록 크기로 Reserve한다.
BP 이벤트를 헤더의 관련 기능끼리 모았고 생성 기능이 아닌 CreateTargetInfoRows를
BindTargetInfoRows로 정정했다. 외부 BP API 이름은 유지한다.

NativeDestruct는 모델 구독을 해제했으나 기존 NativeConstruct의 ViewModel 존재 경로는
표시만 갱신하여 구독을 복구하지 않았다. 구독 여부를 기준으로 SetArmorViewModel을 호출하도록
통일하여 재표시 시 복구하고, Super::NativeConstruct가 이미 연결한 모델은 중복 갱신하지 않는다.
ArmorDocking 회귀 테스트에 실제 WBP의 Destruct/Construct 후 이름 변경 수신 검증을 추가했다.
TargetHealth의 직접 연결 경로도 TargetVM.HealthPercent를 사용하여 MVVM 경로와 계산 원천을 맞췄다.

## 2026-10-15 — 네임스페이스 보조 구현 제거

TerPlayerCombatViewModel.cpp의 익명 네임스페이스를 제거하고 GetAttackInputColor와
BurstFadeDuration을 UTerPlayerCombatViewModel의 private static 멤버로 옮겼다.
TerArmorInfoViewModelPrivate의 보조 함수 3개도 UTerArmorInfoViewModel의 private static
함수로 옮겼다. 구현은 cpp 하단에 배치하고 호출·상수·색상·정렬 결과는 유지했다.
공유 GameplayTag 식별자를 선언하는 TerTargetInfoTags는 보조 함수가 아니므로 유지한다.

## 2026-10-15 — 아머 Surface GUID 메타데이터 정합성

HUDInfo를 HUDInfoLayout으로 교체한 뒤 WidgetVariableNameToGuidMap의 이전 HUDInfo 항목이
디스크에 남아 있었다. UE WidgetBlueprintCompiler.cpp의 SeenVariableNames 검사에서
Ensure 후 RemoveCurrent로 정리되지만, 일반 dirty-only 저장만으로 결과가 보존된다고
가정하면 안 된다. 자산 백업 후 재컴파일하고 save_asset(path, False)로 강제 저장했다.
현재 NamedSlot 콘텐츠는 유지했으며 저장본 reload_packages 후 재컴파일로 재발 여부를 검사했다.
백업 위치는 Saved/Backups/ArmorHUDGuid다. C++이나 위젯 계층은 변경하지 않았다.

## 2026-10-20 반복 수집·텍스트·연결선 출력 캐시

### 범위와 결정

TerTargetInfoWidget의 UpdateArmorWidgets, 회피 bounds 수집/투영, UpdateTextReveal, UpdateLeader를 변경한다. BP 레이아웃, 데이터 발행, ViewModel, 셰이더, 월드 시간/정지 정책은 유지한다.

### 수집과 배치

- ArmorWidgets는 CreateArmorWidgets 완료 시 ArmorIndex로 정렬한다. 무작위 ArmorStartDelay 배정은 정렬 전에 끝낸다. RemoveAt은 정렬 순서를 보존한다.
- OrderedArmorScratch/ArmorPanelScratch 및 PlacementObstacleScratch/ImmediateObstacleScratch를 Reset/Reserve하여 반복 프레임의 용량을 재사용한다. 사용하지 않는 아머는 기존 필터와 동일하게 제외하고 Signal Loss 패널을 먼저 예약한다.
- FActorMeshCache는 액터·전체 소유 컴포넌트·메시를 약한 참조로 보관한다. 매번 Actor::GetComponents()의 기존 집합과 개수/멤버십을 비교하고 변경 시에만 메시 캐스팅/배열 수집을 수행한다. 같은 개수의 메시 교체도 잡는다. 검증 자체는 컴포넌트 수에 비례하며 완전히 O(1)로 바뀐 것은 아니다.
- 각 메시의 등록/가시성/OwnerNoSee/HiddenInGame/bounds는 매번 읽어 애니메이션과 동적 메시를 보존한다. Pawn 교체·회피 해제·위젯 파괴 시 불필요한 목록을 제거한다.
- ProjectWorldBounds는 부모 HUD에 위임한다. 프레임/Geometry/플레이어별 화면 변환 컨텍스트와 동일한 FBox/부분 투영 허용 여부의 결과를 공유한다. 매 UpdateDisplay 시작에 무효화하여 같은 프레임의 별도 갱신에 오래된 카메라 결과를 재사용하지 않는다. 카메라나 메시의 움직임 때문에 필요한 프레임별 투영은 유지한다.

### 텍스트 완료

- FTerTargetTextLine의 bFinalTextApplied는 최종 원문 반복 설정을 방지하고 bGlyphAnimationComplete는 끝난 glyph 처리/배열 정리를 중단한다.
- 원문 변경·ResetTextReveal 시 상태를 무효화한다. 행/시계 소유 변경 또는 재생 시간 되감기는 현재 Age를 기준으로 다시 평가한다.
- RenderOpacity는 실제 값이 바뀔 때만 설정한다. glyph 레이아웃이 활성인 동안 TextBlock을 숨기고, 완료 시 PaintAlpha로 복구한다. 완료된 글자라도 Scan Info 행별 소멸 알파는 계속 적용한다.

### 연결선

- FLeaderMaterialOutput은 MID 약한 참조·float 변환된 벡터 4개·두께를 보관한다. 고정 이름은 static FName 배열로 공유한다.
- 최종 로컬 셰이더 입력의 정확한 값만 비교한다. 선 전체의 화면 평행이동은 LeaderBounds/Slate 브러시가 처리하므로 상대 좌표가 같으면 MID 재설정이 없다.
- MID 교체 시 5개 입력을 초기화한다. 비공개 WriteLeaderMaterialParameters 반환값은 실제 setter 호출 수이며 GPU 업로드 횟수가 아니다.

### 검증 범위

TEST.UpdateCaches는 연결선 호출 수/평행이동/새 MID, 텍스트 완료/원문 변경/재시작/소멸, 메시 가시성/현재 bounds/동일 개수 교체를 검사한다. 기존 TargetInfo 테스트를 함께 실행한다. CPU/GPU ms 개선은 프로파일링 전에는 주장하지 않는다.
- 최종 최적화 점검: 메시 캐시는 약한 액터 키 TMap, 투영 캐시는 부분 투영 허용 여부로 분리한 FBox 키 TMap을 사용한다. 대상 수가 늘어날 때 캐시 항목 자체를 반복 선형 검색하지 않는다.

## 2026-10-23 Full Extension 배치 및 아머 표시량

엔진 DynamicEntryBoxBase.cpp의 Overlay 생성 경로는 SpacingPattern이 비어 있으면
EntryHorizontalAlignment/EntryVerticalAlignment를 Left/Top으로 덮어쓴다.
WBP_TerUIHUDScreen의 Full Extension에 영벡터 패턴 한 항목을 넣어 Fill을 보존했다.
PC_Character의 별도 LockOnHUDClass를 해제해 Extension 기반 HUD 하나만 생성한다.
C++ 및 BP 위젯 계층은 변경하지 않았다.

아머 UI는 MaxArmor / ArmorPerCell로 엔트리 수를 계산한다. 10000/75의 134개는
배치 가능 영역보다 큰 패널을 만들었다. UpdateInfoPlacement의 충돌 회피 실패로
InfoPanel이 Hidden이 되고 UpdateLeader의 가시성 조건도 실패했다.
사용자 승인에 따라 WBP_ArmorInfoLayout의 ArmorPerCell만 1000으로 변경했다.
배치 실패 정책, 전투 데이터, 머티리얼, 애니메이션은 변경하지 않았다.

### 아머 아이콘 미표시의 추가 원인

CreateEntry 성공과 FillRatio=1, BaseColor 파랑, 위젯 opacity=1만으로 실제 렌더 성공을 판단하면 안 된다.
실제 Shader 컴파일 로그에서 M_TargetInfo_ShieldTile의 Texture Sample Missing input texture를 확인했다.
기존 T_TileBlock을 해당 Texture Sample 한 곳에 복구했다. 수치 전달, 머티리얼 수식,
기본 체력바 위젯 트리와 바인딩, 칸당 표시량은 변경하지 않았다.

## 2026-10-23 선택 가능한 아머 ProgressBar

ETerArmorGaugeDisplay 및 SetGaugeDisplay가 Icons/ProgressBar를 선택한다. BindArmorLayouts는
아이콘 리스트가 없어도 이름과 두 패널을 연결한다. BP InitializeArmorLayouts에서
BindArmorProgressBars로 Ver/Hor의 컨테이너와 실제 ProgressBar 참조를 명시적으로 전달한다.
레이아웃 컨테이너는 BP 에셋에만 배치하며 C++은 참조/가시성/Percent만 관리한다.

기존 DisplayedArmor 보간을 재사용한다. ProgressBar는 DisplayedArmor/MaxArmor를 clamp하여
활성 레이아웃의 Percent가 달라질 때만 쓴다. MaxArmor 단독 변경 알림도 구독한다.
ProgressBar 모드는 아이콘 엔트리를 생성하지 않으며 모드 전환 때만 기존 엔트리를 비운다.
가로/세로 전환 시 현재 표시량을 보존하고 새 표시 대상에 한 번 적용한다.

검증 도중 발견한 NUL 소스 23개는 별도 승인을 받아 복구했다. 6개 인벤토리 변경 파일은
기존 세션 패치를 재구성했고 나머지는 HEAD를 사용했다. 모든 복구 크기가 기존 크기와 일치한다.
손상 원본/manifest는 Saved/SourceNULRecovery_20261023_155610, 복원 준비본은
Saved/PreparedSourceRecovery에 보존했다. Git index에도 손상본이 있는 것을 확인했지만
요청하지 않은 stage 변경은 하지 않았다. 향후 커밋 전 복구된 작업 트리를 명시적으로 검토해야 한다.

### 최대값 기반 폭 연결

폭 수식과 SizeBox.SetWidthOverride는 두 게이지 BP의 UpdateGaugeWidth에 있다.
C++은 MaxArmor 초기값/변경값을 ApplyArmorGaugeMaximum 이벤트로 전달할 뿐 레이아웃을 쓰지 않는다.
HP는 MaxHealth → UpdateGaugeWidth MVVM 바인딩이다. 네 범위 속성은 게이지 BP에 보관한다.
ScaleBox의 Fill을 BP에서 설정하여 X 폭 변경이 Y 높이를 함께 스케일하지 않게 한다.
아머 상위 컨테이너의 고정 WidthOverride는 해제하며, HeightOverride=20은 유지한다.
WBP_ArmorInfoWidget에 복사되어 있던 HealthPercent 바인딩은 제거했다. 아머는 자체 아머 표시값만 사용한다.

## 2026-10-23 아머 선택 메시지와 합류 시계

LockOnPointDefinition.ArmorEntryId를 LockOnTargetChanged 메시지의 SelectedArmorEntryId에 전달한다.
같은 적의 PointId 변경과 무효화 때도 메시지를 발행한다. HUD는 소유자 필터 후 TargetVM의
FieldNotify SelectedArmorEntryId를 갱신한다. 같은 VM이고 HUD 활성인 메시지는 진입 연출을 재시작하지 않는다.

선택바는 WholeTarget HUD에 BP로 배치된 Image 하나다. 합류 완료 행의 EntryId를 찾아
현재 패널 좌표·높이에 따라 RenderTransform만 변경한다. 최초 유효 선택은 공통
TerUIEffectLibrary.GetToggleBlink(progress,3), 이후 선택 변경은 현재 위치부터 보간한다.
새 컨테이너 생성/재배치는 없다. 선택바에는 게임플레이 객체 조회나 선택 제어가 없다.

기존 합류 정지는 UpdateArmorWidgets에서 화면 투영 실패 항목을 제외하는 조건과
UpdateArmorDocking의 IsVisible/LeaderAlpha/TextReveal 조건에 있었다. 목록 갱신은
투영과 독립적으로 유지하고, 숨겨진 항목은 Hold 시계를 진행한다. 보이는 항목은 기존
리드라인·정보 연출 완료 후 Hold를 유지한다. 한 번도 배치 안 된 항목은 최종 합류 위치를 시작점으로 사용한다.

## 2026-10-23 — 화면 투영·코너스캔 좌표계 (RetainerBox 대응)

ProjectWorldBounds는 절대좌표를 거치지 않는다. 전체 뷰포트 기준 픽셀(bPlayerViewportRelative=false)에
`Geometry.GetLocalSize() / UWidgetLayoutLibrary::GetViewportSize`를 곱해 HUD 로컬로 직접 매핑한다.
전제: 타겟 HUD는 뷰포트 전체를 채운다(Overlay Fill). 화면 분할은 미지원이며 도입 시 플레이어 영역 크기로 교체한다.
기존 GetPlayerScreenWidgetGeometry → LocalToAbsolute → HUD AbsoluteToLocal 경로는 금지한다.
플레이어 지오메트리가 원점·크기 0으로 올 수 있고, HUDSurface RetainerBox 안의 Tick 절대좌표계와 섞이면
PIE 창 위치만큼 렌더박스가 화면 밖으로 밀린다.

TerTargetCornerScanWidget::SetMarkerState는 HUD Tick 지오메트리 → 마커 자신의 GetCachedGeometry(같은 Tick 공간)로
마커 로컬 ScreenBounds를 계산한다. NativePaint는 로컬 값을 그대로 사용하며 Paint 지오메트리로 절대좌표를 변환하지 않는다.

### 선택바 HP 기준 / Signal Loss Fade
- UpdateArmorSelectionIndicator는 부모 GetInfoPanelPosition.X와 선택 행 Y를 합성한다.
- UpdateSignalLoss는 RevealEnd + Hold 이후 FadeDuration으로 알파를 계산한다.
  최종 알파가 바뀔 때만 setter를 호출하고 Fade 완료 시 기존 CollapseSignalLoss를 실행한다.
  월드 delta=0이면 페이드가 멈추며 재생성 시 opacity를 1로 복구한다.

### 코너 도착 이후 내부 점 연출
- FTerTargetCornerScanSettings.GetCornerArrivalTime이 블링크+대기+이동 구간의 단일 기준이다.
- HUD의 이너 도착·종료·Erase 시계와 마커 Paint가 같은 기준을 사용한다. InnerExpandDuration의 GrowDuration 제한 제거.
- 전용 마커는 BuildCornerStroke(성장1) 결과를 시작 배율 영역에 배치하고 중심 회전한다. 길이는 배율로 곱하지 않는다.
- 내부 점은 공통 EvaluateInnerDots/BuildDiamondDots를 사용하며 점멸 구간은 GetToggleBlink(progress,3)로 고정한다.
- BP 위젯 계층·레이아웃은 변경하지 않는다. 기존 다른 화면의 공통 코너스캔 동작은 변경하지 않는다.

### 회전·스케일 분리
- FTerTargetCornerScanSettings.EvaluateCornerTransform은 단일 이동시간으로 각 커브를 별도 평가한다.
- GrowthCurve는 기존 에셋 직렬화를 유지하기 위해 네이티브 이름을 보존하고 Details 이름만 Scale Curve로 표시한다.
- 새 RotationCurve는 독립값이며 기존 두 BP에는 기존 GrowthCurve를 초기 복사해 종전 회전 보간을 보존한다.
- 회전은 최단각 보간을 적용하지 않아 0→360 등의 명시적인 회전 수를 유지한다.

## 2026-10-23 — 코너스캔 중앙 축소 / 아머 합류 순서

- TerTargetCornerScanWidget::PaintCornerScan: 코너 박스 Extent에 Clamp(MarkerExpansion)을 곱한다.
  MarkerExpansion = 1 - LeaderConvergeCurve(소멸 진행률)이며 소멸 전에는 1이다. 선 길이 소멸(Erase)은 그대로 병행한다.
  이전 "선은 고정 바운드에서 소멸" 규칙을 대체한다(사용자 요청, 타겟·아머 공통).
- UpdateMarker: ParentHUD가 있고 DockBelowHealth·Leader 단계이며 ArmorLeaderElapsed < Hold이면
  ScanElapsed를 EraseStart로 고정한다. Hold가 끝나면 시계가 다시 진행되어 Shrink → Settled가 된다.
- UpdateArmorDocking: Hold 누적 조건에서 자기 IsInfoAttached 검사는 제외한다(MarkerBox 모드는 Shrink에서 분리되므로
  포함하면 교착). Hold 이후 보이는 항목은 MarkerPhase == Settled일 때만 Moving으로 전환한다. 숨김 항목은 즉시 전환.
- 테스트: TerTargetArmorDockingTest에 Hold 후 Settled 전까지 Leader 유지, Settled에서 Moving 전환 검증 추가.

### 선택 아머 포커스 상태
- 부모 TargetVM.SelectedArmorEntryId 변화를 LastArmorFocusSelection으로 감지한다. Pending 선택은 Docked까지 기다리고 시작 후 소모한다.
- 아머 Focus None→MovingOut→Visible(3회 점멸+Hold)→None. 복귀는 기존 Dock Moving→Docked를 사용한다.
- Begin/Return은 기존 SetCompactLayout만 호출하며 BP 부모·슬롯을 변경하지 않는다. DockOrder를 보존한다.
- 이동 목표는 기존 UpdateInfoPlacement를 사용하고 별도 위치를 하드코딩하지 않는다. 움직임은 시작 좌표부터 Focus 커브로 보간한다.
- Focus는 최초 생성·복호화·락온 완료 메시지를 재실행하지 않는다. 마커는 완성된 코너만, 리드라인과 같은 GetToggleBlink(progress,3) 알파로 그린다.
- 선택 변경 때만 목록을 검사·취소하며 새 배열이나 타이머를 생성하지 않는다. 월드 delta가0이면 기존 HUD Tick이 갱신을 중단한다.

## 2026-10-23 — 아머 표시 영역이 없으면 즉시 합류
- 리드라인의 투영 실패·화면 이탈·안전 영역 높이 부족·회피 배치 실패는 숨김 연출과 구분한다. 최초 락온 표시와 선택 아머 펼쳐 보기 모두 HP 아래 기존 가로 아머 목록으로 Hold/점멸 대기 없이 합류한다.
- 기존 “비표시 시 Hold 후 합류” 중 실제 배치 실패에 해당하는 동작을 대체한다. 표시 가능한 경우의 복호화 → Hold → 코너 축소 → 합류는 유지한다.
- WBP_ArmorInfoLayout의 기존 Horizontal Layout 및 Target Info → Armor → Docking → Armor Dock Move Duration / Curve를 사용한다. 선택 펼치기 실패 시 기존 행 순서와 현재 위치를 보존해 복귀한다. BP 위젯 계층과 레이아웃은 변경하지 않는다.
- UpdateFallbackInfoPlacement는 아머의 bInfoFallback을 설정한다. UpdateArmorDocking은 이 경우 Hold/축소 대기를 건너뛰고 기존 Hor 합류 경로를 사용하며, UpdateArmorFocus는 펼치기 중 같은 판정에서 ReturnArmorFocus를 호출한다. End Mode가 Stay On Leader여도 배치 실패 시에 한해 기존 합류 경로를 허용한다. UpdateInfoPlacement의 다음 배치 평가에서 실패 상태를 재계산하며 별도 탐색·타이머·캐시를 추가하지 않는다.

## 2026-10-23 — ArmorInfo 현재 / 전체 아머 텍스트
- 대상은 WBP_ArmorInfo_VerWidget Designer의 ArmorInfo Common Text다. 기존 UTerArmorInfoViewModel.CurrentArmor / MaxArmor의 MVVM FieldNotify를 구독하여 현재 / 전체 아머를 표시한다. 게임플레이 객체 직접 참조나 매 프레임 수치 포맷은 추가하지 않는다.
- 아머 이름과 같은 공통 복호화 텍스트 연출의 두 번째 행(Row 1)으로 등록한다. 최초 표시·기존 전체 재생에서 복호화하고, 완료 후 수치 변경은 바로 갱신하며 전체 연출을 다시 시작하지 않는다.
- 글꼴·배치·색상은 WBP_ArmorInfo_VerWidget의 ArmorInfo에서 조정한다. 복호화 길이·문자·행 지연은 WBP_ArmorInfoLayout Class Defaults의 Text Reveal Duration / Text Scramble Characters / Text Row Start Interval 등 기존 텍스트 연출 속성을 사용한다. Hor에는 텍스트를 추가하지 않는다.
- BindArmorLayouts에서 Ver의 ArmorInfo를 한 번 찾아 UPROPERTY로 보관한다. HandleModelChanged는 초기 스냅샷 및 CurrentArmor/MaxArmor 변경에만 FText::Format과 SetInfoText를 호출한다. 기존 이름·게이지 구독과 원문 동일값 방어, 완료된 텍스트 setter 생략 경로를 재사용한다. ViewModel 교체 시 기존 델리게이트 해제·새 모델 주입 경로를 따른다.

## 2026-10-23 — 아머 즉시 합류 판정 완화
- 아머 Ver 패널의 기존 회피 배치를 먼저 찾고, 실패했을 때만 완화 배치를 한 번 더 시도한다. 완화에서도 표시 공간을 확보할 수 없을 때 HP 아래 Hor 목록으로 합류한다. 최초 락온·선택 아머 펼치기 공통 경로다.
- WBP_ArmorInfoLayout Class Defaults → Target Info → Armor → Placement:
  Armor Placement Overlap Tolerance 기본48px: 몬스터·플레이어·다른 패널과의 작은 겹침 허용.
  Armor Placement Edge Tolerance 기본64px: 화면 가장자리의 작은 이탈 허용. 이 단계에서는 일반 상하 제외 영역을 풀고 실제 화면 경계를 사용한다.
- 두 허용치는 독립적이며 각 축의 패널 크기 25%를 상한으로 한다. 패널 전체가 화면 밖으로 빠지거나 장애물과 완전히 겹치는 배치는 허용하지 않는다. 둘 다0이면 기존 엄격한 판정이다.
- 타겟 HP의 화면 상단 고정 기준·일반 배치 설정값·BP 계층은 변경하지 않는다. 여전히 투영할 수 없거나 전체 패널이 화면보다 크면 기존 즉시 합류를 사용한다.
- UpdateInfoPlacement의 ParentHUD 아머 분기에서만 엄격 탐색 실패 후 기존 Obstacles 배열을 허용량만큼 안쪽으로 줄이고 확장 경계로 PushPanelClear를 재시도한다. 원래 배치 성공 시 추가 탐색이나 장애물 변환을 하지 않는다. 기존 스크래치 버퍼를 재사용하며 새로운 Tick·쿼리·캐시를 추가하지 않는다.

## 2026-10-23 — 아머 배치 코드 정리
- 동작과 BP 설정값은 유지한다. 일반 배치 → 완화 배치 → 합류 판정을 bPlacementFound로 정리하고 불필요한 람다·중첩 조건·중복 fallback 대입을 제거했다.
- 허용량 계산을 min(패널 각 축의25%, 설정px / 화면Scale)로 표현해 의미를 직접 드러낸다. 계산은 기존과 같이 일반 배치 실패 시에만 수행하며, 새 배열·캐시·Tick을 추가하지 않는다.
- 기존 WBP_ArmorInfoLayout의 Target Info → Armor → Placement 속성과 즉시 합류/선택 복귀 사용법은 동일하다.
Normal 아머는 부위별 위젯을 만들지 않는다. Target ViewModel이 초기 목록 및 아머 변경 이벤트에서 현재·최대 아머를 각각 합산한다. HUD는 합계 비율을 Normal 게이지에 전달한다. BP의 동일 VerticalBox에서 HP와 Normal 아머 슬롯을 Fill로 배치해 폭을 공유한다.



## 몬스터별 TargetInfo 표시 프로필

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 09:49 KST.

프로필은 소프트 참조 컴포넌트에서 비동기 로딩과 생명주기를 관리한다. TargetInfoWidget이 대상별 소스 및 유효 본 이름을 캐시한다. 전체 마커 경계는 투영한 영역 앵커로 계산하여 기본 바운드에 폴백하고, 체력 앵커는 AboveTarget에 사용한다. Summary는 기존 TotalArmorPercent와 공용 합산 게이지를, PerArmorRow는 기존 장갑 행을 쓴다. 세 연출의 진행률은 같은 스캔 시계에서 독립 지연·지속 시간으로 평가한다. 기존 피처 설정이 기본값이다.


## 기본 TargetInfo DA로 표시 설정 이전

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:11 KST.

83개 기존 편집 항목을 FTerTargetInfoWidgetSettings에 노출했다. 기존 BP 노드와 저장값을 위해 런타임 WBP 속성의 이름과 리플렉션은 유지하고 편집 지정자만 제거했다. 기본 프로필 및 관련 소프트 에셋은 루트 HUD가 비동기 로드한다. 몬스터 프로필의 Override Widget Settings는 기본 프로필이 준비된 경우 표시 설정을 교체하며 입력 및 HUD 전역 설정은 기본 프로필을 사용한다.


## 아머 영역 기준 복구

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:28 KST.

프로필 영역을 쓸 때만 부모의 기존 렌더 바운드를 별도로 투영해 장갑 마커 제한, 회피, 리드라인 방향에 전달한다. 일반 표시 경로는 ScreenBounds를 그대로 사용한다.


## 아머 마커 몸체 제한 옵션

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:38 KST.

기본값 true를 유지하고 옵션 false일 때만 자식의 화면 바운드 절단을 건너뛴다. 기존 부모 회피 정보와 리드라인 기준을 재사용한다.


## 아머 패널의 TargetInfo 회피 기준

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:47 KST.

UpdateInfoPlacement만 부모 ScreenBounds를 사용한다. 부모 영역이 없으면 해당 장갑 ScreenBounds를 사용한다. 아머 마커 절단 및 리드라인 각도 계산은 기존 ArmorReferenceScreenBounds에 남는다.


## TargetInfo DA 카테고리 정리

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 11:26 KST.

TerTargetInfoProfile.h의 Category 메타데이터만 조정했다. 속성 이름, 타입, 기본값 및 런타임 경로를 유지한다.


## 2026-11-26 — TargetInfo 연출 리팩터링 구현 설계

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 12:27 KST.

확정 동작은 01_Requirements_Handoff.ko.md의 같은 날짜 섹션을 기준으로 한다.

- TerTargetInfoProfile에 초기·최종 체력바 배치를 구분하고, 코너·점·아머 타이밍 및 박스 설정을 배치한다. 커브는 기존 소프트 참조와 비동기 의존성 수집 흐름에 연결한다.
- TerTargetInfoWidget에서 코너 완료, 점 완료, 아머별 리드라인 완료·합류를 각각 판정한다. 코너 완료는 이름과 체력바 등장에 쓰고, 코너와 점의 완료를 모두 확인한 뒤 아머를 시작한다. 타겟 연출 종료와 락온 해제를 별개 상태로 유지한다.
- TerTargetCornerScanWidget에서 가로·세로 변을 각각 기준으로 팔 길이를 계산하고, 꼭짓점에서 양쪽 끝을 동시에 그린다. 종료에는 끝점을 꼭짓점으로 접는다. 점의 블링크·이동·페이드에는 독립 진행도를 사용한다.
- 아머 본 화면 좌표는 UTerArmorInfoViewModel::TryGetLeaderWorldLocation을 연결해 구한다. 현재 화면 배치 순서와 최초 락온의 합류 행 순서를 분리한다. 화면 순서는 1.8초마다 갱신하고, 경로 회피 및 즉시 합류는 배치 판정에서 처리한다.
- 아머별 리드라인 완료 시간으로 5초 합류 시점을 결정한다. 마지막 합류 이후 타겟 종료 시간을 계산하고, 아머가 없는 경우에는 타겟 코너와 점의 완료를 기준으로 삼는다. 기존 아머 선택 펼치기, 통합 표시, 락온 완료 전달과의 연결을 검토한다.

구현 위치는 `TerTargetInfoProfile.h/.cpp`의 `FTerTargetInfoScanSequence`와 비동기 커브 수집, `TerTargetInfoWidget.cpp`의 진입·리드라인·합류·종료 시계, `TerTargetCornerScanWidget.cpp`의 코너/점 페인트, `TerTargetInfoArmorLayout.cpp`의 아머 본 투영과 경로 검사다. 프로필이 할당된 대상에서 새 연출을 사용한다. 기존 CornerScan/Dots 프로필 필드는 직렬화용으로 유지하며 새 DA에서는 Scan Sequence를 사용한다.

아머 시작 지연과 합류 행 순위는 최초 투영 순서에서 저장한다. 화면 순서를 다시 정렬해도 저장한 합류 순위는 유지한다. 리드라인은 아머 본부터 표시하고 타겟 박스 통과를 허용한다. 후보 경로는 플레이어와 앞서 배치한 아머 경로를 피한다. 타겟 박스 회피는 아머 정보 위젯 배치에 적용한다. 배치 실패 시 즉시 합류한다.

타겟 진입 완료 메시지는 코너와 점의 등장 연출이 끝난 시점에 보낸다. 첫 도킹 여부를 위젯별로 기록해서 선택 아머가 임시로 다시 펼쳐져도 타겟 종료 조건이 되돌아가지 않는다. 종료 시에는 코너만 접고 락온 UI와 합류한 아머 정보는 유지한다.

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

Default Profile이 로드되면 앵커·표시·스캔·타겟 리드라인·타겟 스타일·아머 스타일의 기준이 된다. 몬스터 프로필은 선택한 그룹만 교체한다. 기본 DA의 스타일 및 시퀀스 참조는 전부 비동기 로드 목록에 포함하고, 개별 DA는 적용할 스타일과 연출의 참조만 포함한다. 기본 DA 미지정 레거시 경로에서는 개별 DA의 스캔과 타겟 리드라인 커브를 계속 로드한다. 기존 직렬화 이름은 보존했다. CanEditChange는 기본 DA의 Override 체크를 잠그고, 개별 DA에서는 비활성 그룹의 속성을 잠근다.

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

그룹별 오버라이드와 CanEditChange 제약을 제거했다. GetTargetProfile은 부모 HUD 또는 자신의 활성 DA를 반환하고, RefreshTargetProfile은 준비된 몬스터 DA를 우선 선택한다. 보스 체력 패널도 동일한 우선순위다. CollectAssetPaths는 선택 그룹과 무관하게 스캔 커브를 수집하며, 타겟 리드라인의 Use Custom Timing은 연출 모드로 유지한다.

## DA 편집 카테고리

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:13 KST.

ScanSequence에 ShowOnlyInnerProperties를 사용해 Details에서 구조체 필드를 펼치고 각 필드의 Category를 적용한다. 연출은 Animation 하위에, 영역과 배치 설정은 기능별 카테고리에 둔다. 기존 UPROPERTY 이름, 타입, 기본값 및 직렬화 구조는 유지한다.

## 아머 배치 설정 통합

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:20 KST.

PostLoad에서 기존 ShieldMode를 읽는다. 기존 ArmorPlacement가 Inherit일 때만 Summary를 Combined, PerArmorRow를 LeaderLine으로 이관한다. Inherit는 에디터에서 Auto로 표시하고 일반 적만 통합하는 기존 규칙을 적용한다.

## 타겟 리드라인 타이밍

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:21 KST.

LeaderLine 프로필 항목, 전용 커브 로드, 타겟 리드라인의 별도 시간 평가를 제거했다. 프로필 없이 실행하는 기존 스캔의 리드라인 시작 조건을 유지했다.

## 텍스트 복호화 시간 편집

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:38 KST.

ScanSequence에 복호화 시간 6개를 추가했다. GetTextRevealDuration은 활성 프로필을 우선 사용한다. 아머는 부모 HUD의 프로필을 참조한다. 프로필 없는 기존 경로는 WBP 값을 사용하며 이전에 추가한 EditDefaultsOnly를 제거했다.

## 통합 아머와 파괴 표시

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:47 KST.

UpdateArmorDocking에서 통합 모드의 원문과 글리프 완료 상태를 대기한다. 통합 바는 모든 아머 항목이 도킹 또는 표시 종료 상태일 때 노출한다. UpdateArmorWidgets의 파괴 분기는 리드라인 소켓 또는 아머 바운드 중심을 투영한 뒤 화면 픽셀 오프셋을 적용한다.

## 통합 아머 도킹 후 남는 텍스트

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 21:05 KST.

UpdateArmorDockPlacement에서 통합 도킹된 패널의 일반 텍스트 렌더 불투명도와 글리프 캐시를 함께 초기화한다. PaintGlyphText는 패널이 숨겨졌을 때 아머 정보 글리프를 그리지 않는다. Signal Loss는 패널이 표시되는 기존 경로를 사용한다.

## Signal Loss 표시 위치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:28 KST.

ScanSequence.SignalLossPlacement 기본값은 BesideBone이다. UpdateArmorWidgets에서 표시 위치를 결정한다. ScreenTopCenter는 상단 체력바를 피하고 여러 표시를 세로로 쌓는다. Disabled는 파괴 안내 시계를 시작하지 않고 해당 부위 위젯을 접는다.

## 아머 배치 및 락온 애니메이션

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:36 KST.

기존 enum 숫자를 유지하고 Inherit 및 LeaderLine 항목을 숨겨 PostLoad에서 이관한다. 기본 배치는 BelowHealth이고 애니메이션은 활성이다. UpdateArmorWidgets는 None일 때 빈 아머 상태를 확정하고, 애니메이션 비활성은 SkipArmorEntryToDock과 즉시 텍스트 적용을 사용한다.

## Below Health 파괴 표시

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:41 KST.

저장된 enum 이름 ScreenTopCenter를 유지하고 표시 이름을 In Below Health Row로 변경했다. BelowHealth 배치의 Docked 행에서만 기존 UpdateSignalLoss 연출을 실행한다.

## 타겟인포 변수 선언 정리

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:43 KST.

Profile의 노출 속성을 영역, 코너, 닷, 아머, 체력, 복호화 순으로 정리했다. 위젯 내부는 수명, 프레임 작업 배열, 리드라인, 도킹, 포커스, 체력 여백으로 분류했다. 기존 속성 이름, 타입, 기본값 및 접근 권한을 보존했다.

## 파괴 연출 중 아머 수치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:45 KST.

UpdateSignalLoss는 ArmorInfo TextBlock을 Hidden으로 설정해 공간을 보존하고 기본 Slate 및 수동 글리프 표시를 막는다. 기존 표시 상태는 복구 시 되돌린다.

## 완료한 대상 재락온

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:19 KST.

기존 FTerLockOnTargetChangedMessage의 완료 플래그를 위젯에 보관한다. 완료 대상은 스캔 정보, 깜빡임, 복호화 및 아머 리드라인 진입을 건너뛰고 기존 즉시 도킹 경로를 사용한다. 비동기 프로필 반영에도 완료 상태를 유지한다.

## 락온 포스트 프로세스

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:33 KST.

락온 변경 메시지가 확정한 대상·아머 ID를 로컬 카메라 modifier에 전달한다. 커스텀 스텐실 두 값으로 보호 메시와 락온 메시를 구분하며, 가시 깊이가 일치하는 픽셀에만 적용한다. 최대 8개 회전 HurtBox를 셰이더에 넘긴다. 인벤토리 효과 중에는 락온 패스를 중단하고, 다른 시스템이 스텐실을 점유하면 나중에 소유권을 확인해 복구한다. 머티리얼은 DefaultGame.ini의 소프트 참조로 비동기 로드한다.

## 최초 락온 쉴드 홀로그램

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:46 KST.

기존 락온 진입 완료 플래그로 최초 대상 전환을 구분하고 유효한 아머의 HurtBox를 중복 제거해 추적한다. Global 아머는 메시 바운드를 사용한다. 8개 초과 시 마지막 셰이더 슬롯에서 초과 박스들을 합친다. 만료 직전 기존 UI 토글 블링크 함수로 홀로그램 강도만 제어한다.

## 락온 화면 효과 라이브러리 이관

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:00 KST.

플레이어 라이브러리의 Persistent PP 요소를 기존 런타임의 전용 LockOnHighlight 채널로 연결했다. 기존 소프트로딩 모디파이어와 별도 설정을 제거했다. 최초 연출은 마지막 부위 도킹의 실제 남은 시간으로 동기화하고 EntryCompleted를 종료 폴백으로 사용한다. 재선택은 아머 포커스 타이밍으로 시작하고 실제 합류 시 종료한다.

## 아머 포커스 코너스캔과 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:03 KST.

코너스캔 가시성은 락온 컴포넌트의 포커스 아머 선택과 남은 시간을 확인하며 합류 중에도 활성 상태를 유지한다. PP 채널은 같은 남은 시간에서 StopBlendTime으로 선형 페이드를 계산해 월드 밝기와 채도를 1, 홀로그램 강도를 0으로 복귀시킨다.

## 락온 월드 보정과 홀로그램 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:08 KST.

락온 채널은 자연 종료와 명시적 Stop에서 동일한 Alpha로 밝기·채도·홀로그램을 갱신한다. 명시적 Stop은 마지막 가시 강도에서 감소시키며 기존 자연 종료 시각을 넘겨 연장하지 않는다. Alpha가 0일 때 마스크를 복구한다.

## 락온 화면 효과 코드 정리

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:10 KST.

LockOnHighlight 채널의 생명주기 함수와 마스크 함수를 분류하고, 대상·스텐실, 기준 머티리얼, 재생 상태를 묶었다. 락온 컴포넌트에서는 동기화 API와 재생 상태를 구분했다.

## 락온 효과 이벤트 종료

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:13 KST.

LockOnComponent TickComponent의 화면 효과 만료 확인을 제거했다. 포커스 합류가 빠지면 단발 타이머로 정리하고 정상 합류·교체·해제에서는 취소한다. 화면 효과 채널은 Start에서 컴포넌트를 약하게 캐시하고 HurtBox가 없는 재생의 박스 파라미터 갱신을 생략한다.

## 아머 포커스 점멸 및 PP 등록 복구

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:19 KST.

코너스캔은 락온 컴포넌트의 시작 시각과 남은 시간으로 진입·퇴장 점멸을 계산한다. DA_Player_ScreenEffect에서 빈 락온 태그 키를 복구하고 저장 당시 및 다음 에디터 시작 때 태그를 해석하도록 DefaultGameplayTags.ini에 등록했다.

## 아머 포커스 유지 시간 DA 설정

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:34 KST.

GetArmorFocusHoldDuration이 활성 타겟인포 DA 값을 반환한다. 포커스 행 종료와 화면 효과 구간 계산에서 함께 사용하며, 코너스캔은 화면 효과 시간에 동기화한다. 프로필이 없는 경우 기존 WBP 값을 사용한다.

## 아머 포커스 유지 시간과 배치 실패

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:39 KST.

UpdateArmorFocus의 배치 실패 즉시 복귀를 제거했다. 배치 실패 시 패널 이동만 생략하고 포커스 진행 시계는 계속 사용한다. 최초 아머 입장 중 배치 실패 처리는 유지한다.

## 락온 포스트 프로세스 합성 순서

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 11:02 KST.

열린 플레이어·보스 화면 효과 DA에서 톤매핑 이후 재생되는 머티리얼의 우선순위를 확인했다. 확인된 전투 효과는 0~20이며, 락온 머티리얼을 30으로 설정하여 뒤에서 합성한다. 스텐실 소유 로직은 기존대로다.

## 락온 중 체력바 위치

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:25 KST.

ScanSequence.LockOnHealthPlacement는 기존 최종 배치 enum을 재사용하며 AboveTarget이 기본이다. GetEffectiveHealthBarPlacement에서 최종 배치 전환 조건에 도달하기 전 사용한다. 보스 전용 경로는 기존 규칙을 적용한다.

## 상시 체력바 표시

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:27 KST.

HUD가 기존 CombatOpponents 라우터와 락온 변경을 사용해 옵트인 대상 VM을 보관한다. 기존 상단 체력 패널과 ViewModel 연동을 재사용한다. 보스 VM을 우선하고 일반 대상은 별도 구독을 이용해 교체·사망·파괴·위젯 종료에서 정리한다.

## 상태별 체력·아머 게이지 폭

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:04 KST.

공통 Gauge WBP의 SizeBox 폭만 갱신하여 기존 배치를 따른다. 활성 DA의 네 Width Range를 체력 스캔 전환, 아머 도킹/재선택, 합산 아머에 적용한다. 상단 체력 패널도 현재 대상과 독립된 상시 표시 여부에 따라 적용한다. 동일 폭의 레이아웃 갱신을 생략한다.

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:20 KST.

UpdateHealthGaugeWidths는 GetEffectiveHealthBarPlacement 결과로 체력 폭을 선택한다. 상시 상단 패널은 최종 폭을 사용한다. 아머 도킹 단계는 개별 아머 폭에만 영향을 준다.
