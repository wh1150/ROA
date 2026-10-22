# 소켓 Entry 인터페이스 연결 명세

2026-10-13

대상: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerSocketWidget.
추가 인터페이스: /Script/UMG.UserObjectListEntry.
NarshaMCP add_interface의 dry_run으로 기존 미구현 확인 후 실제 추가했다.
위젯 부모와 트리 변경 없이 컴파일·저장한다.
BlueprintStatus와 SystemLibrary.does_implement_interface로 확인한다.
Python isinstance는 Unreal의 인터페이스 구현 여부 검사로 사용하지 않는다.
