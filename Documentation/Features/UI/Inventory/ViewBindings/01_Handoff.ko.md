# 인벤토리 View Bindings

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
Inventory > Socket Selection: SelectionAnchorAlignment=(0.5,1), SelectionIndicatorAlignment=(0.5,0),
SelectionIndicatorOffset=(0,4)로 소켓 아래 중앙에 배치한다. 위쪽은 (0.5,0)/(0.5,1) 및 음수 Y 간격이다.
선택 표시의 SizeBox/회전/브러시는 Designer의 SocketSelectionIndicator/SocketSelectionIndicatorImage에서 수정한다.
기존 8x72 세로 브러시의 BP 회전 90도를 유지해 72x8의 가로 표시를 사용한다.
