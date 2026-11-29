# 수젯 기능 컴포넌트 구현 사양

기준 `develop` / `9ad03d898` (미커밋 작업 포함). 갱신 2026-11-24 19:46 KST.

- `TerSuget.h/.cpp`는 기존 Blueprint API, 핑 진입 시 StateTree 일시 정지, 리더 변경과 회수 시 재개, 프레젠테이션 갱신을 담당한다.
- `TerSugetPingComponent.h/.cpp`는 명령 유효성, 목적지, 웨이포인트, 이동을 담당한다. `TerSugetPingRoute.cpp`는 동일한 쿼리·연산 예산으로 경로 탐색을 나누어 실행한다. 충돌 쿼리는 수젯 액터와 리더를 제외한다.
- `TerSugetExcitedNotesComponent.h/.cpp`는 음표 풀 및 렌더링 수명을 담당한다. 액터가 활성 상태에서 위치, 스케일, 기존 BP 머티리얼을 공급한다.
- 두 컴포넌트는 기존 액터 Tick 경로에서 갱신된다. 기존 StateTree 테스트의 핑 경로 접근은 컴포넌트로 이전했다.

후속 정리에서 생명주기와 외형 구현을 구역별로 모았다. PingComponent 헤더는 진입 함수, 경로 자료형, 런타임 상태 순이다.

TerSugetChestDiscoveryComponent는 발견 시 시야 검사와 조사 요청, 주기적인 시야 상실 확인을 담당한다. TerSugetEncounterEscapeComponent는 위협 등록과 해제, 유효한 최근접 위협 조회, 도망 목적지, 엄폐 재검사 및 이동을 담당한다. ATerSuget은 공유 행동 상태, StateTree 전환, 표정·자세·복귀를 조율한다. 두 컴포넌트는 기존 호출 순서를 사용한다.

TerCompanion의 QueueInterestSource와 PruneInvalidBehaviorRequests로 중복 검사를 공통화했다. 감지 후보가 비었을 때 확인 함수 호출을 생략하며 0.2초 검사 시계와 행동 요청 처리 순서는 유지한다.

2026-11-24 19:54 KST. TerSuget 공개 선언과 구현의 구역 순서를 맞췄다. 델리게이트와 Blueprint 이벤트 선언은 헤더에 있으며 엔진 오버라이드의 접근 권한은 유지했다.

2026-11-24 20:02 KST. OnConstruction과 BeginPlay는 UpdateMeshVisibility만 호출한다. 기존 페인트 적용은 TerSugetPaintComponent::BeginPlay가 담당한다.

2026-11-24 20:08 KST. 서비스 요청·응답 enum, 예약, 델리게이트를 제거했다. ReturnService StateTree 값과 ServiceUseDistance 속성의 직렬화 이름은 기존 회수 설정 호환을 위해 유지하며, 속성은 Follow의 Return To Owner Distance로 표시한다.

2026-11-24 20:11 KST. TerSuget의 레거시 몸체 MID 적용 경로를 제거했다. 메시 표시 전환과 페인트 컴포넌트 자체 초기화는 기존 경로를 사용한다.

2026-11-24 20:25 KST. TerSuget의 protected/private 선언을 기능별로 재배치했다. 두 접근 구역의 선언 목록, 기본값 및 리플렉션 메타데이터를 보존한다.

2026-11-24 20:35 KST. PrepareCurrentBehavior의 복귀 자격과 시야 갱신 조건을 이름 붙여 분리했다. 추종 위치 거리 계산은 해당 값을 사용하는 행동에서만 수행하며, 기존 시야 검사 순서와 주기를 유지한다.

2026-11-24 20:45 KST. TerSuget.h의 UPROPERTY Category 경로를 변경했다. 피격 및 유휴 애니메이션만 각 Lists 구역에 둔다. 페인트 UI는 컴포넌트를 찾는 경로를 유지하므로 기본 수젯에는 페인트 대상이 없다.


## 유휴 행동 컴포넌트

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:32 KST.

UTerSugetIdlePlayComponent가 요청 조건, 단계 상태, 이동, 시선과 종료 처리를 담당한다. 기존 StateTree가 단계 진입과 진행을 호출하며 컴포넌트 자체 Tick은 사용하지 않는다. ATerSuget이 기존 BP 속성과 GetIdlePlayAction, 요청 ID 및 공통 연출을 유지한다. 유휴 대사는 기존 액터에서 실행된다.


## 엄폐 탐색 컴포넌트 정리

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:54 KST.

TerCompanionPeekCoverComponent.h는 탐색 및 검증, 결과 조회, 설정, 내부 상태 순으로 읽는다. TerCompanionPeekCoverComponent.cpp는 동기 호환 API와 충돌·시야·디버그를, TerCompanionCoverSearch.cpp는 프레임 분할 탐색을 담당한다. 공개 이름과 접근 제한, 함수 본문을 보존했다.


## 조우와 엄폐 컴포넌트 통합

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:57 KST.

UTerSugetEncounterEscapeComponent가 UTerCompanionPeekCoverComponent를 상속한다. ATerSuget의 기본 서브오브젝트는 PeekCoverFinder 이름으로 한 번 생성되며 두 기존 BP 프로퍼티가 같은 객체를 가리킨다. 탐색 기반 타입과 단계별 구현을 유지해 기존 Blueprint API 및 탐색 단독 테스트의 타입을 보존한다.


## 플레이어 전투와 스겟 엄폐 연결

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 22:07 KST.

사용자가 승인한 공유 수정 범위는 플레이어 전투 컴포넌트와 메시지 태그 및 페이로드에 전투 상대 스냅샷을 추가하는 것이다. CombatState 전환 메시지는 유지하며 CombatOpponents는 유효한 적 목록 변경 시에만 발행한다. ATerSuget이 리더 발신자를 확인하고 조우 컴포넌트에 전달한다. 조우 컴포넌트는 수동 위협과 리더 상대를 합쳐 탐색하며 전투 종료 유예에는 기존 엄폐를 유지한다.
