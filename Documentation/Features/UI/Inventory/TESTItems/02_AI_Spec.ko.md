# TEST 지급 설계

요청: 인벤토리 테스트를 위해 모든 현재 아이템 정의를 각 1개 보유하게 한다.
/Game의 TerItemDefinition 및 파생 클래스 에셋을 편집 시점에 조회하여 20개를 확정했다.
런타임 AssetRegistry 검색/동기 로딩/새 C++ 구조는 추가하지 않는다.
WBP_InventoryPlayerWidget_Refac의 Construct에서 TEST_GrantAllItemsOnOpen을 확인한다.
true이면 TEST_GrantAllInventoryItems -> 기존 GrantInventoryTestItems(QuantityPerDefinition=1).
그 다음 기존 SetEquipmentSource -> StartListening 경로를 실행해 최종 스냅샷으로 목록을 만든다.
false이면 기존 초기화 경로로 바로 연결한다.
위젯 계층·레이아웃·MVVM·라우터·장착 코드는 수정하지 않는다.
기존 함수가 현재 수량과의 차이만 보충하므로 재진입 중복 지급을 방지한다.
정적 에셋 목록은 TEST 함수 안의 Literal -> MakeArray로 구성하며 새 정의는 수동 추가한다.
