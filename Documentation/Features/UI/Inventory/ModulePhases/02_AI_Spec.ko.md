# 인벤토리 모듈 페이즈 — AI 상세 기획

## 확정 요구

- 캐릭터 / 무기 / 스겟 세 페이즈. 대상 옆 아이콘과 우하단 아이콘은 동일 동작.
- 전신샷에는 선택이 없다. 활성 대상의 아이콘만 기존 MI 해칭을 사용한다.
- 리드라인 후 좌상→우상→우하→좌하 순서로 시간차를 두고 코너를 생성한다.
- 별도 재사용 위젯과 BP 조절 속성이 필요하며 이번 작업에서 BP 제작/연결까지 수행한다.
- 사용자가 작성한 레이아웃/머티리얼 수정은 보존한다. 요청하지 않은 장착 데이터 구현이나
  게임플레이 제어, 소스컨트롤 통합은 하지 않는다.

## 구조와 역할

`ETerInventoryModulePhase`: Character=0, Weapon=1, Suget=2, None=3.
None은 전신샷 상태이며 넷째 장비 종류가 아니다. 세 실제 페이즈의 정수 값은 고정한다.

`UTerInventoryPlayerWidget`에는 선택 상태와 Initialize/Select/Cycle API만 추가한다.
초기값은 None. Initialize는 재진입 표시 동기화를 한 번 보장한다.
Select는 유효하지 않은 enum 및 동일 선택 요청을 무시하며 OnModulePhaseChanged를 호출한다.
Cycle(0)은 무시하고, None에서 다음은 Character, 이전은 Suget으로 진입한다.
가시성/페이지/부모 레이아웃을 C++에서 변경하지 않는다. 기존 몸체 표시 기능은 유지한다.

`UTerInventoryModuleLinkWidget`은 BP가 배치한 PhaseButton/PhaseIcon을 사용한다.
클릭은 OnPhaseRequested만 발행하고 호스트가 선택한다. C++은 아이콘 외곽 코너와
리드라인을 NativePaint로 그리며 위젯 생성, Canvas/SizeBox 생성, 슬롯 갱신은 하지 않는다.
SetSelected는 색상 상태와 BP OnSelectionChanged만 갱신한다. 선택 변화와 Reveal 시간은 독립이다.
ReplayReveal은 명시적 메뉴 진입/재생 요청에만 호출한다.

BP 책임:

- WBP_InventoryModuleLink: 아이콘 Image, Button, IconMaterial 노출, MID 해칭 적용.
- WBP_InventoryPlayerWidget: 사용자 정리본의 Overlay/VerticalBox 링크 3개, 우하단 클릭 버튼,
  ModuleSocketOverlay의 목록, 선택 시 링크/우하단 MID Selected 동기화.
- WBP_InventoryScreen: 활성화 때 Initialize/Replay, Back 때 None 복귀 또는 메뉴 종료.

## 대상과 좌표

자동 대상 조회는 월드 Actor 전체 탐색 없이 소유자 경로를 사용한다.
Character는 기존 TerPresentationMesh::FindWithSocket의 PresentationMesh 태그 경로,
Weapon은 GetWeaponPresentationComponent::GetPresentedMesh(WeaponSlot),
Suget은 소유 ATerPlayerController::GetActiveSuget::GetSugetMesh다.
UI는 위치만 읽으며 게임플레이 객체를 제어하지 않는다. 아이템/속성 데이터 구조를 새로 만들지 않는다.
위치 기반 UI라 MVVM으로 별도 위치 스냅샷을 중복 저장하지 않는다.

매 프레임 현재 컴포넌트를 조회하므로 Pawn/무기/스겟 교체를 오래된 캐시로 가리지 않는다.
수동 SetLeaderTarget은 WeakObjectPtr이며 파괴/해제 시 선을 숨긴다. NativeDestruct에서 해제한다.
없는 소켓은 컴포넌트 원점으로 조용히 대체하지 않고 선만 숨긴다.

ProjectWorldLocationToWidgetPosition 결과는 플레이어 화면 Geometry를 통해 Tick 절대 좌표로 만든다.
NativePaint에서 자기 Tick Geometry로 로컬 좌표를 계산하고 Paint Geometry로 그린다.
아이콘 cached Geometry 역시 같은 Tick 절대→로컬 변환을 사용한다.
Tick의 데스크톱 좌표와 Paint의 창 좌표를 바로 변환하면 창 원점만큼 밀리는 것이 실제 확인된 원인이다.

## 갱신 비용

초기/메뉴 활성화: 입력 델리게이트 연결, 선택 동기화, Reveal 시작.
선택 변화: 페이지 1회 전환, 세 링크 선택값 및 여섯 아이콘의 MID Selected 적용.
매 프레임: 움직이는 대상의 현재 투영, Reveal 진행 중 시간 갱신.
Reveal 완료 후 시간은 최대값에 고정한다. 위치/가시성/시간이 달라질 때만 Paint를 무효화한다.
MID/텍스트/배치 setter, 위젯 목록 수집, 정렬, 타이머 생성은 Tick에 없다.
Paint의 최대 3점 배열은 위젯 소유 버퍼로 Reserve(3)하고 Reset하여 용량을 재사용한다.
Character 표시 메시 검색은 기존 FindComponentByTag 경로를 재사용한다. 소유 Actor의 작은
컴포넌트 목록을 조회하지만 별도 수집 배열을 만들지 않는다. 움직임/교체에 stale 캐시를 쓰지 않는다.
CPU/GPU 시간 비교 측정은 하지 않았으므로 성능 향상을 수치로 주장하지 않는다.

## BP 자동화 주의

Narsha의 AddWidgetToParent는 중간에 BP를 컴파일해 인스턴스를 교체할 수 있다.
위젯을 먼저 detach한 뒤 도구를 호출하고 예전 Python 참조를 다시 붙이면 TRASH 위젯 참조가 남는다.
BP 이동은 기존 위젯이 붙어 있는 상태에서 ReparentWidget을 원자적으로 사용하고 이후 참조를 다시 찾는다.
이번 하단 아이콘은 깨진 임시 참조를 제거하고 올바른 WidgetTree 소유의 PhaseIcon으로 복구했다.
CreateDelegate의 SelectedFunctionName은 서명 핀 연결 전 임포트 시 초기화될 수 있어 연결 후 지정한다.
BP 저장 성공 반환만으로 동작을 확정하지 않고 컴파일과 새 PIE 인스턴스에서 검증한다.

## 2026-10-22 연출 확장

이번 요청은 전체 대기, 아이콘 블링크, 연출별 CurveFloat, 아이콘/코너 위치 보정이다.
기존 순서를 보존하되 각 연출의 타이밍과 커브를 독립 설정한다.

- AnimationTime = RevealElapsed - max(0, RevealStartDelay).
- 리드라인 진행은 EvaluateGrowth(LeaderGrowthCurve, AnimationTime, LeaderDuration).
- 코너 i의 시작은 LeaderDuration + CornerDelay + i*CornerStagger. i=0..3 시계방향이다.
- 아이콘 시작은 LeaderDuration + IconDelay. IconBlinkDuration 동안 IconBlinkCurve의 알파를 사용한다.
- 커브가 없으면 IconBlinkCount의 주기마다 전반 1/후반 0을 출력한다. 완료 후 1로 고정한다.
- 전체 종료는 StartDelay + LeaderDuration + max(코너 종료, 아이콘 종료)다.
  한 연출의 완료로 더 긴 다른 연출을 끊지 않는다.
- 각 커브의 입력/출력은 0~1이며 출력은 clamp한다. 길이/아이콘 알파의 최종값은 1을 보장한다.

PhaseIcon은 기존 BP Image에 대한 BindWidget 참조다. C++은 RenderOpacity만 갱신하고
브러시/MID Selected는 기존 BP 경로가 관리한다. UpdateIconReveal은 시간이 달라질 때만 호출하며
실제 출력과 비교해 필요한 setter만 실행한다. 전체 대기 중에는 대상 투영도 건너뛴다.
ReplayReveal은 시간/아이콘 표시를 즉시 초기화하고 Paint를 무효화한다. 타이머는 사용하지 않는다.

IconAndCornerOffset은 C++에 노출한 설정값일 뿐 C++ 레이아웃 코드는 없다.
링크 BP의 RefreshLinkPlacement가 SetRenderTranslation(Self)를 수행하고 PreConstruct가 호출한다.
따라서 아이콘/코너/클릭 영역의 디자인 책임은 BP에 있으며 NativePaint의 현재 Geometry를 기준으로
리드라인의 월드 시작점은 유지되고 끝점만 새 위치를 따른다.

## 2026-10-22 — 도킹/소켓 목록 후속 확장

- C++ 상태: Overview → Blinking → Moving → Focused → Returning → Overview.
  복귀 중 새 선택은 PendingDockPhase만 교체한다. 현재 Phase는 복귀 완료까지 유지하여
  기존 Screen BP의 Back 분기가 연타로 메뉴를 닫지 않게 한다.
- OnModuleDockUpdated는 진행 중과 상태 전환 때만 호출한다. BP가 링크 Transform/Visibility/
  Opacity와 목록 가시성을 적용한다. 목적지는 BP가 제공한 ModuleSocketOverlay의 실제 Geometry다.
  C++은 런타임 컨테이너 생성, reparent, 슬롯 덮어쓰기를 하지 않는다.
- 링크의 HomeRenderTransform은 최초 Construct에서 보관한다. 재진입 때 도킹된 Transform을
  원위치로 덮어쓰지 않는다. 복귀 후 장식 가시성 전환에서 Reveal을 한 번 재생한다.
- FTerInventoryModuleSocketDefinition: Label, FSlateBrush Icon, AdditionalModuleSlots.
  모든 페이즈가 같은 구조이며 기본 추가칸 수만 Elly/Weapon=1, Suget=0이다.
  UI 데이터 객체는 호스트 소유, 추가칸 객체는 해당 항목 소유다. 실제 Item Instance나 장착 데이터를
  가짜로 구성하지 않는다. 목록 변경 시에만 데이터를 만들고 Tick에는 만들지 않는다.
- BP CommonListView가 엔트리를 생성/재사용한다. 네이티브 엔트리는 Item/Selection BP 이벤트만
  제공하며 레이아웃을 만들지 않는다. 리스트 배치/크기/행/추가칸은 모두 WBP 템플릿 책임이다.
- 선택 인디케이터는 행마다 만들지 않고 SocketListOverlay의 단일 위젯을 사용한다.
  소켓 선택 이벤트에서 표시 중인 행을 한 번 확인하여 실제 Geometry로 목적지를 계산한다.
  BP Tick은 이동 플래그가 켜진 동안 Vector2DInterpTo만 수행하고 0.1 단위 이내에서 정착 후 종료한다.
  페이즈 변경 시 선택을 비우고 인디케이터를 숨긴다. 행의 SelectionMark는 Hidden 간격 요소다.
  월드 DeltaSeconds를 사용하므로 게임 시간 정지 시 표시 이동도 정지한다.
- Scripts/Editor의 세 Setup/Connect 스크립트는 일회성 에디터 저작 도구다. 런타임에 실행하지 않는다.
  사용자 수정 후 Setup을 다시 실행하면 초기 배열값을 덮어쓸 수 있으므로 재실행하지 않는다.
- 실제 장착, 모듈 데이터 메시지 라우팅, 카메라 시퀀스 변경은 이번 범위에 포함하지 않는다.

## develop 통합 결정

원격 인벤토리의 장비 슬롯 태그/Item Info·Action/ViewModel 변경을 포함했다. 전투 동작은 사용자
선택에 따라 develop의 명시적 공격 슬롯/카타나 가드를 유지하고 FTerEquipmentSlot 타입에 맞췄다.
기존 무기 ItemDefinition은 develop 에셋에 슬롯 태그만 이식했고, HUDTest는 현재 Experience가
정상적으로 메뉴 Extension을 제공하므로 맵 자체를 변경하지 않았다. 원격의 PS_Character 전체를
덮지 않고 DefaultRechargeableItemDefinition=DA_Elixir만 이식했다. 상세 검증 결과는 진행도 문서를 따른다.
