# TEST: 인벤토리 전체 아이템 지급

WBP_InventoryPlayerWidget_Refac > Class Defaults > Inventory > TEST > TEST Grant All Items On Open.
기본 true. 테스트가 끝나면 이 옵션을 끈다.
인벤토리를 열면 현재 등록된 아이템 정의 20종(실제 17종 + 기존 TEST 3종)을 각각 최소 1개 보충한다.
기존 수량이 1개 이상이면 유지하며 다시 열 때 추가로 누적되지 않는다.
아이템을 사용하거나 제거해 0개가 되면 다음 인벤토리 생성 시 1개를 다시 지급한다.

목록은 같은 BP의 TEST_GrantAllInventoryItems 함수에서 편집한다.
함수의 TEST_AllItemDefinitions 배열에 직접 연결된 에셋이 대상이다.
에셋이 새로 생겨도 자동 추가되지는 않는다. 실제 아이템 데이터·장착 설정은 변경하지 않는다.
기존 GrantInventoryTestItems를 재사용하며 권한 있는 플레이어만 지급한다.
Shipping에서는 기존 개발 전용 지급 함수가 동작하지 않는다.
