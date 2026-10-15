# 스게봇 StateTree 패키징 수정

`GetBehaviorStates`는 BP에서 현재 활성 StateTree 상태 이름을 조회하는 함수다.
엔진 컴포넌트의 `GetActiveStateNames` 래퍼는 WITH_GAMEPLAY_DEBUGGER 조건에서만 존재하므로
디버거를 포함하지 않는 게임 타깃에서 C3861 오류가 발생했다.

동일한 읽기 전용 실행 컨텍스트 조회로 교체했다. BP 함수 이름과 반환 형식은 유지하며
추종·상태 전환·Tick 실행은 변경하지 않는다. Owner 또는 StateTree가 없으면 빈 배열을 반환한다.
별도 BP 설정 변경은 필요 없다. C++ 변경이므로 재빌드·패키징해야 한다.
