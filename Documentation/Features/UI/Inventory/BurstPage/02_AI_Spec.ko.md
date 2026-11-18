# 인벤토리 버스트 페이지 AI 인수인계

> 2026-11-11 정리에서 Refac 위젯 3개를 기본 이름으로 변경했다. 최신 경로와 검증 상태는 [정리 인수인계](../Cleanup/01_Handoff.ko.md)를 참고한다. 아래의 이전 이름·경로는 당시 작업 기록이다.

기준은 `develop`의 `649007e8a`이며, 미커밋 구현을 포함한다. 2026-11-11 KST 갱신.

## 2026-11-11 SocketIcon BP 접근 오류 수정

기준: develop / 649007e8a + 미커밋 변경. 2026-11-11 KST.

승인 범위는 첨부된 WBP_InventoryPlayerSocketWidget_refac 컴파일 실패 수정이다. Source/TerGame/Public/UI/FrontEnd/TerInventorySocketWidget.h의 SocketIcon이 BindWidgetOptional만 선언되어 BP Get 노드에서 접근 불가했다. BlueprintReadOnly, Category=Inventory|Socket만 추가하여 기존 공개 이름·타입과 BP 참조를 보존한다. C++ 아이콘 갱신 로직, WBP 그래프 및 View Binding은 수정하지 않는다. 정적 선언/사용처와 diff 확인 완료. 새 UHT 메타데이터가 반영되는 사용자 빌드·재시작 및 대상 WBP 컴파일 필요. 실행 검증 미실행.

## 2026-11-11 부위 아이콘 측면 사진 반영

기준: develop / 649007e8a + 미커밋 변경, 2026-11-11 KST.

승인 범위: 첨부 사진에 맞춘 가슴·손·다리 아이콘 세 개의 교체. 기존 에셋 /Game/Ter/UI/FrontEnd/Inventory/T_Inventory_Socket_{Torso,Arm,Leg}을 동일 경로에 덮어 재임포트했다. 원본을 SourceArt/UI/Inventory/T_Inventory_Socket_{Torso,Arm,Leg}.png로 복사하여 AssetImportData를 이 경로로 연결했다. 기존 압축·그룹·sRGB·Mip 설정 보존, max_texture_size=128. 생성 PNG의 알파는 그대로 보존했다.

NarshaMCP execute_python의 AssetImportTask로 세 개를 가져와 save_loaded_asset 결과 true를 관측했다. 후속 조회에서 WBP_InventoryPlayerWidget_Refac의 세 텍스처 참조와 DA_TEST_Inventory_ArmModule/LegModule의 해당 참조를 확인했다. ViewModel, View Binding, 공개 속성 변경이나 추가 할당은 없다. 선택 프롬프트와 built-in image_gen 사용 모드는 04_PartIconPrompts.json에 기록한다. 미선택 정리 시안은 적용하지 않았다. 원본 생성 결과에 미세한 가장자리/내부 디테일이 남아 있으므로 실제 128 아이콘 표시의 선명도는 PIE에서 확인해야 한다.

검증 기록: Saved/InventoryPartIconViewsApplied.json. SourceArt는 기존 ignore 대상이므로 Git 공유 시 원본이 포함되지 않으며 uasset은 별도 변경 대상으로 남아 있다. Git staging/commit, 빌드·PIE는 수행하지 않았다.

- 승인 범위는 인벤토리 버스트 모듈 링크, 4페이지 이동, 호버 미리보기, 부위 아이콘, 도킹 위치 수정, 무기 리스트 제거 및 아이콘 직접 장착 슬롯 선택이다.
- `UTerInventoryModuleLinkWidget`은 PhaseButton 클릭과 호버를 별도로 알린다. `ETerInventoryModulePhase::Burst`는 기존 저장값 유지를 위해 `None` 다음에 추가했다. 탐색 순서는 `TerInventoryModulePages::Order`에 따로 정의했다.
- `UTerInventoryPlayerWidget`의 도킹 상태와 `HoveredModulePhase`를 분리한다. Overview에서 호버 목록을 열고 포인터가 링크와 목록을 오갈 여유를 둔다. 호버 목록에서 고른 슬롯의 인덱스는 도킹 완료까지 유지한다. 다른 페이지로 이동하면 대기를 취소한다.
- `GetModuleSocketItems`는 장비 VM의 유효 슬롯으로 항목을 구성한다. 무기에는 목록 항목을 생성하지 않으며 버스트는 `BurstModule_1`~`BurstModule_4`를 사용한다. 버스트 외형은 기존 `WeaponModuleSockets`의 직렬화된 값을 재사용한다. 스겟은 기존 표시용 정의를 사용한다.
- `SelectModuleSocket` → `UTerEquipmentViewModel::SelectSlot` → 기존 Candidates/FieldNotify → 우측 `CommonListView_88` 흐름을 유지한다. 장착 요청은 기존 `Equip` 경로를 사용한다. 버스트 카메라는 `WeaponCameraProfile`, 리드라인은 `TerEquipmentSlots::GreatSword`의 표시 메시를 사용한다.
- `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget_Refac`의 `SocketInfoVerticalBox`에 네 `*ModuleOverviewRow`가 있다. 엘리·버스트·스겟의 미리보기는 0×0 SizeBox 레이어 안 Overlay가 오른쪽 중앙의 폭 0 앵커를 배치한다. 앵커의 가로 행에서 Spacer 16과 목록 경계 288×72를 배치하므로 행의 크기를 늘리지 않는다. 기존 `*ModulePreviewCanvas` 이름과 목록 인스턴스를 유지해 이름 기반 연결을 보존했다. `WeaponModuleOverviewRow`의 링크 영역은 기존 `WeaponModuleLinkRow`이며, 카타나만 리드라인을 소유한다. 대검은 `LeaderThickness=0`이라 기존 틱에서도 대상 투영을 건너뛴다.

- 이번 승인 범위는 Player WBP의 기존 호버 Canvas 세 개를 Overlay로 교체하는 작업이다. Saved/InventoryOverlayRegression.json에서 PIE 7단계와 목록 표시 574프레임을 확인했다. 초기 편집 직후 컴파일에서 위젯 GUID 검사가 발생했으며, 대상 자산 저장·재로드 뒤 재컴파일에서 같은 진단은 재현되지 않았다. Saved/InventoryOverlayFinalCheck.py는 저장된 세 Overlay와 실제 목록 참조를 확인한다.
- `BuildModuleSocketItems(Phase)`는 호버·도킹 두 표시 경로가 공통으로 사용하는 슬롯 데이터를 구성한다. 프레임 갱신은 링크에서 나간 뒤에만 목록 호버와 닫힘 지연을 확인한다.
- 실제 아이템 정의가 참조하는 `BP_Weapon_Katana1`과 `BP_Weapon_GreatSword1`의 표시 컴포넌트를 기준으로 했다. 카타나는 `SM_Void_Sword_Sword`, 대검은 `SM_Two_Colors_Epee_Sword`와 `SM_Two_Colors_Epee_Sheath`다. `/Game/Sci-fi_Swords_Pack_1/Meshes/`의 해당 메시 LOD 0을 로컬 +X 방향에서 직교 투영했다. `MI_Inventory_Icon_KatanaMesh`는 카타나 링크와 하단 무기 탭이, `MI_Inventory_Icon_GreatSword`는 대검 링크가 사용한다. 두 β 아이콘은 `MI_Inventory_Icon_Burst`를 공유한다.
- 전신 화면의 `CharacterModulePreviewList`, `BurstModuleSocketList`, `SugetModulePreviewList`는 호버 전용 바인딩이다. 무기 호버 바인딩은 제거했다. 도킹 후 엘리·버스트·스겟 페이지는 `ModuleSocketList`를 사용한다. 무기는 두 아이콘으로 선택한다. 늦게 연결된 뷰모델은 현재 열린 빈 목록을 채운다.
- `CharacterModuleSockets`의 브러시는 같은 폴더의 `T_Inventory_Socket_Head`, `T_Inventory_Socket_Torso`, `T_Inventory_Socket_Arm`, `T_Inventory_Socket_Leg`를 사용한다. 기존 엔트리 WBP의 `PresentSocketItem`은 브러시 리소스가 있는 항목에서 아이콘을 표시한다. `BuildModuleSocketItems`가 버스트·스겟 슬롯의 I~IV 라벨을 정한다. 버스트의 장착 키와 장비 VM의 표시 이름은 그대로다.
- 호버 전환에서 기존 목록을 숨길 때 활성 엔트리의 `CancelSocketPresentation`을 호출한다. 같은 정리는 엔트리 반환과 재할당에도 적용한다. 대기 중인 등장·닫기 애니메이션과 텍스트 복호화를 취소한 뒤 새 슬롯을 표시한다.
- 도킹 목표는 상위 `ModuleLinkOverlay`의 직접 자식인 `ModuleLinkDockAnchor`이며 기존 WBP에는 `ModuleSocketOverlay`를 대신 사용한다. 앵커는 목록과 독립적으로 항상 배치된다. `GetDockRenderTransform`은 링크의 레이아웃 원점과 홈 변환, 렌더 피벗, 확대 배율로 이동을 계산한다. Focused 상태에서도 선택 링크의 목표를 갱신한다.
- `WBP_InventoryModuleSocketEntry`의 `PresentSocketItem`에서 아이콘 여부를 판정한 뒤 호출하는 두 라벨 Visibility 노드의 Target이 비어 있었다. 이 때문에 아이콘 항목에서 엔트리 자신을 Collapsed로 만들었다. 두 Target을 기존 `SocketLabel` getter에 연결했다. 데이터만 검사한 이전 테스트로는 발견하지 못한 문제이며, 이번에는 엔트리 자체의 Visibility와 실제 에디터 화면 캡처를 확인했다.
- 도킹 진입 시 `PrepareModuleSocketLayout`에서 해당 페이지 항목을 한 번 구성하고 목록 공간을 미리 배치한다. 등장 전 목록 부모는 RenderOpacity 0 및 HitTestInvisible로 두어 가상화 항목의 배치를 진행한다. Slate에 배치가 반영될 한 프레임을 기다린 뒤 이동을 진행하고, 도착하면 불투명도를 복구해 등장 연출을 재생한다. 목록을 도착 뒤에 생성해서 상위 오버레이 폭과 목표 X 좌표가 다시 바뀌던 흐름을 수정했다.
- 무기 페이지는 `ShouldShowModuleSockets`와 `BuildModuleSocketItems`에서 목록 생성·표시를 제외한다. 목록을 닫을 필요가 없는 무기 페이지에서도 전환이 완료되도록 닫힘 상태를 초기화한다.
- `OnLinkClicked`가 클릭한 링크 인스턴스를 호스트로 전달한다. `HandleModuleLinkClicked`는 링크의 WeaponSlot을 ActiveWeaponSlot으로 선택하고 `RefreshWeaponSelection`이 기존 EquipmentViewModel.SelectSlot을 호출한다. 카타나와 대검은 서로 다른 실제 슬롯 타입의 index 0이며 UI 순서가 1번/2번이다. SelectedEquippedItem과 GetEquippedModulePresentation의 기존 View Binding으로 현재 장착 정보를 갱신한다.
- 카타나는 도킹 앵커에, 대검은 카타나 폭과 WeaponDockLinkGap만큼 오른쪽에 놓인다. 같은 모듈 링크 위젯이 기존 위치에서 도킹 위치까지 보간하며, 선택한 무기 링크에만 해칭을 표시한다. 도킹된 두 무기 버튼 모두 클릭할 수 있다.
- 위치 앵커는 1×1로 유지하고, `ModuleSocketOverlay`의 `ModuleLinkDockHeaderSpace`가 도킹 아이콘의 높이 공간을 확보한다. 무기 목록을 없애도 정보 패널이 아이콘과 겹치지 않는다. 현재 WBP에는 아이콘 실제 높이와 DockedIconScale을 반영한 128 Slate 단위가 저장돼 있다.
- MainUIMiddle의 ModuleLinkOverlay는 Auto 대신 Fill 1을 사용한다. 네 Overview 행은 왼쪽·상단 정렬, 도킹 앵커는 같은 오버레이의 (0,0)이다. 호버 리스트는 MainSocketSize의 64×64와 여백 4×2를 기준으로 4칸의 288×72를 사용해 슬롯과 아이콘 중심을 맞춘다.
- 입력 경로별 연출을 분리했다. HandleModuleLinkClicked는 Overview에서 SelectModulePhase를 사용해 Blinking → Moving → Focused로 이동한다. 하단 버튼과 좌우 순환은 NavigateModulePhase를 사용한다. 탭 전환의 Switching은 기존 리스트 Close 완료를 먼저 기다리며, 이때 아이콘 opacity를 유지하고 DockElapsed를 0으로 둔다. Close 콜백 후 기존 아이콘이 블링크 퇴장한다. CompleteModulePhaseSwitch는 새 페이지를 SwitchEntering, DockProgress=1, DockOpacity=0으로 시작해 도킹 위치에서 블링크 등장시킨다. 이 상태에서도 PrepareModuleSocketLayout으로 숨긴 목록의 배치를 준비하고 Focused에서 목록을 공개한다. NativeTick의 위젯 DeltaTime을 도킹과 선택바 보간에 사용한다.
- Switching 중 입력은 목적지를 교체하고 SwitchEntering 중 입력은 등장 완료 후 처리한다. 마지막 PendingDockPhase를 소비하며 같은 페이지 재선택은 무시한다. 좌우 순환은 대기 목적지가 있으면 그 페이지를 기준으로 계산한다. 새 에셋이나 ViewModel 바인딩은 추가하지 않는다.
- 2026-11-11 공통 보간 검증은 Saved/InventoryAlignmentTest.py가 실제 PIE 인벤토리의 페이지 선택 핸들러를 호출하고 Slate post-tick에서 변환을 수집했다. 6단계 모두 중간 배율 표본 3개 이상과 최종 배율 1.6을 검사했으며 일시정지 상태도 통과했다. 완료 시 콜백 해제와 원래 pause 복원을 수행한다. Saved/InventoryAlignmentGeometry.json에서 오버레이·앵커·엘리 원점 (900.8,368.1)을 확인했다. 마지막 추가 화면 확인 시 PIE는 종료 상태였으므로 화면 재검증 완료로 해석하지 않는다.

- 최신 전환 검사: Saved/InventoryTabBlinkRegression.py/.json. 9단계·1928프레임 통과, 탭 아이콘은 각 표시 구간에서 좌표·배율 변환 한 값만 관측됐다. 목록 Close 이후 아이콘 소등 순서를 확인했다. 검사 중 변경한 bThrottleCPUWhenNotForeground는 완료 시 원래 값으로 복원했다. 빌드 로그는 Saved/InventoryTabBlinkBuild.log다.

- 최신 승인 범위에 호버 목록 내부 체류 유지와 전신샷 클릭 중 목록의 연속 표시를 추가했다. UpdateModuleHover는 Overview에서만 이탈 시간을 계산하며 Link.IsHovered, List.IsHovered, 실제 커서 좌표의 List cached geometry 포함 여부를 함께 확인한다. 커서를 이동시키지 않고 좌표만 읽는다.
- HandleModuleLinkClicked는 Overview에서 목록을 연 다음 SelectModulePhase를 호출한다. SelectModulePhase는 같은 단계의 열린 preview를 지우지 않는다. UpdateModulePreviewDock는 Blinking/Moving 동안 preview의 원래 render transform을 보존하며 목록의 layout origin과 도킹 목록 layout origin 사이를 DockProgress로 보간한다. 목록 크기는 유지한다. 목표가 유효할 때만 변환을 설정하며 같은 값 재설정을 피한다.
- Focused에서 RefreshModuleSocketList가 preview를 닫고 이미 배치된 도킹 목록으로 인계한다. 인계 시 PlaySocketOpen/WGA_ModuleSocket_Open 재생을 생략한다. ClearModuleHover는 원래 transform을 복원하며 Overview일 때만 공유 ModuleSocketItems를 비운다. 도킹 항목을 파괴하지 않기 위한 구분이다.
- SelectModuleSocket은 공유 도킹 항목뿐 아니라 현재 preview의 실제 항목도 검증한다. 이동 중 preview 항목은 PendingHoverSocketIndex만 교체하며 재진입하지 않는다. 도착 시 preview를 먼저 정리한 다음 해당 인덱스의 도킹 항목을 선택한다. 하단 탭 전환이나 다른 모듈 이동은 기존 ClearModuleHover로 취소한다.
- Saved/InventoryPreviewCarryTest.py/.json: 엘리 아이콘, 버스트 소켓, 스겟 아이콘, 엘리 소켓과 사이 복귀를 포함한 7단계 검사 통과. 이동·인계의 665프레임에서 preview 또는 도킹 목록이 표시됨을 검사했고 이동 중 재선택 결과도 확인했다. OS 포인터 경로 검증은 제외했다. 빌드는 Saved/InventoryPreviewCarryBuild.log에서 성공했다.

- 최신 승인 범위: 장착·선택 정보의 고정 크기와 해칭 전환 이후 정보 연출, 이동 커브 설정. Player WBP SocketInfo의 기존 자식 순서와 Slot 설정을 유지하면서 두 정보 위젯만 SizeBox(400×220, ClipToBounds)로 감쌌다. 내부 위젯 이름·클래스·View Binding 대상은 유지했다. 기존 DockMoveCurve 공개 프로퍼티는 이름·타입 변경 없이 C_EaseInOut을 WBP에서 할당했다. 공유 커브 원본은 수정하지 않았다.
- UTerInventorySocketWidget.SetPresentationEnabled는 기본 true다. Player 호스트가 OnModuleDockUpdated에서 두 인스턴스만 Focused 여부로 제어한다. 비활성화 시 기존 WGA를 중지하고 선택 상태를 정리해 Hidden으로 두며, ApplyModulePresentation은 최신 값 하나만 보관한다. 활성화 시 최신 값을 적용하여 OnModuleInfoShown과 텍스트 연출을 시작한다. 다른 호스트의 기존 기본 동작은 유지한다. 새 타이머나 델리게이트를 추가하지 않았다.
- 에디터 재시작 직전 기존 미저장 WBP_InventoryScreen_Refac도 사용자 승인된 저장·재시작 절차에 따라 저장했다. 그 편집 내용은 수정하지 않았다. 이번 자산 배치·커브 변경 대상은 WBP_InventoryPlayerWidget_Refac이다.
- 정보 연출 검증은 Saved/InventoryInfoTimingTest.json의 3단계·617프레임에서 통과했다. Saved/InventoryInfoGeometry.json의 두 SizeBox와 정보 위젯 실측은 모두 400×220이다. 사용한 기존 커브의 정규화 시간 0.25/0.5/0.75 표본은 약 0.116/0.582/0.924로 확인했다. 끝점은 기존 C++ 정책대로 고정한다.

- develop 649007e8a의 미커밋 작업에서 WBP_InventoryModuleSocketEntry의 WGA_Open과 WGA_Close에 남은 AdditionalSlotsList의 UMG 바인딩과 MovieScene 트랙을 제거했다. 두 MainSocketEmpty_1 트랙과 GUID를 유지했다. C++과 뷰 바인딩 변경은 없다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 범위는 사용자가 개편한 WBP_InventoryPlayerSocketWidget_refac과 WBP_InventoryModuleScanInfoWidget, 장착·선택 정보를 연결하는 전용 C++ 표시 경로다. UTerEquipmentViewModel의 기존 GetEquippedModulePresentation/GetSelectedModulePresentation → 각 UTerInventorySocketWidget.ApplyModulePresentation 단방향 연결을 유지했다. FTerInventoryModulePresentation에 ModuleKind/SetEffectHeading/SetEffects를 추가했다. 일반 효과는 기존 InfoRows에서 세트 태그와 섹션 제목을 제외해 구성하며 전력은 이름에 유지한다. 세트 열은 기존 EquipmentSets 요약과 미장착 세트 정의의 MakeSummary(0)를 사용한다. 게임플레이 장착 로직은 변경하지 않았다.

Scan Info의 실제 위젯은 ModuleInfo(장착 상태), ModuleInfo_1(일반/세트), Description_1(일반 제목), Description_2(일반 내용), Description(세트 제목), Description_3(세트 내용)이다. 예시 TargetShieldText 네 행은 런타임에 숨긴다. 일반/세트 열은 Fill 1, 여백 Spacer는 Auto, 본문은 Auto Wrap이다. 내부 SizeBox Override를 해제해 기존 400×250 카드 공간에 맞게 채운다. 해칭 타이밍 게이트와 상태·텍스트 복호화 경로를 유지한다. View Binding 대상과 위젯 이름은 유지했다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 승인 범위는 장착·선택 모듈 카드의 좌우 텍스트 형식 및 P3/P4 스타일과 색이다. UTerEquipmentViewModel은 공용 InfoRows의 FText 서식 기록 중 TerItemInfo/NumberedEffect만 풀어 원문을 유지한다. 양수 수치형 효과는 이름 + 값으로 표시한다. 세트 제목은 요약의 DisplayName, 단계 제목은 기존 EquippedCount, RequiredCount, bEligible, bActive를 사용한다. SetEffectLines는 제목/효과 및 활성 상태를 담아 기존 단방향 ApplyModulePresentation 연결로 전달한다. 기존 SetEffects 평문 필드는 호환용으로 유지한다.

Scan Info는 기존 P3 제목과 P4 본문 스타일을 사용한다. 세트 행 생성은 WBP의 DynamicEntryBox와 EnsureSetEffectRows 이벤트가 담당한다. C++은 생성된 행의 텍스트·색상·복호화 연출과 사용하지 않는 행의 접기를 처리한다. 원본 스타일 에셋과 장착 시스템은 수정하지 않았다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 사용자 레이아웃에 맞춰 UTerInventorySocketWidget.ApplyModulePresentation이 헤더 ModuleGrade에 ModuleKind를 적용한다. UTerInventoryModuleInfoWidget은 ModuleInfo 제목을 보존하며 ModuleInfo_1에 EquipmentStatus를 적용한다. 기존 Construct의 MarkerNameText_4 색상 노드가 새 라벨을 찾게 연결했다. 기존 Effect 포맷 기록은 공개 FTextInspector API로 읽는다. 이번 범위는 두 라벨과 요청된 재빌드다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 현재 색상 규칙은 기존 활성 시 파란색 규칙을 대체한다. FTerInventorySetEffectLine.bSatisfied는 FTerEquipmentSetStageSummary.bEligible을 보존한다. 단계 제목은 파란색이고 효과 본문만 이 값으로 회색/흰색을 선택하며 실제 활성 상태 텍스트는 기존 bActive를 사용한다. ApplyEffectTextColors는 Common Text 스타일 동기화 뒤인 NativeConstruct 및 기존 복호화 시작 시점에 카드 색을 적용한다. 기존 ActiveSetEffectColor 프로퍼티는 저장 호환성을 유지하며 디자이너에서 Set Heading Color로 표시한다. Stats가 빈 카드에서는 왼쪽 제목을 접고 기존 설명은 유지한다. 기존 WBP 및 View Binding 설정은 그대로 사용한다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 사용자 승인 범위는 소켓 변경 후 선택 아이템 정보 보존 및 전신 인벤토리의 선택 모듈 정보 표시다. SelectSlot은 SelectedInventoryItem을 초기화하지 않는다. RefreshSelection은 전체 소유 장비 EquipmentEntries에서 선택 항목의 유효성을 확인한다. SelectInventoryItem은 전신샷에서 전체 소유 장비를 선택할 수 있다. 장착 가능 후보 판정과 Equip 경로는 기존 경로를 사용한다.

ClearSlotSelection을 추가해 소켓 선택과 후보 목록을 초기화하면서 아이템 미리보기는 보존한다. ClearSelection은 전체 해제 API로 유지하고 StopListening에서 사용한다. 화면의 ResetSocketSelection과 목록 Close는 ClearSlotSelection을 호출한다. ReturnToSocketSelection은 미리보기 선택을 지우지 않는다. HandleInventoryItemClicked는 Overview에서 선택 정보를 갱신하며 Focused에서는 기존 후보 선택/재클릭 장착 흐름을 사용한다.

GetSelectedModulePresentation은 소켓 선택 여부와 독립적으로 선택 항목의 표시 데이터를 반환한다. SelectedSocketInfo의 연출 게이트는 Overview와 Focused에서 열린다. 기존 해칭 전환 중에는 이전 타이밍 규칙에 따라 최신 데이터를 보관한다. GetSelectedModulePresentation → SelectedSocketInfo.ApplyModulePresentation의 기존 단방향 View Binding을 사용한다. 주기 실행이나 비동기 로딩, 새 에셋 연결은 추가하지 않았다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 최신 선택 수명 규칙은 같은 모듈의 소켓 변경에서 보존, 전신샷 복귀와 다른 모듈 이동에서 해제다. SelectModulePhase와 NavigateModulePhase가 유효한 다른 Phase 요청을 받으면 이동을 시작하기 전에 ClearInventorySelection을 호출한다. 이 함수는 CommonListView_88.ClearSelection과 ViewModel.SelectInventoryItem(nullptr)을 함께 처리한다. InitializeModulePhases도 같은 정리를 사용한다. 이미 해제된 데이터에는 재통지를 만들지 않는다. GetSelectedModulePresentation의 기존 View Binding은 비표시 데이터를 받아 선택 카드를 숨긴다. SelectSlot, ClearSlotSelection의 소켓 단위 선택 보존은 유지한다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 최신 승인 범위는 모듈링크 호버의 인벤토리 선택 해제·해칭과 선택/장착 카드 블링크 퇴장이다. HandleModuleLinkHovered는 유효 링크의 호버 진입에서 ClearInventorySelection을 호출한다. UTerInventoryModuleLinkWidget의 bIconHovered는 클릭 선택과 독립적으로 OnSelectionChanged(bSelected || bIconHovered)를 전달한다. 버튼 입력 허용 여부는 기존 bSelected를 사용한다. 생성·해제 및 클릭 확정 시 잔여 호버 상태를 정리한다.

UTerInventorySocketWidget은 ApplyModulePresentation의 bVisible=false 및 SetPresentationEnabled(false)에서 HideModuleInfo를 통해 전체 카드 퇴장을 시작한다. BeginPresentationDismissal은 기존 WGA를 중지하고 이전 내용을 유지한 채 root opacity를 UI DeltaTime의 GetToggleBlink로 갱신한다. 종료 시 Hidden, opacity 1로 복구한다. 같은 퇴장 요청은 재시작하지 않으며 ShowModuleInfo가 새 표시를 받으면 기존 퇴장을 취소한다. NativeDestruct에서 퇴장 상태를 정리한다. 기존 역재생 완료 delegate는 제거했다. 새 타이머나 비동기 작업은 추가하지 않았다. 위젯 자체 NativeTick은 퇴장 플래그가 켜진 동안에만 opacity를 계산한다. 효과와 비용은 정적 검토이며 성능 수치는 측정하지 않았다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 최신 승인 범위는 하위 본문 왼쪽 패딩 8, C++ 위젯 생성의 WBP 이관, 세트 단계 제목 파란색이다.

- /Game/Ter/UI/FrontEnd/Inventory/WBP_InventorySetEffectLine: UserWidget 부모. RowRoot Overlay 아래 EffectText CommonTextBlock. CTS_ModuleInfo_P4, 자동 줄바꿈, OverlaySlot 왼쪽 패딩 8.
- WBP_InventoryModuleScanInfoWidget: TerInventoryModuleInfoWidget 부모 유지. Description_2 슬롯 왼쪽 패딩 8. SetEffectEntries DynamicEntryBox는 Vertical, EntryWidgetClass는 위 행 WBP. Description_3은 이름·참조를 유지하고 접음.
- EnsureSetEffectRows 네이티브 이벤트를 BP에서 override한다. GetNumEntries < RequiredCount 동안 CreateEntry를 호출해 부족한 행만 생성한다. C++ DuplicateObject/패널 자식 추가는 제거했다. 줄어든 행은 재사용하고 초과 본문은 접는다. Tick에서 생성하지 않는다.
- 기존 Equipment ViewModel → 정보 카드 ApplyModulePresentation 단방향 View Binding은 유지한다. 새 ViewModel 생성·할당은 없다. 사용자가 추가로 연결할 설정은 없다.
- TerGameEditor 빌드 성공(Saved/InventoryEffectRowsBuild.log). WBP 컴파일·저장 및 재실행 후 Vertical·클래스·패딩 8을 재확인했다. PIE 합성 데이터에서 6행 생성, 단계 제목 파란색, 효과 본문 충족 흰색/미충족 회색, 모든 행 패딩 8, 2행으로 감소 시 기존 6행 재사용·초과 행 접기를 확인했다.
- 첫 합성 검사 후 PIE 종료 시 TransBuffer가 실행 위젯을 참조하는 GC assertion으로 에디터가 종료됐다. 소스 원인으로 확정하지 않는다. 재실행 후 일반 인벤토리 열기·PIE 종료는 성공했다. 실제 포인터 및 모든 장비 조합 회귀 검사는 미실행이다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 사용자 승인 범위는 소켓 화면 Esc의 포커스 무관 전신샷 복귀다. UTerInventoryScreen::RequestInventoryBack_Implementation에서 ReturnToSocketSelection의 포커스 전환 전용 조기 반환을 제거했다. 기존 SelectModulePhase(None)과 ReturnClosing/Returning 경로로 복귀하며, Overview에서는 DeactivateWidget을 유지한다. 공개 ReturnToSocketSelection API 자체는 호환성을 위해 남겼다.

화면 내부는 기존 NativeOnPreviewKeyDown/CommonUI Back이 RequestInventoryBack을 호출한다. 게임 뷰포트로 키가 내려온 경우 ATerPlayerController::InputKey의 로컬 IE_Pressed Esc/B에서 등록된 ActiveInventoryScreen(기존 약참조)으로 같은 함수를 호출하고 입력을 소비한다. UI Preview의 Handled로 처리된 키는 컨트롤러로 내려가지 않으며 새 델리게이트·Tick·타이머는 없다. 기존 전환 입력 차단·휴식 종료 우선순위는 유지한다. 실제 연결된 WBP_InventoryScreen_refac 생성 클래스에 RequestInventoryBack BP override가 없음을 에디터에서 읽어 확인했다. C++ diff와 참조 경로만 검사했으며 새 바이너리/실제 키 입력은 미검증이다. 에셋·장착 로직·ViewModel·단방향 View Binding은 변경하지 않았다.

2026-11-11 KST, develop 649007e8a 미커밋 기준. 사용자 PIE 재확인에서 활성 Weapon 인벤토리 화면과 하위 UMG에 키보드 포커스가 없음을 확인했다. DLL은 이전 수정 소스보다 최신이었으며 RequestInventoryBack 직접 호출은 전신샷 복귀에 성공했다. 따라서 기존 PreviewKeyDown/PlayerController 경로만으로 포커스 이탈 시 Esc 전달을 보장할 수 없었다.

UTerInventoryScreen은 활성화 시 Slate PreEngine IInputProcessor를 등록하고 비활성화/파괴 시 해제한다. 엔진 입력 인터페이스가 필요한 이유는 CommonUI·뷰포트가 키를 소비하기 전 Esc/B를 받을 필요가 있기 때문이다. 명명된 TerInventoryScreenPrivate::FBackInputProcessor가 약참조 Screen, 활성 여부, 로컬 Slate 사용자와 에디터의 게임 컨텍스트를 검사한다. 에디터에서는 화면/하위 UI 포커스 또는 해당 PIE viewport의 HasFocus일 때만 처리한다. 에디터 다른 패널의 Esc는 소비하지 않는다. 반복 KeyDown은 소비하되 복귀를 재요청하지 않는다. 기존 RequestInventoryBack/도킹 복귀 경로와 컨트롤러 보조 경로는 유지한다. 프로세서 Tick은 엔진 인터페이스를 위한 빈 함수이며 폴링·검색·추가 타이머를 만들지 않았다.

TerInventoryBackInputTest.cpp의 Ter.UI.Inventory.BackInputRouting은 Editor automation 시작 시 기존 PIE가 정리되는 엔진 동작을 고려해 자체 PIE와 인벤토리를 연다. 진입 연출 초기화가 끝난 뒤 Character/Burst/Suget/Weapon에 차례로 진입하고 실제 Slate SetUserFocus 및 ProcessKeyDownEvent/ProcessKeyUpEvent로 검사한다. 함수 직접 호출로 Esc 결과를 대체하지 않는다. 소켓 목록, 인벤토리 목록, 비포커스 하단 버튼의 SViewport 잔류, 명시적 SViewport 포커스 네 경우를 구분한다. 기존 CommonUI 기본 Back Action 미지정 오류 한 건만 ExpectedError로 기록하며 전역 설정은 변경하지 않는다.

## 2026-11-11 — 현재 구현 위치와 코드 정리

기준 develop / 649007e8a, 미커밋 포함. 승인 범위는 사용자가 작업한 인벤토리 UI 코드의 동작 보존 정리다. 관리 컴포넌트·장착 권한 판정·플러그인·맵은 수정하지 않았다. 현재 에디터 연결은 거부돼 에셋 동적 참조는 검증하지 못했으며 에셋 삭제·저장은 수행하지 않았다. 기존 Old 폴더와 사용자 변경은 보존한다.

UTerInventoryPlayerWidget 구현은 Widget(수명/프레임 호출 순서), Navigation(8단계 도킹 상태), Presentation(입력/링크/호버), Sockets(소켓 데이터/목록/인디케이터), Equipment(장비 VM/선택/포커스), BodyLeaders(몸체 마스크/투영)로 분리했다. 새 UObject 클래스나 인터페이스·위젯 생성·공개 BP 이름 변경은 없다. 헤더 private 메서드를 상태 멤버보다 앞에 모아 한국어 구분 주석을 추가했고 Screen 입력 처리기 멤버도 함수 선언 뒤에 배치했다. 각 파일은 직접 사용하는 타입 헤더를 포함한다.

이전 파일 백업: Saved/Backups/InventoryUICleanup-20261111. Saved/InventoryUICleanupFunctionsBefore.json은 함수별 원본 해시와 새 위치다. Saved/VerifyInventoryUICleanup.cjs가 분리 전후 메서드 중복/누락과 본문 변경을 대조한다. 결과 Saved/InventoryUICleanupVerification.json: 67개 유지, 공백 제외 64개 동일. 변경 3개는 GetNavigationFocusTarget(Allman 중괄호), RegisterCollectionLeader(람다 제거), UpdateBodyLeaders(람다 제거/빈 컬렉션 조기 반환)다.

ReturnToSocketSelection은 UFUNCTION이 아니며 Source/Plugins C++ 전체에서 선언·정의 외 참조가 없었다. 현재 Back은 Screen.RequestInventoryBack → SelectModulePhase(None)이므로 이전 포커스 전용 중간 단계 함수를 삭제했다. 남아 있는 BP 프로퍼티는 C++ 사용 횟수가 적다는 이유로 제거하지 않았다.

성능 검토: UpdateBodyLeaders는 인벤토리의 NativeTick에서 호출된다. 기존에는 컬렉션 선이 0개여도 Pawn의 SkeletalMeshComponent 목록과 화면 지오메트리를 매 프레임 조회했다. 이제 무효 리드라인을 순서를 보존하며 정리한 뒤 빈 배열이면 LeaderCount=0으로 설정하고 반환한다. 아웃라인/선 외형 파라미터 갱신은 보존해 BP 편집값 변경을 계속 지원한다. CPU 조회 생략은 정적 확인이며 절감 시간이나 병목 여부는 측정하지 않았다. 새 캐시·풀·타이머는 추가하지 않았다. 소켓 항목은 기존처럼 전환 시 생성되는 데이터 UObject이며 UI 위젯 생성은 WBP가 소유한다.

직전 Esc 작업의 최종 빌드와 Ter.UI.Inventory.BackInputRouting 4상황 검사는 성공했고 사용자가 정상 확인했다. 로그는 Saved/InventoryBackRoutingBuild.log 및 Saved/InventoryBackRoutingResults.log다. 이번 정리 후에는 함수 대조와 참조/include·diff 검사만 수행했다. 빌드·PIE는 사용자 검증 단계다. 기존 Equipment ViewModel 및 ApplyModulePresentation 단방향 View Binding의 생성·할당·방향은 변경하지 않았으며 에디터에서 다시 연결할 항목은 없다.

## 2026-11-11 — 실제 부위 아이콘의 공통 원본

기준 develop / 649007e8a 미커밋. 최종 사용자 요구는 인벤토리 목록 및 모듈 정보 헤더에 실제 부위 그림을 넣는 것이다. 직전의 위젯별 EquipmentSlotIcons/ItemCategoryIcons 맵과 임시 SugetModule 표시 NativeTag는 미빌드·미저장 설정이었으며 정정 요청에 따라 제거했다. 두 화면의 원본을 기존 TerItemFragment_UI.Icon으로 통일했다.

1. 에디터 AssetRegistry의 TerItemDefinition 20개를 검사했다. 소비 아이템 DA_Elixir를 제외한 Equippable 19개를 대상으로 사전 계획과 원본 uasset 백업을 작성했다. 기존 UI Fragment 4개는 Icon만 교체했고, 나머지 15개에는 해당 Definition을 Outer로 갖는 UI Fragment만 추가했다. 기존 다른 Fragment 경로 목록과 SlotType을 전후 비교해 동일함을 확인했다. 장착 판정·능력·수치·태그는 변경하지 않았다.
2. 목록 UTerInventoryItemEntryWidget은 기존 VM.ItemInstance의 UI Fragment.Icon을 받는다. 소프트 참조, AssetManager 비동기 로딩, 세대/경로 검사, entry release/NativeDestruct 취소·브러시 복원을 유지한다. 새 위젯을 생성하지 않는다.
3. FTerInventoryModulePresentation.Icon을 추가하고 UTerEquipmentViewModel::MakeModulePresentation에서 기존 Item.Icon을 전달한다. 기존 GetEquippedModulePresentation/GetSelectedModulePresentation → 각 카드 ApplyModulePresentation 단방향 View Binding이 같은 아이콘을 전달한다. 새 ViewModel 생성·주입 변경은 없다.
4. UTerInventorySocketWidget은 기존 SocketIcon UImage를 참조해 ApplyModuleIcon으로 표시한다. UImage.SetBrushFromSoftTexture의 엔진 비동기 처리(약참조·요청 경로 검사·새 요청 취소)를 재사용한다. ResetModuleIcon은 SetBrushFromTexture(nullptr)로 스트리밍을 취소하고 Transient UPROPERTY 기본 브러시를 복원한다. 퇴장 블링크가 끝날 때만 아이콘을 복원하므로 이전 표시가 중간에 사라지지 않는다. 파괴 시에도 같은 정리를 거친다. 이 동작은 설치된 UE_5.8의 UImage 구현에서 확인했다.

실제 연결: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerModuleWidget.SocketIcon과 WBP_InventoryPlayerSocketWidget_refac.SocketIcon. 두 이미지의 현재 리소스가 M_Inventory_ModuleSocket인 것을 에디터/에셋 구조에서 확인했다. is_variable=false인 기존 WBP도 멤버 이름을 통한 참조 복원으로 지원한다. 기존 크기·배경·배치·스타일 머티리얼은 변경하지 않았다.

할당 결과: 부위 테스트 Head/Arm/Leg 3개, CharacterModule.Common 4개(T_SchoolGirlIcon), Weapon.Katana 2개 및 GreatSword 1개(기존 측면 텍스처), BurstModule 9개(기존 T_Inventory_Icon_Burst). Torso/Suget 실제 아이템 정의는 검사한 20개 중 없었다. 신규 게임플레이 아이템·스겟 슬롯/카테고리는 추가하지 않았다. 향후 아이템 정의 UI.Icon에 기존 Torso/Suget 텍스처를 지정하면 같은 경로를 사용한다.

계획 Saved/InventoryPartIconsPlan.json → 백업 Saved/Backups/InventoryPartIcons-20261111 → 실행/저장 기록 Saved/InventoryPartIconsApplied.json → 재조회 Saved/InventoryPartIconsVerified.json(19개) 순서로 진행했다. save_packages가 10초 도구 제한을 넘었지만 이후 생성된 완료 파일·저장 로그·19개 재조회로 완료를 확인했으며 동일 작업을 중복 실행하지 않았다. 소프트 아이콘 경로는 에셋에 저장했고 런타임 C++에는 텍스처 경로를 넣지 않았다.

검증은 에셋 할당·저장·재조회, 슬롯/다른 Fragment 보존, 소스 참조/diff 정적 검사다. 새 C++ 빌드와 PIE는 미실행이다. 새 FTerInventoryModulePresentation 멤버가 반영된 빌드 뒤 WBP 컴파일과 실제 두 정보 카드의 화면 확인이 남아 있다. 에디터만 열었으며 PIE는 실행하지 않았다. 새 Tick/텍스처 생성/렌더 패스는 추가하지 않았다.
## 2026-11-11 — 초기 소켓 선택 인계

기준 develop / 649007e8a 미커밋. 승인 범위는 모듈링크 아이콘 진입 시 첫 소켓 자동 선택이며 명시적 소켓 클릭 진입을 보존한다. 변경은 TerInventoryPlayerWidget.h, TerInventoryPlayerSockets.cpp, TerInventoryPlayerEquipment.cpp다.

RefreshModuleSocketList의 일회성 PendingHoverSocketIndex 소비를 SelectInitialModuleSocket으로 모았다. 우선순위는 명시적 PendingHoverSocketIndex → 아직 선택이 없으면 index 0이며, 이미 선택된 칸은 재설정하지 않는다. ShouldShowModuleSockets/bSocketListOpenRequested로 전환 완료 후에만 적용한다. 무기는 ShouldShowModuleSockets=false여서 기존 RefreshWeaponSelection 경로를 유지한다.

해당 ListView 엔트리를 얻을 수 있을 때만 SelectModuleSocket과 SetSelectedItem을 호출한다. 미생성 엔트리는 NavigateToIndex로 준비를 요청하고 PendingHoverSocketIndex를 유지한다. 기존 UpdatePendingSocketFocus가 목록 엔트리 준비 후 같은 함수를 재호출한다. 선택이 준비되기 전에 포커스 대기 플래그를 소모하지 않으며, 기존 SelectModuleSocket이 인벤토리 목록으로 포커스를 옮긴 경우 소켓 포커스로 덮어쓰지 않는다. 추가 Tick/타이머/위젯 생성은 없고 기존 대기 단계에서만 처리한다.

부위/소켓 선택은 기존 EquipmentViewModel.SelectSlot 및 GetEquippedModulePresentation 단방향 View Binding을 사용한다. 새 ViewModel 생성·주입/표시 데이터 바인딩 변경은 없다. InitializeModulePhases/SelectModulePhase/NavigateModulePhase의 예약 선택 초기화, Close의 포커스 대기 해제, 반복 진입과 마지막 목적지 경로를 정적으로 대조했다. 실제 컴파일·PIE 검증은 미실행이다.

## 2026-11-11 — 호버 종료와 아이템 행 이동 구조

기준 develop / 649007e8a, 미커밋 포함. 승인 범위는 호버 이탈 Off 연출과 아이템 목록 이동/최초 도미노다.

호버: PlaySocketEntriesClose를 Sockets.cpp로 추출해 기존 상세 복귀와 호버가 같은 PlaySocketClose/GetSocketCloseEndTime을 사용한다. 선택/장착 초기화가 포함된 PlayModuleSocketClose 전체를 호버에 호출하지 않는다. BeginModuleHoverClose는 활성 호버를 분리하고 종료 중 리스트·원래 변환·약참조 링크·잔여 시간을 ClosingModulePreviews(인라인 용량 3)에 기록한다. ListView가 기존 데이터 항목을 종료까지 유지한다. UpdateModuleHover의 기존 호스트 Tick에서 종료들을 갱신하고 종료 시에만 ResetModulePreviewList로 취소/숨김/원래 변환/항목 해제를 처리한다. 새 타이머는 없다.

빠른 전환은 이전 리스트 수명과 현재 리스트 수명을 분리한다. 닫히는 리스트에 재진입하면 CancelClosingModulePreview가 오래된 종료 상태를 제거한 뒤 새 항목/Open을 재생한다. 링크가 아닌 목록 영역으로 재진입한 경우에도 이탈 유예를 다시 걸어 이후 목록 이탈을 감지한다. ClearModuleHover는 활성/종료 중 리스트를 모두 정리한다. 기존 NativeDestruct/가시성/초기화 정리에 더해 MenuOwner.OnDeactivated에도 같은 정리를 연결했고 기존 RemoveAll(this)에서 해제한다. 도킹 인계는 기존 즉시 정리 경로를 유지한다.

아이템: UTerInventoryItemEntryWidget.NativeOnListItemObjectSet 끝에서 ReplayItemEntrance를 호출한다. 원래 렌더 Translation/Opacity를 보관하고 X-EntranceSlideDistance에서 시작한다. UI 레이아웃 슬롯은 바꾸지 않는다. 같은 GFrameCounter에 생성된 현재 표시 행들만 목록 인덱스로 순위를 계산한다. 이 순위는 첫 ticker 호출 때 한 번 계산하며 전체 아이템 절대 인덱스로 지연하지 않는다. 새 행 하나는 지연 0이다. 기본 16 Slate 단위, 이동 0.24초, 행 간격 0.04초, EAlphaBlendOption::CubicInOut이다. 설정은 해당 WBP Class Defaults에 노출했다.

재생 중에만 FTSTicker의 명명된 UObject delegate를 등록하고 완료 시 false를 반환해 제거한다. NativeOnEntryReleased/NativeDestruct/새 재생에서 RemoveTicker 및 원래 렌더 값을 복원한다. UObject 약참조 delegate여서 파괴된 위젯을 유지하지 않는다. 게임 pause 중에도 UI 시간으로 진행하며 디자인 타임에는 재생하지 않는다. 기존 아이콘 비동기 수명, ViewModel 주입, 이름·상태 View Binding과 텍스트 복호화는 그대로다. 새로운 위젯, 레이아웃, 텍스처, 머티리얼이나 자산 로딩은 없다.

성능 정적 검토: 종료 중 호버는 최대 세 미리보기 리스트를 기존 Tick에서 처리한다. 행의 순서 조회는 등장 준비 시 한 번이며, 이동 계산은 활성 ticker 동안만 수행한다. 완료된 행에는 반복 setter나 상시 NativeTick을 추가하지 않았다. 렌더 변환으로 움직여 레이아웃을 매 프레임 재구성하지 않는다. 측정한 성능 수치나 병목 판정은 없다.

현재 소스 및 설치된 UE_5.8의 FTSTicker/GetOwningListView/GetListItem/GetIndexForItem/AlphaToBlendOption API를 대조하고 diff 검사를 수행했다. 이번 변경의 C++ 빌드·PIE·실제 포인터 재현은 미실행이다. 에셋은 수정하지 않았으며 기존 WGA_Close 재사용과 새 native 기본값 외 사용자 필수 연결은 없다.

## 최초 목록 표시 시점 동기화

2026-11-11 KST, develop / 649007e8a 및 미커밋 변경 기준. 요청 범위는 인벤토리 첫 표시의 행별 등장 연출이다. TerInventoryScreen의 StartPlayerPresentation에서 기존 CommonListView_88에 첫 재생을 요청한다. 목록 갱신 완료를 기다리는 동안 리스트 렌더 불투명도를 보관하고 숨긴다. 현재 생성된 아이템 행을 목록 인덱스로 정렬한 뒤 0부터 시작하는 화면 내 순서로 각 행에 지연을 지정한다. 같은 프레임에 행이 생성돼야 한다는 제약은 첫 재생에 적용하지 않는다. 기존 행 ticker가 위치 이동과 불투명도를 처리하고, 목록 대기 상태는 소비 직후 또는 메뉴 비활성화·파괴 시 해제한다. 이후 신규 행의 기존 생성 경로와 MVVM 연결을 유지한다.

## 모듈 간 아이템 목록 전환

2026-11-11 KST, develop / 649007e8a 및 미커밋 변경 기준. 사용자 승인 범위는 모듈 전환 중 전체 인벤토리 노출 제거와 대상 목록의 순차 등장이다. RequestInventoryItemsEntrance는 오른쪽 CommonListView_88의 불투명도를 보관하고 가린다. DockStage가 Overview 또는 Focused로 정착하고, 대기 중인 다음 모듈이 없으며, 필요한 자동 소켓 선택과 UListView 갱신이 끝난 뒤 기존 행 애니메이션을 화면 순서대로 재생한다. 목록 클릭 및 장착 요청은 이 대기 중에 무시한다. 모듈 선택 간 이동은 NavigateModulePhase를 사용하고, 전신샷으로 돌아가는 도중 새 모듈이 대기 중이면 Overview 통지 없이 대상 모듈에 진입한다. VM에는 기존 소켓 해제와 후보 재계산을 유지하되 그 과정의 전체 목록은 렌더하지 않는다. 스겟의 기존 데이터 정책, View Binding 및 레이아웃은 유지한다. 비활성화·파괴 시 원래 불투명도를 복원한다.

2026-11-11 KST, develop / 649007e8a 및 미커밋 변경 기준. 목록 표시 요청, 행 정렬과 재생, 불투명도 복원은 TerInventoryPlayerEquipment.cpp에 있다. 전환 중 요청은 NavigateModulePhase에서 목적지만 갱신한다. 행의 지연은 TOptional 값 하나로 관리하며 지정값이 없으면 기존 생성 프레임 방식으로 계산한다.

## 공통 모듈 엔트리 재연결

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 승인 범위는 직전 선택 스타일 원복과 이름·구조 변경 이후 연결 복구다. 대상 폴더는 /Game/Ter/UI/FrontEnd/Inventory. WBP_ModuleEntry는 TerInventoryItemEntryWidget 기반이며 WBP_ModuleEntry_Inventory와 WBP_ModuleInfoWidget 내부에 배치된다. WBP_ModuleInfoWidget의 기존 WBP_ModuleInfo 효과 본문을 유지한다. UTerInventoryItemEntryWidget과 UTerInventorySocketWidget은 자기 트리의 직접 바인딩을 먼저 사용하고 필요한 경우 초기화 때 내부 공통 엔트리의 이름과 아이콘을 연결한다.

WBP_ModuleEntry_Inventory RefreshItemStyle의 이미지 대상은 내부 엔트리의 SocketBarBackground다. WBP_ModuleEntry의 자기 자신을 숨기던 브래킷 분기만 제거했다. WBP_ModuleInfoWidget SetItemInstance의 SetText와 아이콘 대상은 공통 헤더의 기존 TextBlock과 Image에 연결했다. WGA_Selected와 WGA_Unselected는 HeaderBack → HeaderOverlay, SocketName → 내부 공통 엔트리로 대상만 변경했다. GUID와 기존 트랙·키는 그대로다.

기존 목록 행의 Manual TerItemEntryViewModel 및 DisplayName/bEquipped → ApplyItemName/ApplyEquippedState 단방향 연결을 확인했다. WBP_InventoryWidget의 CreateInstance TerEquipmentViewModel은 목록 및 장착·선택 정보 카드를 기존 방향으로 갱신한다. 원래 T_SelectionBar 브러시·스케일을 복원했고 글로우 참조가 없는 것을 확인한 뒤 신규 머티리얼을 제거했다. 백업은 Saved/Backups/InventoryRewire-20261112다.

## 장착·선택 카드 색

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 승인 범위는 장착 카드 파랑과 선택 카드 초록이다. UTerInventoryPlayerWidget::NativeConstruct에서 카드별 팔레트를 UTerInventorySocketWidget::SetCardColors에 전달한다. 현재 WBP_ModuleInfoWidget의 공통 WBP_ModuleEntry 헤더 SocketBarBackground와 본문 InfoBackground에 이미 할당된 배경 머티리얼의 MID만 설정한다. MVVM, 레이아웃, 선택 브래킷, 애니메이션 연결은 보존한다. 프레임별 설정 및 새 에셋 로딩을 추가하지 않는다.

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 사용자 승인 범위는 아래 카드의 실제 장착 상태 색 전환과 목록 팔레트 일치다. FTerInventoryModulePresentation.bEquipped는 ItemEntry VM에서 가져온다. 기존 단방향 View Binding이 ApplyModulePresentation으로 전달한다. 카드가 공유하는 WBP_ModuleEntry의 RefreshItemStyle을 호출하고, 그 Dot Color를 본문 MID에 복사한다. 두 엔트리 WBP의 EquippedColor와 SelectedColor 기본값이 각각 동일함을 확인했다. 상태가 유지되는 갱신에서는 재질 값을 다시 쓰지 않는다.

## 하단 모듈 아이콘과 키 설정

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 승인 범위는 하단 모듈 아이콘 호버 해칭과 옵션에서 수정할 수 있는 이전/다음 입력이다. TerInventoryPlayerPresentation은 네 PhaseButton의 OnHovered와 OnUnhovered 및 페이즈 변경에서 PhaseIcon의 기존 Selected 파라미터를 갱신한다. 클릭/선택과 호버는 동일 MID를 사용하며 게임플레이 데이터는 변경하지 않는다.

DefaultInput.ini에 /Game/Ter/UI/FrontEnd/Inventory/Input/IMC_InventoryNavigation을 사용자 프로필 등록 전용으로 추가했다. bAddImmediately=False이고 경로는 기존 UI 쿠킹 범위 안에 있다. 키 설정 행 이름은 InventoryPreviousModule, InventoryNextModule이다. 각각 Q/L1, E/R1을 같은 사용자 매핑의 슬롯으로 등록한다. UTerInventoryScreen의 활성 메뉴 입력 처리기가 현재 로컬 플레이어의 실제 프로필 키를 읽고 CycleModulePhase로 전달한다. 포커스 검사는 기존 뒤로 가기와 동일하며, 연타 반복은 소비하고 한 번만 실행한다. 기존 옵션 코드와 충돌 정책은 유지한다.

## 인벤토리 하단 확인·뒤로 키 안내

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 사용자 승인 범위는 메인 메뉴 형식의 키 글리프와 페이즈별 문구다. /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryWidget의 Ver_Padding에 InventoryKeyHints 행을 배치했다. InventoryConfirmHint와 InventoryBackHint는 /Game/Ter/UI/FrontEnd/Common/WBP_KeyHint를 인스턴스로 사용한다. Confirm/Back 아이콘 소스 및 디바이스 변경 처리에는 기존 CommonInput 및 UI Client 번들을 재사용한다.

TerInventoryPlayerWidget은 OnModulePhaseChanged에서 문구를 갱신한다. TerInventoryScreen은 기존 Slate Accept 판정을 사용하며, 목록에 포커스가 있고 선택된 행이 있을 때만 HandleInventoryItemConfirm으로 전달한다. 전신샷은 기존 아이템 선택, 상세는 기존 EquipSelectedInventoryItem 검증을 사용한다. 진입/전환 중과 반복 입력은 장착을 실행하지 않는다. 레이아웃은 WBP에 저장돼 있고 MVVM 배선은 변경하지 않았다. 백업은 Saved/Backups/InventoryKeyHints-20261112다.

## 소켓과 인벤토리 방향키 이동

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 사용자 승인 범위는 방향키로 소켓/인벤토리 이동과 하단 키 안내다. UTerInventoryScreen의 기존 활성 메뉴 입력 처리기에서 방향키와 D-pad를 분기한다. MoveSocketSelection은 SelectModuleSocket 또는 기존 무기 링크 클릭 흐름을 사용한다. MoveInventorySelection은 Slate 단일 선택과 스크롤을 이동시키고 선택 아이템 정보를 갱신한다. 상하 이동으로 장착하지 않는다. CommonInput의 입력 방식 변경 알림으로 WBP의 두 WidgetSwitcher를 갱신한다.

WBP_InventoryWidget.InventoryKeyHints에 InventorySocketMoveHint/InventoryItemMoveHint를 배치했다. 각 Switcher는 인덱스 0에 기존 키보드 방향 이미지, 1에 기존 패드 방향 이미지가 있다. 새 텍스처, MVVM 연결 및 설정 변경은 없다. 백업은 Saved/Backups/InventoryDirectionHints-20261112다.

## 모듈 링크 좌우 버튼의 키 이미지

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 사용자 승인 범위는 모듈 링크 양옆 버튼의 키 텍스처다. WBP_InventoryWidget의 Button_105와 Button_1에 기존 WBP_KeyHint를 각각 InventoryPreviousModuleHint, InventoryNextModuleHint로 배치했다. 기존 부등호 텍스트를 참조하는 그래프·애니메이션이 없음을 확인했다. 버튼의 클릭 델리게이트와 기존 스타일은 유지한다.

UTerKeyHintWidget에 사용자 프로필 키 표시를 선택적으로 추가했다. TerInventoryNavigation의 PreviousMapping/NextMapping 식별자를 화면 입력과 두 힌트가 공유한다. 사용자 프로필에서 장치에 맞는 가장 앞 슬롯의 유효 키를 선택해 기존 글리프 해석과 비동기 로딩을 사용한다. 텍스처가 없는 키에는 기존 텍스트 위젯을 사용한다. 입력 장치 변경·매핑 재생성·메뉴 재활성화에서 표시를 갱신한다. 기존 Confirm/Back과 액션 조회 경로는 그대로다. 백업은 Saved/Backups/InventoryModuleButtonHints-20261112에 있다.

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. UTerKeyHintWidget::ApplyActionIcon의 지역 변수 Slot이 UWidget::Slot을 가려 MSVC C4458이 발생했다. 지역 변수만 MappingSlot으로 변경했다.

## 전신샷 방향키 모듈 선택

2026-11-12 KST, develop / 649007e8a 및 미커밋 변경 기준. 승인 범위는 전신샷에서 네 방향키의 모듈 선택이다. 메뉴 입력 분기는 전신샷 MoveOverviewModuleSelection을 먼저 호출한다. 실제 링크 버튼의 사용자 포커스로 현재 선택을 찾고 표시 가능한 링크 순서로 이동한다. SetNavigationHighlighted는 별도 해칭 상태이며 페이즈 변경과 해제 시 정리한다. 상세 진입은 기존 버튼 확인 입력이다. InventoryItemMoveGlyph 슬롯 2/3에 기존 키보드/패드 네 방향 텍스처를 저장하고 전신샷에서 사용한다. 슬롯 0/1은 기존 상세 안내다. 백업은 Saved/Backups/InventoryOverviewNavigation-20261112다.
## 하단 키 안내 버튼화

2026-11-12 KST, develop / 6722f3dfa 및 미커밋 변경 기준.

사용자 승인 범위: 인벤토리 하단 키 텍스처의 버튼화와 패드 연결 안내. 변경 대상은 TerInventoryPlayerWidget.h, TerInventoryPlayerPresentation.cpp, /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryWidget이다. 공용 키 힌트 클래스와 다른 메뉴는 변경하지 않았다.

WBP에 InventoryConfirmButton/InventoryBackButton과 방향별 버튼 6개를 추가했다. BindWidgetOptional로 연결하고 BindKeyHintButtons/UnbindKeyHintButtons에서 델리게이트 수명을 관리한다. 클릭은 기존 MoveOverviewModuleSelection, MoveSocketSelection, MoveInventorySelection, HandleInventoryItemConfirm, RequestInventoryBack을 사용한다. 확인 버튼은 전신샷의 실제 링크 포커스를 찾아 HandleModuleLinkClicked를 호출하고 상세에서는 기존 아이템 확인 경로를 사용한다. 버튼 IsFocusable=false로 기존 선택을 유지한다. 방향 Switcher의 이미지·장치 전환은 유지하며 투명 버튼을 WBP Overlay/Box로 겹쳤다. 상세에서는 네 방향 안내의 좌우 버튼을 숨기고 세로 영역을 채운다. HitTestInvisible 부모를 SelfHitTestInvisible로 바꿔 클릭을 허용했다.

추가 Tick, 동기 로딩, 런타임 위젯 생성은 없다. 기존 MVVM 연결은 변경하지 않았다. IMC의 DefaultKeyMappings에서 Q/Gamepad_LeftShoulder, E/Gamepad_RightShoulder를 확인했다. 백업: Saved/Backups/InventoryHintButtons-20261112. C++ 빌드·PIE는 미실행이다.


## 공통 키 힌트의 디자이너 구조 이전

2026-11-12 KST, develop / 6722f3dfa 및 미커밋 변경 기준.

승인 범위는 WBP_KeyHint의 C++ 구조 생성 제거와 WBP 이전이다. 별도 사용자 확인에서 사망 화면 RespawnKeyHint 한 개의 WBP 교체도 승인받았다. 공유 메뉴 로직과 다른 사망 화면 요소는 수정하지 않았다.

TerKeyHintWidget.cpp/h에서 RebuildWidget 오버라이드, ConstructWidget, bUsesNativeLayout, WidgetTree·HorizontalBox 관련 include를 제거했다. BindWidgetOptional KeyIcon/KeyLabel 이름·타입과 기존 공개 표시 속성을 유지했다. NativePreConstruct는 KeyLabel이 있는 공통 힌트에서 LabelTextStyle/Label/IconSize를 적용한다. KeyLabel이 없는 기존 WBP_InteractionKeyHint의 독자 레이아웃에는 크기 적용을 추가하지 않았다. ApplyIcon/ApplyActionIcon의 이미지 갱신마다 크기를 반복 설정하던 코드는 제거했다. 새 Tick·런타임 위젯 생성·동기 로딩은 추가하지 않았다.

WBP_KeyHint에 KeyHintRow → KeyIcon/KeyLabel을 저장했다. 초기 루트 생성 중 발생한 WidgetVariableNameToGuidMap ensure는 최종 GUID 맵 등록 후 재컴파일로 해소했다. 최종 트리 3개 모두 GUID가 있고 두 WBP 재컴파일은 BS_UP_TO_DATE다. WBP_DeathScreen의 RespawnKeyHint를 WBP_KeyHint_C로 교체하면서 기존 슬롯 객체·설정과 위젯 GUID 맵, 모든 애니메이션 바인딩을 비교·보존했다. EventGraph는 기존 24 노드/22 연결이다. 백업은 Saved/Backups/KeyHintDesigner-20261112. C++ 빌드 및 PIE는 미실행이다.


## 공용 KeyHint 버튼과 메뉴 연결

2026-11-12 KST, develop / 6722f3dfa 및 미커밋 변경 기준.

사용자 승인 범위는 퍼즈·옵션 등 KeyHint의 공용 위젯 통일과 KeyHint 내부 버튼 추가 및 사용처 연결이다. WBP_KeyHint를 이미 참조하는 퍼즈/옵션/시스템/저장 슬롯/확인창을 조사하고 설정 스냅샷 비교 후 재컴파일·저장했다. 이어 공용 KeyHintButton을 디자이너 루트로 추가했으며 구조 생성 코드는 추가하지 않았다.

UTerKeyHintWidget에 BlueprintAssignable OnClicked, BlueprintCallable SetClickTarget(UButton*), BindWidgetOptional KeyHintButton과 약한 ClickTarget 참조를 추가했다. 내부 클릭은 대상 버튼의 활성/표시 상태를 검사한 뒤 기존 OnClicked를 실행하거나, 미지정 시 공용 OnClicked를 방송한다. Construct/Destruct에서 내부 델리게이트 등록·해제와 약한 참조 해제를 수행한다. 기본 Visibility 및 메뉴 인스턴스를 SelfHitTestInvisible로 바꿔 내부 버튼 클릭을 허용했다. 상호작용 HUD 전용 위젯과 사망 화면 동작은 이번 버튼 작업에서 수정하지 않았다.

옵션·확인창·인벤토리의 기존 버튼은 입력 포커스·스타일·기존 BP 연결을 위해 유지하고 SetClickTarget으로 연결했다. 옵션의 하단 ConfirmHint는 화면 변경 ConfirmButton과 다른 안내이므로 별도 HandleKeyHintConfirm이 현재 선택 버튼/체크박스, 카테고리 진입, 화면 확인을 처리한다. RebindCancelHint는 Optional 바인딩과 CancelRebind 델리게이트를 추가했다. 퍼즈/시스템/저장 슬롯의 독립 힌트는 부모의 기존 선택·뒤로 동작에 등록/해제한다. 부모 확인 처리에서 활성 화면·자식 창·진행 중 상태를 검사한다.

추가 Tick/동기 로딩/런타임 구조 생성은 없다. 백업과 메뉴 속성 스냅샷: Saved/Backups/MenuKeyHintUnify-20261112. WBP_KeyHint/Options/SystemMenu/InventoryWidget는 컴파일 BS_UP_TO_DATE, PauseMenu/SaveSlotPopup/ConfirmDialog는 BS_UP_TO_DATE_WITH_WARNINGS로 저장됐다. C++ 빌드와 PIE는 미실행이다.

