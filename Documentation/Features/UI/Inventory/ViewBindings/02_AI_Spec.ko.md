# 인벤토리 표시 데이터 연결 통일

기존 문제: 목록만 MVVM View Binding, 장착/선택 정보는 PlayerWidget FieldNotify 수동 구독 후 SetModuleInfo,
목록 이름은 BP가 ItemInstance/Definition을 직접 읽는 혼합 구조였다.

EquipmentViewModel은 기존 라우터 수신을 유지한다. EntryCache는 전체 인벤 ItemInstance의
TerItemEntryViewModel을 보유하며 EquipmentEntries는 장착 가능한 항목만 보유한다.
GetInventoryListItems는 원본 Instance 대신 안정된 캐시의 항목 VM을 반환한다.
장착 입력 함수는 이미 VM과 Instance 모두 허용하므로 게임플레이 요청은 유지한다.
새 Getter 두 개는 이름/설명/성능/가시성을 가진 FTerInventoryModulePresentation을 반환한다.
유효 상태 변경/장착 갱신/재고 갱신 후 FieldNotify를 발행한다.
부모 PlayerWidget의 수동 FieldNotify 구독, 직접 텍스트 전달 및 패널 표시 갱신을 제거한다.
부모는 입력을 위한 동일 EquipmentViewModel 참조만 보관한다.

정보 위젯의 ApplyModulePresentation은 BP View Binding 목적지이며 연출용 SetModuleInfo를 호출한다.
이 호출은 데이터 조회가 아니라 화면 표시 책임이다. 동일 데이터는 기존 SetModuleInfo 방어로 재생하지 않는다.
스캔 인포의 내부 글자별 복호화는 기존 C++ 구현을 유지하고 별도 바인딩과 중복 제어하지 않는다.
목록 항목은 NativeOnListItemObjectSet에서 Manual VM만 주입한다.
해제 시 소스를 비우며, DisplayName 바인딩 목적지가 기존 공통 복호화를 호출한다.
BP의 이전 데이터 조회/SetText/복호화 호출 노드만 제거한다. 기존 Construct 색상 노드는 유지한다.

연결은 BP 에셋에 보관하며 C++에서 MVVM 바인딩을 생성하지 않는다.
BP authoring과 compile 호출은 분리한다. 백업은 Saved/InventoryViewBindings_Backup.

## 정보 형식 정리

사용자 확인: 뷰모델만 수정. MakeModulePresentation에서 Info_PowerCost.Value를 이름의 W 표기로 이동하고,
Info_SlotType/Info_PowerCost 및 바로 앞 Info_Section만 본문에서 제외한다.
문자열/현지화된 제목으로 필터링하지 않는다. 태그로 행을 식별한다.
세트 효과는 연속된 상위 제목·단계 제목을 사용하므로 일반적인 빈 섹션 제거로 처리하면 안 된다.
원본 InfoRows/InfoText/Description/DisplayName과 BP 트리는 수정하지 않는다.
Description과 원본 DisplayName이 같을 때만 패널 Description을 비운다.
전력이 없는 아이템/빈 슬롯은 W 표기를 추가하지 않는다.

## 2단계 클릭 입력 및 빈 설명 행

HandleInventoryItemClicked는 FindInventoryCandidate로 현재 선택 모드/부위/실제 후보를 검증한다.
EquipmentViewModel.SelectedInventoryItem이 같은 후보면 기존 명시적 Equip API를 실행하고,
다른 후보면 SelectInventoryItem으로 정보만 갱신한다. 공통 후보 검사로 잘못된 모드/아이템 요청은 거부한다.
명시적 BP EquipSelectedInventoryItem은 장착 버튼 API로 그대로 유지한다.
게임플레이 입력은 그대로 라우터 기반 장착 결과를 받으며 색상의 bEquipped 바인딩도 유지한다.

ModuleInfoWidget.SetModuleInfo는 텍스트 설정 후 설명 유무만 BP 이벤트로 알린다.
빈 설명 TextBlock의 한 줄 공간은 BP가 Visibility=Collapsed로 접는다.
C++에서 레이아웃 컨테이너나 높이/패딩을 변경하지 않는다.

## 모듈 상태 / 가로 인디케이터

ItemEntryViewModel.Refresh에서 EquipmentEffects.SetDefinition 참조 유무를 bHasSetBonus에 FieldNotify로 반영한다.
EquipmentViewModel.MakeModulePresentation은 bEquipped와 bHasSetBonus를 현지화 가능한 상태 문구로 변환한다.
기존 두 정보 바인딩이 상태 문자열도 전달한다. ModuleInfoWidget은 MarkerNameText_3/4에 원문을 설정한다.
상태만 바뀌어 본문 텍스트가 같을 때도 복호화가 재생되도록 상태 변경을 별도로 판정한다.
같은 상태/본문 재통지는 재생을 다시 시작하지 않는다.

소켓 인디케이터는 BP 정렬점 2개로 위치를 결정한다. 크기/컨테이너/회전은 C++에서 덮어쓰지 않는다.
선택 타겟이 바뀔 때만 모듈/표시 위젯의 네 모서리를 부모 공간으로 투영해 시각 bounds를 구하고,
bounds의 BP 정렬점끼리 맞춘 뒤 기존 Offset/보간/최초 블링크를 적용한다.
기본 클래스 정렬점은 예전 좌측 중앙을 유지하고 Refac BP만 가로 하단 정렬로 설정한다.
