# 인벤 항목 선택 바·상태 색

WBP_InventoryPlayerModuleWidget에서 수정한다.
Class Defaults > Inventory > Item Style: NormalColor(회색), SelectedColor(초록), EquippedColor(파랑).
장착 상태는 파랑 우선이며 선택 바는 현재 목록 선택 항목에만 표시한다.
장착 상태는 ItemEntryViewModel.bEquipped -> ApplyEquippedState View Binding으로 받는다.
선택 상태는 ListView의 표준 선택 이벤트를 사용한다. 포커스 이동만으로 장착하지 않는다.

Designer의 SocketIconOverlay 아래 SelectionBar는 T_SelectionBar를 사용하는 Image다.
너비 8, 높이는 행을 채우며 비선택 때 Hidden으로 공간을 유지한다.
기존 SocketBarBackground와 FrontHorizontalBox의 Overlay 슬롯 왼쪽 Padding은 16이다.
TotalSizeBox 폭은 350+16=366으로 기존 아이템 바의 350 폭을 유지한다.
선택 바 너비/간격/항목 폭은 BP Designer에서 직접 수정한다.

RefreshItemStyle BP 이벤트가 색상 우선순위를 선택하고 SocketBarBackground의 Dot Color에만 적용한다.
선택 바·아이콘·텍스트·Texture Color·타일/그라데이션은 기존 색을 유지한다.
원본 공유 MI는 변경하지 않는다. 색상 갱신은 선택·장착 상태 변경 시만 실행된다.
