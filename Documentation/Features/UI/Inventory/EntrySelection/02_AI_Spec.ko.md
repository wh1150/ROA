# 설계

## 2026-11-13 · 인벤토리 목록 단일 선택 바

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. `WBP_ModuleEntry_Inventory`의 행마다 있던 SelectionBar와 전용 표시 분기를 제거했다. `WBP_InventoryWidget`의 기존 목록 슬롯 설정을 Overlay로 옮겼고, 그 안의 단일 Image가 선택 행 좌표를 따라간다. 기존 MVVM, 행 상태색, 소켓 바 및 블링크 키를 사용한다. RenderTranslation과 RenderOpacity는 값이 달라질 때 설정한다.

## 2026-11-13 · 모듈 인포 아이콘 배경 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 모듈 인포와 목록의 내부 `WBP_ModuleEntry`가 `ApplyItemBackgroundAccent`에서 그리드와 `SocketTileBackground`의 초기 틴트에 상태색을 곱한다. 목록 행은 초기화에서 내부 엔트리를 캐시하고 선택·장착 이벤트에서 상태색을 전달하며 반환 시 기본색을 복원한다. `SocketIcon`은 Designer의 흰색을 사용한다. 기존 MVVM 연결을 사용한다.

## 2026-11-13 · 모듈 인포 상태 문구 색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 기존 MVVM Presentation의 `bEquipped`를 상태 갱신 함수에 전달하고 장착 문구의 기본 BP 색을 복원한다. 세트 단계 제목은 기존 `bSatisfied` 또는 `bActive`를 사용한다. 효과 설명의 기존 흰색·회색 조건과 개별 효과 색은 유지한다. 추가 View Binding이나 에셋 편집은 없다.

## 2026-11-13 · 소켓과 목록의 선택 바 통일

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 작업 범위는 인벤토리 목록 선택 바다. 목록의 기존 NativePaint에서 소켓 SizeBox 안 Image의 브러시를 가져오고, 목록 행의 지오메트리와 클리핑을 사용한다. 첫 표시와 선택 해제에서 기존 소켓 UMG 애니메이션의 RenderOpacity 채널을 평가하며 행 간 이동에는 블링크를 다시 시작하지 않는다. 신규 위젯·에셋·View Binding은 없다.

## 2026-11-13 · 그리드 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. `WBP_ModuleEntry.Border_241`의 `MI_BG_SocketHeader`와 `WBP_ModuleInfo.Border_322`의 `MI_BG_ModuleSocket`은 마스터의 VertexColor를 사용한다. 초기 Brush Color에 상태색을 곱하고 `SetBrushColor`로 적용한다. 목록은 장착 파랑을 우선하며, 선택된 미장착 항목만 초록이다. 비선택 미장착 항목은 MID 상태색 파라미터를 부모 MI 값으로 복원하고 초기 그리드 Brush Color를 사용한다. 기존 MVVM 연결을 사용한다.

## 2026-11-13 · 프레임 상태색 복구

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 범위는 모듈 엔트리와 모듈 인포다. `SocketBarBackground`는 `MI_UI_Frame_Bar_Notched`, `InfoBackground`는 `MI_UI_Frame_Tile_Chamfer`를 사용한다. 기존 MVVM 경로에서 `FTerInventoryModulePresentation.bEquippable`과 `bEquipped`를 읽고, 공통 엔트리의 상태색으로 두 프레임의 MID를 갱신한다. 프레임은 `OutlineColor`, `AccentColor`, `FillColor`를 사용한다. 기존 레이어 MI 사용처에는 Dot Color 경로가 유지된다. WBP 바인딩과 공유 MI는 편집하지 않았다.

## 2026-11-13 · 목록 선택 바 보간 수정

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 목록 행 내부에서 RenderTranslation을 변경하던 방식을 인벤토리 위젯의 단일 NativePaint로 교체했다. 목록 로컬 좌표에서 마지막으로 그린 위치를 이어받고, Super Paint 뒤에 선택 행의 디자이너 이미지 지오메트리를 읽는다. 목록 경계로 클립하고 행이 반환되면 원래 불투명도를 복구한다. 스크롤과 이동 프레임에 Paint만 갱신하며 새 위젯, 브러시 에셋, 바인딩을 추가하지 않는다.

## 2026-11-13 · 이동 커브와 장착 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 범위는 인벤토리 목록과 모듈 소켓의 이동 바, 목록의 장착 상태별 머티리얼 색이다.

- 목록은 `OnItemSelectionChanged`에서 이전 바의 화면 위치를 읽고 새 행의 기존 `SelectionBar`를 그 위치에서 원래 위치로 보간한다. 행 반환과 선택 해제 시 오프셋을 복원한다. 소켓은 기존 목적지 계산과 블링크를 사용하고 커브 지정 시 현재 위치에서 정규화 시간으로 보간한다.
- 기존 목록 ViewModel의 `bEquipped → ApplyEquippedState` 바인딩을 사용한다. 기존 BP 스타일 이벤트 뒤에 행의 `SocketBarBackground` MID의 Dot Color를 적용한다. 장착을 우선하고 `UTerItemFragment_Equippable`이 있는 미장착 장비를 초록으로 처리한다. 새 머티리얼 에셋과 View Binding은 없다.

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


## 소켓 변경과 목록 첫 행 선택
기준 develop / c7d1690be86c46bd12b014fc84c1827a56bfd464 · 2026-11-19 20:40 +09:00 · 미커밋 변경 포함

UTerInventoryPlayerWidget::SelectFirstInventoryRow는 실제 ListView의 0번 항목을 선택하고 스크롤한다. 소켓 인덱스 변경 또는 무기 SelectSlot 성공 후 실제 선택 슬롯 변경 시만 실행한다. SelectSlot은 기존 EquipmentViewModel의 필터와 즉시 MVVM 리스트 바인딩을 갱신한다. OnItemSelectionChanged가 기존 바 표시를 처리하고, 빈 목록은 선택을 해제한다. 새 Tick, 타이머, 로딩 없음.
