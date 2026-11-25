# 인벤 항목 선택 바·상태 색

## 2026-11-13 · 인벤토리 목록 단일 선택 바

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. `WBP_InventoryWidget` Designer의 `InventoryListOverlay > InventorySelectionIndicator`에서 목록 선택 바의 브러시와 높이를 조정한다. 목록 이동 커브와 소켓 블링크 키를 사용한다. 선택·해제, 방향키 연타, 스크롤 시 바 하나가 선택 행을 따라가는지 확인한다.

## 2026-11-13 · 모듈 인포 아이콘 배경 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 빌드 후 인벤토리 목록과 모듈 인포에서 흰색 아이콘 아래 타일에 프레임과 같은 상태색이 곱해지는지 확인한다. 목록에서 미장착 아이템의 선택을 옮기거나 스크롤하면 이전 행의 타일이 기본색으로 돌아와야 한다.

## 2026-11-13 · 모듈 인포 상태 문구 색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 세트 단계 제목은 미충족일 때 초록, 요구 수를 충족하면 기존 파랑이다. 미장착은 초록, 장착 중은 기존 파랑이다. 초록은 `WBP_ModuleInfo` Class Defaults의 `Unmet Status Color`에서 조절한다. 빌드 후 장착을 바꿔 상태 문구와 세트 단계 색을 확인한다.

## 2026-11-13 · 소켓과 목록의 선택 바 통일

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 목록 바도 `WBP_InventoryWidget`의 소켓 바 브러시와 등장·퇴장 불투명도 키를 사용한다. 목록 왼쪽의 세로 앵커를 따라 움직인다. 이동 커브는 목록 설정이 우선이고 비워 두면 소켓 커브를 사용한다. 빌드 후 첫 선택, 행 연속 이동, 선택 해제 순으로 블링크와 보간을 확인한다.

## 2026-11-13 · 그리드 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 목록에서 장착 중이면 파랑, 선택한 미장착 항목은 초록, 선택하지 않은 미장착 항목은 원본 MI의 흰색이다. 모듈 인포는 아이템의 장착 상태와 장비 여부로 색을 정한다. 빌드 후 선택을 옮겨 이전 미장착 항목의 프레임과 그리드가 원래 색으로 복귀하는지 확인한다.

## 2026-11-13 · 프레임 상태색 복구

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 인벤토리 목록과 모듈 인포 헤더·본문 프레임에 장착 파랑, 미장착 장비 초록, 그 외 흰색을 적용한다. 빌드 후 목록에서 세 상태를 확인하고, 같은 항목을 모듈 인포로 열거나 장착을 바꿔 색이 따라오는지 확인한다.

## 2026-11-13 · 목록 선택 바 보간 수정

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 기존 `WBP_ModuleEntry_Inventory`의 SelectionBar 브러시와 배치를 사용한다. `WBP_InventoryWidget` Class Defaults의 기존 목록 커브와 이동 시간으로 조절한다. 빌드 후 인접·멀리 떨어진 항목 클릭, 방향키 연타, 화면 밖으로 스크롤 후 복귀, 다른 모듈로 이동 순서로 확인한다.

## 2026-11-13 · 이동 커브와 장착 상태색

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryWidget`의 Class Defaults에서 `Inventory Selection Move Curve`, `Socket Selection Move Curve`를 각각 지정한다. 커브 X는 정규화 시간, Y는 이동 진행도다. 0초는 즉시 이동이고, 커브를 비우면 목록은 Cubic Out, 소켓은 기존 Interp Speed를 사용한다.

`WBP_ModuleEntry_Inventory`의 Class Defaults에서 `Unequipped Item Accent`, `Equipped Item Accent`, `Other Item Accent`를 바꿀 수 있다. 기본색은 초록, 파랑, 흰색이다. 목록의 기존 머티리얼 인스턴스에서 Dot Color를 바꾼다.

빌드 후 인벤토리의 목록과 소켓을 빠르게 연속 선택하고 목록을 스크롤한다. 선택 바가 새 항목에 맞고 스크롤 후 다른 행에 남지 않는지 확인한다. 장비를 장착·해제하고 소모품과 함께 세 가지 색을 확인한다.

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


## 소켓 변경과 목록 첫 행 선택
기준 develop / c7d1690be86c46bd12b014fc84c1827a56bfd464 · 2026-11-19 20:40 +09:00 · 미커밋 변경 포함

WBP_InventoryWidget의 InventoryList에서 소켓 또는 무기 장착 부위를 바꾸면 새 목록의 첫 행이 선택되고 목록이 그 행으로 스크롤된다. 빈 목록에는 선택 바가 없다. WBP와 View Binding 추가 작업은 없다. 빌드 후 아래쪽 행을 선택한 상태에서 소켓과 무기 슬롯을 각각 바꾸고, 후보가 없는 슬롯 및 같은 슬롯 재선택도 확인한다.
