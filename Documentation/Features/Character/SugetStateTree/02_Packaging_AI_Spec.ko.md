# 상태 이름 조회 구현 계약

수정 범위는 TerSugetStateTreeComponent.h/.cpp의 GetBehaviorStates뿐이다.
기존 BP 및 StateTree 테스트가 호출하므로 함수를 삭제하거나 게임 빌드에서 무조건
빈 배열을 반환하는 방식으로 우회하지 않는다.

UE 5.8 UStateTreeComponent.cpp의 디버거 래퍼와 같은
FConstStateTreeExecutionContextView(Owner, StateTreeRef, InstanceData)의
GetActiveStateNames를 호출한다. 실행 컨텍스트의 해당 API는 디버거 조건에 포함되지 않는다.
함수 정의와 실행 컨텍스트 include는 cpp로 이동한다. StateTree 실행 상태는 변경하지 않는다.
원래 실패한 TerGame Win64 Development 타깃 빌드를 검증 기준으로 사용한다.
