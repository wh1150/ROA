## 2026-11-14 23:19 KST · 모듈 정보 생성 오류 수정

기준 develop / 3af4e63d8 및 미커밋 변경. WBP_ModuleInfo의 Construct에 남은 이전 MarkerNameText_4 색상 설정 노드가 새 레이아웃에서 None을 읽고 있었다. 이전 색상 설정 두 개와 연결용/미사용 getter 세 개를 제거했다. 색상은 기존 ModuleInfoData View Binding과 BP 편집 속성이 계속 담당한다. WBP 컴파일·저장 후 L_HUDTest PIE에서 인벤토리 진입, 엘리 진입, 닫기·재진입을 확인했으며 두 정보 카드의 MVVM View가 존재하고 해당 런타임 오류는 0건이었다. 별도 에디터 설정은 필요 없다. C++ 변경은 없으므로 이번에는 WBP 컴파일로 검증했다.

## 2026-11-14 · 관련 코드 정리

기준 develop / 3af4e63d8 및 미커밋 변경. 공통 효과 행의 텍스트·아이콘·표시 상태 갱신을 UpdateAppearance 한 곳으로 모았고, 동적 행을 쓰는 현재 카드에서 이전 텍스트형 위젯을 반복 조회하던 경로를 줄였다. 소켓 위젯 종료 시 예약 애니메이션과 라벨 연출을 취소하며 장비 슬롯의 FieldNotify 구독과 MVVM 소스를 해제한다. 런타임 소켓/카드 ViewModel 참조에는 NonTransactional을 지정해 Undo가 런타임 데이터 참조를 보관하는 경로를 줄였다. 사용자가 조정한 WBP 색상은 각 Class Defaults에서 계속 편집한다.

## 2026-11-14 · 효과 분류와 독립 색상

기준 develop / 3af4e63d8 및 미커밋 변경. 새 세로 카드의 일반효과, 세트효과, 특수효과와 WattInfo를 연결한다. 색상 설정 위치는 /Game/Ter/UI/FrontEnd/Inventory/WBP_ModuleInfo의 Class Defaults → Inventory → Module Info이다. Headers에서 Normal Header Color, Set Header Color, Special Header Color, Watt Text Color를 조정한다. Rows의 Normal Effect Style, Active Set Effect Style, Progress Set Effect Style, Special Effect Style에는 Text Color와 Icon Color가 각각 있다. 세트 단계 행은 아이콘을 숨긴다. 비활성 세트 효과는 Progress Set Effect Style의 회색 Text Color와 초록 Icon Color를 사용하며, 미충족 단계 제목은 Progress Set Stage Text Color에서 따로 조정한다. 특수효과 이름은 아이템 정의의 UI Fragment → Special Effect Name에서 지정하며 비어 있으면 아이템 이름을 사용한다. WattInfo는 35W처럼 표시하고 모듈 이름에는 전력을 넣지 않는다.

소켓 배경색은 /Game/Ter/UI/FrontEnd/Inventory/WBP_ModuleSocketEntry → Class Defaults → Socket → Colors에서 조정한다. Selected Background Color가 장착색보다 우선하고, Equipped Background Color는 장착된 미선택 소켓, Empty Background Color는 빈 미선택 소켓에 적용된다. 기존 소켓 아이콘과 라벨 색은 별도로 유지한다. WBP의 Manual 소스 SocketStyle.BackgroundColor가 MainSocketEmpty_1.BrushColor로 연결된다.

## 2026-11-14 · 새 인벤토리 레이아웃 연결

기준 develop / 3af4e63d8 및 미커밋 변경. 기존 장비 View Binding으로 목록, 장착 카드, 선택 카드, 전력 텍스트를 갱신한다. 각 카드의 일반 효과, 세트 효과, 설명은 새 세로 영역에 표시된다. 에디터에서 `WBP_ModuleInfo`의 두 Dynamic Entry Box가 사용하는 `WBP_ModuleInfoLineEntry`를 수정하면 양쪽 카드에 같은 행 디자인이 적용된다. PIE에서 모듈 링크를 눌러 소켓을 전환하고, 일반 모듈과 세트 모듈을 선택해 비교 카드와 전력 표시를 확인한다.

## 2026-11-14 · 분리 전력 위젯 연결

기준: develop / a15a9fbf3 + 미커밋 변경.

분리한 /Game/Ter/UI/FrontEnd/Inventory/WBP_ElectronicGauge를 전력 전용 UTerElectronicGaugeWidget에 연결한다. 인벤토리는 WBP_ElectronicGauge 참조로 내부 PowerUsageBar에 접근하고 같은 TerEquipmentViewModel을 수동 주입한다. 전력 텍스트와 색상은 자식 WBP의 단방향 View Binding으로 표시한다. 기존 인벤토리 PowerPerSegment/PowerFillDuration/PowerFillCurve 설정은 유지한다. 사용자는 기존처럼 인벤토리를 열고 소켓/아이템을 선택하면 된다. 필수 추가 수동 설정은 도구 적용 후 없다. 테스트: 첫 진입의 실제 전력, 아이템 선택 프리뷰, 동일 전력 복귀, 해제/재장착, 닫고 다시 열기를 확인한다.

## 2026-11-13 · KeyHint 설명 문구 숨김 수정

기준: develop / d1ec829fa + 미커밋 변경.

사용자가 수정한 InventoryModuleLeft/Right의 Label 이전/다음을 보존한다. UTerKeyHintWidget::ApplyIcon에서 KeyText가 없는 경우 KeyLabel을 키 이름 폴백으로 사용하면서 텍스처 로드 시 Collapsed로 숨기던 원인을 수정했다. Label이 있으면 KeyLabel은 설명 표시를 유지하고, Label이 비어 있을 때만 기존 폴백을 사용한다. WBP 레이아웃/문구/매핑은 변경하지 않는다. 새 로딩·Tick·객체 생성은 없다. 빌드 및 PIE 확인 진행 중.

## 2026-11-13 · 새 이전/다음 부위 KeyHint 연결

기준: develop / d1ec829fa + 미커밋 변경.

InventoryModuleLeft/Right를 BindWidgetOptional로 연결했다. 기존 InventoryPreviousModule/InventoryNextModule 사용자 키 매핑을 공유하여 기본 Q/E, 패드 L1/R1 및 사용자 재매핑을 표시한다. OnClicked는 기존 SelectPreviousModules/SelectNextModules에 연결하며 생성 시 중복 등록 방지, 종료 시 해제를 수행한다. 기존 ModuleTabRow의 버튼도 유지한다. WBP_InventoryWidget의 두 새 KeyHint에 이전 부위/다음 부위 문구와 TabPrevious/TabNext 유형을 도구로 저장했다. 공용 WBP_KeyHint 구조와 MVVM은 변경하지 않았다. 필수 수동 에디터 작업은 없다. WBP 컴파일 오류0 및 저장, TerGameEditor 빌드 성공. PIE에서 새 위젯의 이전 부위/다음 부위 문구, keyboard_q/keyboard_e 텍스처와 버튼 클릭 경로를 확인했다. 오른쪽 클릭으로 None→Character, 왼쪽 클릭으로 Character→Suget, 오른쪽으로 Suget→Character 전환을 확인했다. 실제 패드 입력 및 옵션 재매핑 조작은 이번에 실행하지 않았으며 기존 연결을 공유한다.

## 2026-11-13 · 동일 전력 복귀 프리뷰 수정

기준: develop / c35e48fa9 + 미커밋 변경.

실제 사용량과 목표 예상량이 같아져도 표시 예상량의 보간이 끝날 때까지 프리뷰를 유지한다. 실제 바는 UsedPower에 고정하고, PowerPreviewColor는 전력 차이가 0인 재목표에서 갱신하지 않아 기존 회색/초록색을 유지한다. 이동 종료 시 PreviewPercent=-1로 복귀한다. 기존 인벤토리 레이아웃과 MVVM 연결은 유지하며 새 Tick/로딩은 없다. 이전 렌더링 문제는 전용 머티리얼의 Size/Gap/Preview/DeltaColor 입력 누락을 확인하여 복구하고 저장했다. 이전 파라미터 수치 검증은 화면 렌더링 검증과 다르다. 빌드 성공. PIE 재현 프레임 기록(Saved/PowerPreviewReturnVerification.json)에서 실제 fill0.35 고정, preview0.7→0.35 중간값·단조감소·회색유지·종료시 비활성 5항목 통과했다. 화면 캡처 도구가 UMG를 포함하지 않아 렌더링 화면 확인은 미완료다. 카메라 연결 요청으로 작업을 전환했다.

## 2026-11-13 · 교체 예상 전력과 상태 색상

기준: develop / c35e48fa9 + 미커밋 변경.

검증(2026-11-13): TerGameEditor 최종 빌드 성공, WBP_InventoryWidget 컴파일 오류 0 및 저장. PIE에서 증가 0→35 회색, 이동 예상 70→35 초록색, 105/100 초과 전체 빨강 및 실제 장착 거부, 선택 해제 70 복귀, 79/80/100/101 경계 색상을 확인했다. 일시적으로 VM 사용량을 변경한 경계 테스트와 실제 장착/이동 테스트를 구분한다. 프레임 기록은 70→79→99→105 및 복귀 105→96→76→70으로 증가/감소 중간값과 단조 보간을 확인했다(Saved/PowerPreviewVerification.json). 테스트 PIE는 종료했다. 최종 빌드 후 후속 PIE에서 동일 아이템/동일 전력의 PreviewPercent=-1(프리뷰 비활성)을 확인했다. VM 최대치를 임시로 1000으로 설정하여 100칸·갭0을 확인하고 실제 최대치100으로 복구했다. View Binding: VM GetDisplayedPowerText→UsedPowerText.Text, GetPowerTextColor→UsedPowerText.ColorAndOpacity, GetPowerBudgetColor→MaxPowerText/PowerSeparatorText.ColorAndOpacity 모두 단방향이다. 기존 VM 생성/할당과 MaxPower 숫자 바인딩은 유지한다. 관련 에디터 설정은 도구로 반영했으므로 필수 수동 작업은 없다.

선택한 모듈을 소켓에 장착/이동했을 때의 예상 전력과 실제 전력 사이를 게이지와 숫자가 보간한다. 증가분/숫자는 회색, 감소분/숫자는 초록색이다. 기본 전력 상태는 80% 미만 흰색, 80~100% 주황색, 초과 빨간색이다. 초과 프리뷰는 게이지 전체와 전력 숫자 전체가 빨간색이며 실제 장착 제한은 변경하지 않는다. VM 기본값 Equipment > Power에서 색상과 PowerWarningRatio를 조절하고, WBP 클래스 기본값 Inventory > Power에서 보간 시간/커브를 조절한다. WBP에는 새 위젯을 생성하지 않는다. 선택 해제 시 실제 사용량으로 복귀한다.

## 2026-11-13 · 전력 게이지 칸 수와 자동 갭

기준: develop / c35e48fa9 + 미커밋 변경.

전력 게이지는 최대 전력 ÷ PowerPerSegment(기본 10)을 올림하여 1~100칸으로 표시한다. 최대 전력 600이면 60칸이다. WBP_InventoryWidget 클래스 기본값 Inventory > Power에서 PowerPerSegment를 조절한다. PowerUsageBar의 SegmentGap은 기본 갭, MinSegmentWidth는 갭 축소 기준(기본 4 논리 픽셀)이다. 칸 본체가 이보다 좁아지기 전에 갭을 줄이며, 갭이 0이어도 공간이 부족하면 칸 자체가 작아진다. 100칸 상한 때문에 전력 최대치가 1000을 넘으면 한 칸은 10보다 큰 전력을 나타낸다. 테스트: 인벤 진입, 전력 변경 시 기존 보간, 최대 전력 600/1000의 60/100칸, 좁은 위젯에서 갭 축소를 확인한다.

# 인벤토리 View Bindings

## 2026-11-13 · 전력 게이지 채움 보간

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 전력 게이지의 채움이 현재 비율에서 새 비율까지 보간된다. `WBP_InventoryWidget` Class Defaults의 `Inventory > Power`에서 `Power Fill Duration`(초)과 `Power Fill Curve`(시간·진행도 0~1)를 조절한다. 시간 0은 즉시 이동이다.

## 2026-11-13 · 일렉트로닉 게이지 교체

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. `WBP_InventoryWidget`의 `PowerUsageBar`는 읽기 전용 `WBP_StepSlider`다. 장착·해제 후 사용 전력 숫자와 채워진 칸 수가 함께 갱신되는지 확인한다.

## 2026-11-13 · 공용 KeyHint 방향 유형

후속 빌드에서 발생한 C4458은 방향 클릭 함수의 지역 변수 이름을 `CursorScreenPosition`으로 바꿔 수정했다. 수정 후 Rider에서 다시 빌드한다.

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 인벤토리 하단에 `WBP_KeyHint` 두 개를 직접 배치했다. 전신샷에서는 전체, 상세 화면에서는 좌우와 상하를 표시한다.

퍼즈 메뉴나 다른 화면에서는 `/Game/Ter/UI/FrontEnd/Common/WBP_KeyHint`를 Designer에 필요한 수만큼 배치하고 인스턴스의 `Hint`에서 상하·좌우·전체·상·하·좌·우를 선택한다. 문구는 `Label`로 지정한다. 방향별 동작은 `OnDirectionClicked`의 `Direction`에 연결한다. 묶음 방향은 아이콘의 해당 부분을 클릭하면 방향을 전달한다. ViewModel이나 View Binding 추가는 필요 없다.

TerGameEditor 빌드와 에디터 재시작 후 인벤토리에서 전신샷 네 방향, 상세 화면 좌우 소켓 이동과 상하 목록 이동을 확인한다. 패드로 입력 장치를 바꿔 D-pad 표시와 기존 선택·뒤로 동작을 확인한다. 현재 인벤토리 WBP의 컴파일과 저장을 확인했다. 새 C++ 빌드와 PIE는 미실행이다.

## 2026-11-13 · 변경된 인벤토리 레이아웃 연결

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 사용자 요청으로 새 `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryWidget` 레이아웃의 C++과 View Binding 이름을 맞췄다. 레이아웃을 작업하던 위젯의 편집 내용과 매핑을 함께 저장했다.

- `TerEquipmentViewModel.GetInventoryListItems` → `InventoryList.Set List Items`.
- `GetEquippedModulePresentation` / `GetSelectedModulePresentation` → `EquippedModuleInfo` / `SelectedModuleInfo`의 Apply Module Presentation.
- `UsedPower` / `MaxPower` → `UsedPowerText` / `MaxPowerText`. 기존 변환으로 숫자를 텍스트에 표시한다. 같은 값으로 계산한 사용 비율을 `PowerUsageBar.Percent`에 전달한다.
- 이전·다음 탭은 `InventoryPreviousModuleHint`와 `InventoryNextModuleHint` 자체의 버튼 이벤트를 사용한다. 버스트 호버 목록 이름은 `BurstModulePreviewList`다.

BP 컴파일은 오류·경고 0이다. Rider에서 TerGameEditor를 빌드한 뒤 PIE에서 인벤토리 아이템 클릭, 장착 및 선택 정보, 전력 표시, 이전·다음 탭 클릭과 Esc를 확인한다. 별도 수동 연결은 없다. 아래는 이전 레이아웃의 기록이다.

WBP_InventoryPlayerWidget_Refac > View Bindings에서 아래 연결을 편집한다.
- TerEquipmentViewModel.GetInventoryListItems -> CommonListView_88.Set List Items.
- GetEquippedModulePresentation -> EquipedSocketInfo.Apply Module Presentation.
- GetSelectedModulePresentation -> SelectedSocketInfo.Apply Module Presentation.

인벤 항목 WBP_InventoryPlayerModuleWidget의 부모는 TerInventoryItemEntryWidget이다.
전달받은 TerItemEntryViewModel을 Manual 소스로 주입하고,
View Bindings의 DisplayName -> Apply Item Name으로 이름·복호화를 표시한다.
항목 입력은 기존 PlayerWidget이 처리하며 실제 장착 요청은 EquipmentViewModel에 전달한다.

두 정보 패널의 데이터는 이름·설명·성능·표시 여부를 묶어 전달한다.
Apply Module Presentation은 바인딩의 표시 목적지로 기존 복호화와 BP 등장 연출을 재사용한다.
정보 문구 변경은 부모 C++가 직접 추적하지 않는다.
빈 소켓 문구는 TerEquipmentViewModel의 EmptyModuleName/EmptyModuleDescription에서 관리한다.
선택 상태는 ViewModel이 소유한다. 소켓 확정 전 숨김, 소켓 확정 후 장착 정보,
인벤 항목 클릭/확정 후 선택 정보, Back에서 선택 정보를 숨긴다.

위젯 트리·레이아웃·애니메이션 에셋은 유지한다. 고정 제목/조작 기호는 게임 데이터 바인딩 대상이 아니다.

## 모듈 정보 표시 형식

정보 패널 이름은 `모듈명 (35W)` 형식이다. 전력은 원본 Info_PowerCost 행의 실제 값이다.
인벤 목록 이름과 원본 아이템/InfoRows/InfoText는 유지한다.
설명이 이름과 같으면 중복 설명을 비우고, 다른 실제 설명은 유지한다.
[장착 부위]/슬롯 종류/[장비 정보]/소모 전력 행은 정보 패널 본문에서 생략한다.
장비 개별 효과와 세트 효과의 상위·단계별 제목/내용은 유지한다.
표시 가공은 TerEquipmentViewModel.MakeModulePresentation에서만 수행한다.

## 선택 후 장착 입력

인벤 항목의 첫 클릭은 SelectedModuleInfo의 미리보기만 갱신한다.
같은 항목을 다시 클릭하면 장착을 요청한다. 다른 항목을 클릭하면 선택만 옮긴다.
초록 선택과 파랑 장착 상태는 분리되며 파랑은 실제 장착 데이터로만 갱신한다.
Back/소켓 변경 시 기존 선택 초기화 경로를 유지한다.
빈 설명 행은 스캔 인포 BP의 OnDescriptionPresenceChanged 이벤트에서 Collapsed 처리한다.
설명이 있는 다른 아이템은 다시 HitTestInvisible로 표시한다. 배경 가로줄은 텍스트 구분선이 아니므로 유지한다.

## 모듈 상태 문구

장착/선택 정보의 MarkerNameText_3는 Equipped Module / Unequipped Module이다.
MarkerNameText_4는 Set Bonus Available / No Set Bonus다.
세트 효과의 존재는 ItemEntryViewModel.bHasSetBonus이며 현재 장착 개수로 활성화되었는지와는 별개다.
기존 GetEquippedModulePresentation/GetSelectedModulePresentation 바인딩에 문구도 함께 포함된다.
상태 문구는 기존 스캔 인포 복호화/블링크를 재사용한다.

소켓 목록의 가로 선택 인디케이터는 WBP_InventoryPlayerWidget_Refac에서 편집한다.
Inventory > Socket Selection: SelectionAnchorAlignment=(0.5,0), SelectionIndicatorAlignment=(0.5,1),
SelectionIndicatorOffset=(0,-4)로 소켓 상단 중앙에 배치한다. 선택 칸의 윗변과 인디케이터 아랫변을 맞춘다.
선택 표시의 SizeBox/회전/브러시는 Designer의 SocketSelectionIndicator/SocketSelectionIndicatorImage에서 수정한다.
기존 8x72 세로 브러시의 BP 회전 90도를 유지해 72x8의 가로 표시를 사용한다.


## 모듈 정보 줄바꿈

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

모듈 정보 카드의 설명과 효과 문구가 카드 안에서 자동 줄바꿈되도록 위젯 설정을 저장했다. 인벤토리에서 긴 설명과 효과가 있는 모듈을 골라 장착 카드와 선택 카드에서 문구가 아이콘 옆으로 이어지는지 확인한다. 기존 ViewModel과 View Binding을 사용한다.

## 모듈 이름 가로 스크롤

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

긴 모듈 이름은 가로 스크롤한다. 인벤토리에서 이름을 길게 설정한 `[TEST]` 모듈을 선택해 목록과 정보 카드 헤더에서 끝까지 보이는지 확인한다. 속도와 대기는 `CTSS_ModuleName` Class Defaults에서 조정한다.
