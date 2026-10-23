# 인벤토리 모듈 페이즈 — AI 상세 기획

## 확정 요구

- 캐릭터 / 무기 / 스겟 세 페이즈. 대상 옆 아이콘과 우하단 아이콘은 동일 동작.
- 전신샷에는 선택이 없다. 활성 대상의 아이콘만 기존 MI 해칭을 사용한다.
- 리드라인 후 타겟 인포와 같은 코너스캔(공통 MakeCornerScan)을 재생하고, 소멸 없이 ㄱ자를 유지한다.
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
- 리드라인 진행은 UTerUIEffectLibrary::EvaluateTimedProgress(LeaderGrowthCurve, AnimationTime, LeaderDuration).
  경로(시작점 쪽 아이콘 측면 중앙 + 수평 꺾임)와 그리기는 MakeBoxLeaderLine, 코너는 MakeCornerScan이 담당한다.
- 코너스캔 시작은 LeaderDuration + CornerDelay. 이후 시간은 FTerUICornerScanSettings(CornerScan)를 따른다.
  종료 시각은 GetCornerScanAppearDuration. CornerStagger/Duration/GrowthCurve/Length는 2026-10-22 제거했다.
- 아이콘 시작은 AnimationTime(= RevealElapsed - RevealStartDelay) 기준 IconDelay. 리드라인·코너 시간과 독립이며
  클릭 허용 시점도 같다. IconBlinkDuration 동안 IconBlinkCurve의 알파를 사용한다.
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
  원위치로 덮어쓰지 않는다. 복귀 후 장식 가시성은 기존 Reveal 진행도를 그대로 복원한다.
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

## 뎁스 복귀 재등장 지연 수정

SetDecorationsVisible(true)에서 ReplayReveal을 호출하면 복귀 이동이 끝난 뒤 생성 대기를 다시
거쳐 링크/아이콘이 나타났다. 가시성 변경에서 Replay를 제거하고 기존 진행도를 유지한다.
초기 진입 NativeConstruct와 메뉴의 명시적 Replay 경로는 그대로 둔다. 추가 타이머/캐시는 없다.
확대는 디자이너 제어를 유지하며 WBP_InventoryPlayerWidget의 DockedIconScale만 1.6으로 변경한다.

후속 요청으로 선·코너 재생성은 다시 제공하되 아이콘 RevealElapsed와 별도인
DecorationElapsed를 사용한다. SetDecorationsVisible의 false→true에서만 장식 시간을
RevealStartDelay - DecorationReplayDelay로 초기화하고, 기존 타겟→아이콘 길이 진행 및
코너 순차 생성 계산을 사용한다. 숨김 중 장식 시간은 진행하지 않는다.
반복 true 요청은 초기화하지 않고 완료 후 시간은 고정한다. 추가 타이머/할당은 없다.

## BP 소켓 목록 Open/Close 연결

- 사용자 저작 WGA_ModuleSocket_Open/Close의 트랙·키·길이와 위젯 계층을 유지한다.
- OnModuleDockUpdated의 ShouldShowModuleSockets와 BP bool SocketListOpenRequested를 비교한다.
  false→true에서 Close 중단, 목록 표시/데이터 갱신, Open 재생을 한 번 수행한다.
  true→false에서 Open 중단 후 Close를 한 번 재생한다.
- 목록 데이터 갱신은 페이즈 변경 이벤트에서 Open 전환으로 이동했다. Returning 종료 시
  CurrentModulePhase=None이 되어도 Close가 끝나기 전 행 데이터가 사라지지 않도록 한다.
- Construct에서 Close 완료 델리게이트를 동일 핸들러로 Unbind 후 Bind한다.
  SocketListCloseFinished는 열기 요청이 없는 경우에만 목록을 Collapsed로 바꾼다.
- 새로운 C++ 로직·Tick·타이머·레이아웃 생성은 없다. 상태 변경 시에만 재생/목록 갱신한다.

## 선택 인디케이터 높이 정렬

호스트 BP의 SocketSelectionIndicator 높이 80이 실제 MainSocketSize 높이 64보다 커서
하단이 넘어갔다. BP의 HeightOverride만 64로 맞추며 기존 행 원점 Y=6 보정과
공용 인디케이터 보간을 유지한다. 자동 레이아웃 제어를 C++로 추가하지 않는다.

## Module Link 아이콘 X/Y 배율

WBP_InventoryModuleLink에 Instance Editable Vector2D IconScale(기본 1,1)을 둔다.
PreConstruct의 기존 브러시 초기화 후 PhaseIcon.SetRenderScale로 적용한다.
아이콘 Image만 조절하며 기존 버튼 Geometry 기반 선/코너 계산과 위젯 계층은 유지한다.
부모 도킹 Transform과 자연스럽게 곱해지며 새 C++ 속성·Tick·컨테이너는 추가하지 않는다.

## 추가칸 데이터 생성 Ensure 수정

GetModuleSocketItems에서 NewObject<UObject>(Item)로 빈 추가칸을 생성한 것은 잘못이다.
UE 5.8 UObject는 Abstract이며 StaticAllocateObjectErrorTests의 추상 클래스 검사에 걸린다.
빈 concrete UObject 파생형 UTerInventoryAdditionalModuleSlotItem을 생성하도록 수정한다.
Outer는 기존 부모 소켓 Item, 강한 참조는 UPROPERTY AdditionalSlots 배열로 유지한다.
배열의 공개 UObject 타입, BP Entry 연결, 생성 시점/항목 개수는 변경하지 않는다.

## 하단 탐색의 모듈 간 전환

- SelectModulePhase는 기존 리드라인/처음 진입/Back 도킹 경로를 보존한다.
  하단 세 버튼은 NavigateModulePhase, 좌우 버튼은 CycleModulePhase→NavigateModulePhase로 진입한다.
- Focused/SwitchEntering에서 다른 모듈 탐색 시 Switching으로 전환한다. DockProgress를 유지하여
  현재 아이콘을 이동시키지 않는다. ShouldShowModuleSockets=false로 BP가 기존 Close를 재생한다.
- C++은 ModuleSwitchBlinkDuration/Count로 기존 DockFrame.Opacity만 변경하여 3회 퇴장을 생성한다.
  BP Close 완료가 CompleteModulePhaseSwitch를 호출하고, 퇴장 블링크까지 끝나야 상태를 전환한다.
- 다음 모듈은 DockProgress=1, SwitchEntering으로 즉시 도킹 위치에서 시작한다.
  ShouldShowModuleSockets=true로 기존 BP가 데이터 갱신/Open을 실행하며 C++은 등장 블링크를 생성한다.
- Switching 중 탐색은 마지막 목적지만 교체하며 연출/타이머를 누적하지 않는다. Back은 기존 Returning으로
  취소하고 이후 도착한 Close 완료는 무시한다. 같은 모듈 중복 선택은 재시작하지 않는다.
- 블링크 생성은 C++, 목록 애니메이션 실행은 BP라는 사용자 지침을 적용한다. 새로운 애니메이션 에셋은 없다.
  완료 후 setter를 반복하지 않고 기존 HUD 월드 DeltaSeconds 경로를 사용한다.
- 목록 누락 원인: BP 표시 setter의 대상이 SocketListOverlay로 바뀌고 부모 ModuleSocketListBounds가
  Collapsed로 남았다. 부모를 표시/숨김 대상으로 연결한다. 기존 사용자 애니메이션 트랙/키는 유지한다.

## 인벤토리 모듈 카메라 시퀀스

- 프로필은 Overview/Elly/Weapon/Suget이다. None→Overview, Character→Elly로 BP에서 매핑한다.
  화면 기본 요청은 Overview다. UI 상태별 태그와 호출 책임은 BP에 둔다.
- 최초 전신/전체 배치와 Elly 몸체 확대는 별도 구도다. 기존 숫자 에셋은 보존하고
  SC_UI_Inventory_ 접두사의 7개 LevelSequence를 새로 저작했다.
- Overview Entry는 Enter, 세 상세 프로필 Entry는 각각 EnterElly/EnterWeapon/EnterSuget이다.
  Overview↔상세 6개, 상세 간 6개 전환을 DA에 명시한다. 역방향은 같은 자산을 공유한다.
- FTerSequenceCameraTransition.bPlayReverse를 추가한다. PlaySequence에서 마지막 유효 프레임으로
  Jump한 후 PlayReverse한다. GetEndTime은 배타적 끝이므로 한 프레임을 뺀다.
  정방향/Idle/Exit의 기존 기본 동작은 유지한다.
- 시퀀스는 플레이어 위치와 visible facing yaw를 기준으로 한 기존 TransformOrigin을 사용한다.
  Camera/Character 태그 바인딩과 CameraComponent 자식 바인딩을 유지한다.
  카메라 Transform과 CurrentFocalLength에 키를 두어 이전 렌즈값에 의존하지 않도록 한다.
- 30fps 타임라인에 최소 키와 Cubic 접선으로 경로를 저작한다. 런타임 경로 생성·추가 Tick·검색·UI
  컨테이너 생성은 없다. 기존 Sequence 재생 객체를 재사용하고 DA hard reference를 유지한다.
- OnModulePhaseChanged의 기존 선택 bool을 사용해 화면의 SetInventoryCameraProfile을 호출한다.
  하단 전환의 임시 선택은 전달하지 않고 확정 시점만 전달한다. 화면 참조는 OnActivated에서
  전달하며 새 카메라 요청이나 Controller 입력 경로를 만들지 않는다.
- 동일 프로필 요청은 Entry를 반복하지 않는다. Idle 미지정 시 기존 카메라 모드의 마지막 뷰 유지,
  닫기 시 기존 요청 해제/복귀 흐름을 사용한다. 시퀀스 중 취소는 기존 내부 보간을 유지한다.
- PIE 중 BP 컴파일은 하지 않는다. 임시 테스트가 PIE 객체를 Python 전역에 보관하지 않도록 한다.

## 인벤토리 코드 정리 범위

- UTerInventoryPlayerWidget의 UpdateModuleDock는 시간과 상태 분기를 소유한다.
  UpdateModuleSwitch는 Close 완료와 블링크 완료의 기존 합류 조건을, UpdateModuleDockMovement는
  도착/복귀와 PendingDockPhase 처리를 담당한다. SetDockOpacity는 변경 시에만 BP에 알린다.
  EvaluateBlinkOpacity는 최초 선택/모듈 전환의 공통 점멸 계산만 수행한다.
- BP 공개 API/속성 및 enum은 유지한다. 독립적인 도킹과 전환 시간값도 합치지 않는다.
  소켓 데이터는 기존 명시적 조회 시 재생성 계약을 유지하고 추가칸 배열 용량만 예약한다.
- ModuleInfo의 ActiveLines는 아직 종료하지 않은 행만 보관한다. 역순 순회/RemoveAtSwap으로
  완료 행을 제거한다. 완료 기준은 복호화가 아니라 생성 점멸과 복호화+완료 점멸 전체다.
  완료 시 원문/알파가 이미 복원되어 있으므로 Replay 시 진행 중인 행만 복원하면 된다.
  Visuals 역시 생성 점멸 종료 후 활성 목록에서 제거한다. 새 장기 캐시는 추가하지 않는다.
- InventoryViewModel의 EntryCache 수명은 기존처럼 소유자 변경/StopListening/아이템 제거까지다.
  각 Entry의 갱신은 계속 수행하되 Entries의 포인터 목록과 순서가 같으면 목록 FieldNotify를
  반복하지 않는다. 카테고리/DisplayData/Shop 설정이 같으면 Refresh를 생략한다.
  StartListening 재사용 시 세 리스너 핸들을 모두 확인한다. 소유자 구분은 유지한다.
- 카메라 커브는 짧은 접근 2키, 큰 회전 경로 최대 5키, 상수 채널은 default로 둔다.
  렌즈는 단일 CurrentFocalLength 트랙의 2키 또는 default로 편집한다.
  끝점 가감속은 평평한 User 접선, 내부 경로 키는 Smart Auto 접선이며 역방향 자산은 복제하지 않는다.

- 최종 커브 작업은 사용자 수정본의 2~4개 위치/회전 키 시각과 값을 기준으로 한다.
  시작/끝 User 접선 0, 중간 Smart Auto를 적용하고 상수 채널만 default로 정리한다.
  최초 Enter 도착점은 EnterElly/Weapon/Suget의 공통 시작 전신 구도를 기준으로 맞춘다.
  이전 초안 좌표와 비교하는 테스트는 사용자 구도가 확정된 이후 유효한 판정 기준이 아니다.

## 2026-10-22 코너스캔 공통화

- 요구: 타겟 인포 코너스캔 생성 연출을 인벤토리 모듈링크에 그대로 적용. 소멸은 하지 않고 유지(사용자 결정).
- 구조: `FTerUICornerScanSettings`(TerUIEffectTypes.h)와 `UTerUIEffectLibrary::MakeCornerScan`.
  TargetCornerScan은 `FTerTargetCornerScanSettings::ToAppearSettings()`로 변환하고 모서리별 Erase만 계산해 전달한다.
  타겟 BP의 저장 구조는 변경하지 않는다. 내부 점 확장 시간 clamp(Grow*0.95)는 공통 함수가 계산한다.
- 인벤토리 DPI 규칙: DotSize/CornerLength/CornerThickness는 화면 px(Geometry.Scale로 나눔). 기존 Slate 단위와 배율 1에서 같다.
- BP: WBP_InventoryModuleLink CDO의 CornerScan에 WBP_TargetInfoHUD 값을 복사했다.
  삭제된 CornerGrowthCurve(C_SpringIn) 및 WBP_InventoryPlayerWidget의 인스턴스 CornerLength 오버라이드는 사라진다.
- 검증: 빌드, Ter.UI.Effects.Shared, Ter.UI.TargetInfo.* 회귀(ArmorGauge 기존 실패 1건 제외) 통과.
  PIE 인벤토리에서 장식 표시 강제 후 최종 ㄱ자 표시 확인. 중간 프레임(점·내부 점)은 육안 미확인.

## 소켓 행의 왼쪽 기준 스케일

- 원인: MainSocketEmpty_1 피벗이 (0.5,0.5)인데 Open의 Translation.X/Scale.X가 독립 커브여서
  중간 프레임의 왼쪽 끝 좌표가 움직였다. 끝점 이동값만 맞춰도 두 커브가 다르면 고정되지 않는다.
- 사용자 최종 요구에 따라 Open/Close 모두 BP Designer 피벗 (0,0.5), Translation.X default=0으로
  통일한다. 위치 보정 키와 작업 중 추가한 피벗 애니메이션 트랙은 제거한다.
- X Scale 시간/키/커브와 AdditionalSlotsList RenderOpacity 키, 행 지연은 유지한다.
  C++ 레이아웃/런타임 피벗 변경, SizeBox 래핑은 추가하지 않는다.

## 부모 기준점과 전신샷 복귀 순서

- 자식에 더해 SocketListOverlay의 중앙 피벗과 Open -130→0 / Close 0→-170 X 이동도 원인이었다.
  부모 Designer 피벗을 (0,0.5), 두 애니메이션 Translation.X를 default=0으로 통일한다.
  기존 Scale 키/접선, 자식 행 지연과 추가 소켓 블링크는 유지한다.
- Focused/SwitchEntering/Switching에서 나갈 때 ReturnClosing 상태로 진입한다.
  도킹 진행도는 고정하고 ShouldShowModuleSockets=false로 기존 BP Close를 요청한다.
- BP Close 완료의 CompleteModulePhaseSwitch가 Returning으로 전환하고 복귀 시간을 시작한다.
  목록이 열리기 전 Blinking/Moving 취소는 기존 즉시 복귀를 유지한다.
- ReturnClosing은 이동 계산과 반복 BP 갱신을 하지 않는다. 대기 중 추가 선택은 목적지만 갱신한다.
  위젯 생성/계층/레이아웃 책임은 BP에 유지한다.

- BeginModuleReturn은 복귀 대기 여부·진행도 보존·BP 알림을 한곳에서 처리한다.
  대기 여부는 기존 ShouldShowModuleSockets와 Switching 상태를 사용한다.
- UpdateModuleSocketClose는 NativeTick에서 대기 중일 때만 남은 시간을 갱신한다.
  완료 이벤트 전에 대기를 해제하여 BP에서 새 Close를 요청해도 예약을 덮어쓰지 않는다.
  도킹은 기존 HUD 시간, 소켓 지연은 기존 위젯 시간 사용을 유지한다.
