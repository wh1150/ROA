# 설계

요청: 현재 선택한 목록 항목 왼쪽에 선택 바, 추가 공간만큼 본문 이동.
기본 회색/미장착 선택 초록/장착 파랑 우선. 선택 바는 목록 선택 대상 하나에만 표시.

C++는 NativeOnItemSelectionChanged와 ApplyEquippedState(MVVM 목적지)에서 상태만 갱신하고
BP RefreshItemStyle 이벤트를 호출한다. NativeConstruct/목록 항목 재사용/해제 시 상태를 초기화한다.
선택·장착 값이 같으면 이벤트를 반복 호출하지 않는다. 새 Tick/타이머 없음.
색상·위젯 추가·Image 브러시·슬롯 패딩·SizeBox는 전부 BP 에셋에서 관리한다.
원본 이름 복호화와 인벤토리 입력/장착 요청 경로는 유지한다.
정보 패널의 선택 확정 상태와 ListView 탐색 선택은 구분한다.

기존 정보의 bEquipped는 라우터 -> EquipmentViewModel.Refresh -> ItemEntryViewModel 경로다.
항목 Manual 소스 주입을 유지하며 bEquipped View Binding을 추가한다.
MID는 Image.GetDynamicMaterial로 재사용하고 상태 변경 시만 파라미터를 설정한다.
BP 복구 백업은 Saved/InventoryEntrySelection_Backup.

## 사용자 수정사항

상태색 적용 대상은 SocketBarBackground MID의 Dot Color 하나뿐이다.
선택 바/아이콘/텍스트/Texture Color/타일 그라데이션에 대한 상태색 setter는 제거했다.
선택 바의 보이기/숨기기와 본문 오른쪽 16 이동은 유지한다.
