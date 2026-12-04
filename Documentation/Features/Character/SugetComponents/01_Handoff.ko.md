# 수젯 기능 컴포넌트 인수인계

기준 `develop` / `9ad03d898` (미커밋 작업 포함). 갱신 2026-11-24 19:46 KST.

핑 목적지와 우회 경로는 `PingComponent`가 관리한다. 감탄 음표의 빌보드와 머티리얼은 `ExcitedNotesComponent`에서 재사용한다. `ATerSuget`은 StateTree와 표정·행동 전환을 조율한다.

`/Game/Ter/Suget/BP_SugetBot`의 네이티브 부모 `ATerSuget`에서 두 기본 컴포넌트를 생성한다. 별도 컴포넌트 배치나 참조 할당 없이 기존 `MoveToPing`, `RecallToLeader`, 핑 조회 노드와 `ExcitedNoteMaterial`을 사용한다.

에디터 빌드 후 PIE에서 열린 공간과 장애물 너머를 차례로 핑하고 이동과 목적지 도달을 확인한다. 회수 명령으로 추종이 재개되는지도 확인한다. 관심 대상 주위를 돌 때 음표가 나타나고 상태가 바뀌면 숨는지 반복 확인한다.

코드를 읽을 때는 TerSuget.cpp의 생성 및 생명주기, 핑 명령, 외형 및 상태 연출 구역을 순서대로 보면 된다.

상자 발견과 몬스터 조우 도망도 기본 컴포넌트로 연결했다. BP_SugetBot에서는 별도 배치나 참조 할당이 필요 없다. 기존 NoticeInteractable, NotifyEncounterStarted/Ended, RegisterThreat/UnregisterThreat를 사용한다. PIE에서는 상자 접근 → 조사 → 가림 시 조사 종료, 몬스터 조우 → 도망·엄폐 → 마지막 위협 해제 후 추종 복귀를 확인한다.

공통 부모 TerCompanion은 생성 및 생명주기, 행동 요청, 관심 대상 감지 순서로 읽으면 된다. 관심 대상은 시작 시 기존 오버랩과 실행 중 새 오버랩에서 같은 경로로 등록된다.

2026-11-24 19:54 KST. TerSuget.cpp의 공개 구현은 오버라이드, 고유 함수, 컴포넌트 호출 함수, 게터 순서로 읽을 수 있다. 생명주기와 내부 구현은 뒤에 있다.

2026-11-24 20:08 KST. 인벤토리·설정용 수젯 서비스 요청과 응답 노드를 제거했다. 핑 회수는 RecallToLeader를 계속 사용한다. PIE에서 먼 거리 핑 후 회수해 추종으로 돌아오는지 확인한다.

2026-11-24 20:11 KST. ApplyAppearance 노드와 몸체 색상·발광·데칼·금속성·거칠기 속성을 제거했다. BP_SugetBot의 SugetMesh 머티리얼 슬롯에서 기본 외형을 설정한다. 이전 노드를 직접 사용한 Blueprint가 있다면 해당 노드를 제거하고 컴파일한다.

2026-11-24 20:25 KST. TerSuget.h의 protected는 오버라이드와 Blueprint 설정, private는 기능별 함수와 컴포넌트·설정·런타임 상태 순서로 읽으면 된다.

2026-11-24 20:35 KST. PrepareCurrentBehavior에서 추종 복귀 대상 확인, 시야 갱신, 복귀 완료 순서로 읽을 수 있다.

2026-11-24 20:45 KST. TerSuget의 기본 PaintComponent 연결과 Decals 속성을 제거했다. BP_SugetBot의 클래스 기본값에서 Presentation 아래 State Presentations, Hit Reaction > Hit Reaction Lists, Idle Play > Idle Lists를 확인한다. 기존 머티리얼의 텍스처와 공유 페인트 에셋은 그대로다.


## 유휴 행동 컴포넌트

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:32 KST.

수젯의 유휴 행동은 기본 컴포넌트 IdlePlayComponent가 실행한다. 기존 BP의 지연, 반경, 표정은 Class Defaults의 Presentation > Idle Play에서, 애니메이션은 Idle Lists에서 조정한다. 기존 저장값을 옮기거나 컴포넌트를 추가할 필요가 없다. PIE에서 플레이어가 제자리에 머물면 기존 행동이 시작되고, 다시 이동하면 따라오기 위치로 복귀하는지 확인한다.


## 엄폐 탐색 컴포넌트 정리

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:54 KST.

엄폐 컴포넌트의 선언과 구현을 기능별로 정리했다. 기존 BP 설정과 호출 방식은 동일하다. PIE에서는 위협이 등록되는 전투에서 엄폐점 이동과 도착 후 피킹을 확인한다.


## 조우와 엄폐 컴포넌트 통합

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 21:57 KST.

스겟은 조우와 엄폐를 같은 기본 컴포넌트에서 실행한다. BP의 기존 PeekCoverFinder 이름과 참조를 유지했다. 에디터 재시작 및 빌드 후 BP_SugetBot과 BP_SugetBot_Renew에서 컴포넌트가 하나인지와 기존 Cover Search 값이 유지되는지 확인한다. 위협 등록이 연결된 전투에서 엄폐 이동, 피킹, 전투 종료 후 추종 복귀를 확인한다.


## 플레이어 전투와 스겟 엄폐 연결

기준 develop / 9ad03d898 (미커밋 작업 포함). 갱신 2026-11-24 22:07 KST.

플레이어가 전투에 진입하면 스겟이 위협들의 공통 엄폐를 찾아 이동하고 도착 후 피킹한다. 별도 BP 설정은 없다. PIE에서 적 한 명으로 진입한 뒤 두 번째 적을 합류시키고, 첫 적과 마지막 적을 차례로 처치하며 엄폐 재검증과 전투 종료 후 추종 복귀를 확인한다. 기존 엄폐 디버그 표시를 사용한다.
