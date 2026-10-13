# 스게봇 StateTree 상태 관리

## 실행 구조

`ATerSuget`의 `BehaviorStateTree` 컴포넌트가 `/Game/Ter/Companion/StateTree/ST_Suget`을 실행한다.
이동 가속·감속·충돌은 `UTerCompanionMovementComponent`, 엄폐 탐색은 `UTerCompanionPeekCoverComponent`, 스캔·표정·꾸미기는 기존 컴포넌트가 담당한다.

행동 요청 API, GameplayTag, BP의 `BehaviorPolicies`와 `StatePresentations`는 유지한다. 스게봇은 기존 `ATerCompanion::EvaluateBehaviorRequests`를 실행하지 않는다. StateTree의 진입 조건이 요청의 유효성·최소 유지 시간·중단 가능 여부·전환 점수 차이를 검사하고, utility selector와 priority consideration이 행동을 선택한다. 점수 값은 기존 정책에서 읽는다.

| 행동 | StateTree 진행 |
|---|---|
| Follow / CatchUp | 대기 위치로 이동 → 지나가기 → 천천히 돌아와 정착 |
| Investigate | 관심 대상 접근 → 정지해서 춤/인사 → 다음 위치로 이동 → 반복 |
| Frightened | 놀람 → 엄폐 이동 → 빼꼼 보기; 엄폐 무효화 시 다시 이동 |
| Startled | 정지·놀람 연출 → 반응 종료 후 CatchUp 요청 |
| ReturnService | 반응 대기 후 복귀 → 기존 서비스 응답 |
| IdlePlay | 기존 26개 장난 단계와 네 번의 몸통 박치기, 시선·땅바닥 놀이·귀환 |

장난과 도착 연출의 다음 단계는 에셋의 transition이 결정한다. C++ action 함수는 해당 단계의 이동·연출을 실행하고 완료 여부를 반환한다. 관심 대상 변경과 피격으로 도착 연출이 중단되는 경우는 StateTree event로 전달한다. 관심 이탈·놀람 종료·서비스 반응·전투 종료의 대기 시간은 StateTree Task가 기존 시각과 취소 규칙을 유지하면서 처리한다.

## Tick과 중단

스게봇 Tick에서 입력 요청 갱신 및 감지 후, 0 delta의 StateTree 선택 단계를 먼저 실행한다. 실제 행동 Task는 이 단계에서 이동·진행 시간을 갱신하지 않는다. 피격 반응 처리 후 실제 delta로 한 번 행동을 실행한다. 별도의 StateTree 컴포넌트 Tick은 꺼서 이중 실행을 막는다.

꾸미기 화면은 기존처럼 액터·컴포넌트를 고정한다. StateTree도 액터 Tick에 연결되어 있으므로 고정 중 행동이 진행되지 않는다. 피격 반응 중에는 우선순위 선택과 대기 요청 처리는 가능하지만 실제 행동 Task의 진행은 멈춘다.

## 마지막 위치 복귀

전투·관심 대상·서비스·장난 복귀 및 일반 재접근은 이전 작업에서 정한 동작을 유지한다. 현재 대기 위치에서 60cm 밖이면 마지막으로 보였을 때의 대기 위치를 사용한다. 시야가 확보되면 0.2초마다 위치를 갱신하며, 보이지 않으면 기억한 위치에서 기다린다. 60cm 안으로 복귀하고 시야가 확보되어야 일반 추종 이동으로 전환한다. NavMesh 경로 탐색은 이번 작업 범위에 포함되지 않는다.

## 에셋 편집

`ST_Suget`에서 상태·전환을 편집하고 컴파일한다. `Content/Python/setup_suget_state_tree.py`는 기본 정의를 다시 생성·컴파일·저장하는 초기 설정 스크립트다. 다시 실행하면 해당 StateTree의 수동 편집을 기본 정의로 덮어쓴다. BP와 테스트 맵 설정은 이 스크립트가 수정하지 않는다.

## 검증

2026-10-13 검증:

- `TerGameEditor Win64 Development` 빌드 성공.
- 저장 후 재실행한 에셋의 50개 상태·60개 전환 대상 GUID를 검사해 모두 유효함을 확인.
- 저장된 `ST_Suget`을 새 에디터에서 불러온 뒤 `Ter.Suget.StateTree` 6개 테스트 모두 통과: 우선순위·중단 정책, 전투/서비스 복귀, 도착 연출/피격 중단, 장난 전체 순서, 관심 연출 순서/대상 변경/놀람 복귀, 마지막 위치 기억/대기 위치 기준 60cm.
- `BP_Suget`, `BP_SugetBot` 컴파일 상태 `BS_UP_TO_DATE`. 기존 BP 두 개와 배치 액터 설정 156개 비교에서 변경 없음.
- `L_Test_Suget` PIE에서 전투 진입·엄폐 이동·빼꼼 보기·전투 후 복귀, 관심/서비스/장난 상태 진행 확인.
- 실제 꾸미기 화면에서 위치·StateTree 상태 고정, Esc 종료 후 액터 Tick과 상태 실행 복원 확인. 독립 StateTree 컴포넌트 Tick은 복원 후에도 꺼져 있음.

테스트는 사용자 맵을 수정하지 않는 임시 월드에서 실행한다. 테스트 및 PIE 기록은 `Saved/SugetStateTreeAudit`에 저장한다. 패키징 및 멀티플레이 검증은 수행하지 않았다.

## 복귀 중 관심 감지 및 벽 차폐 수정

마지막 위치 복귀 중에는 새로운 관심 대상을 받아들이지 않는다. 감지 콜백이 StateTree 준비 Task보다 먼저 실행되는 첫 프레임도 대기 위치까지의 60cm 거리 조건으로 보호한다. 감지 범위 안의 대상은 대기 목록에 남아 복귀를 완료한 뒤 다시 시야 검사를 받는다.

관심 대상의 실제 몸까지 Visibility trace를 0.2초마다 검사한다. 벽에 가려지면 관심 요청을 제거하고 추종/복귀 선택으로 돌아간다. 다른 행동 중 대기하던 관심 요청도 가려지면 제거하지만 그 행동의 이동은 멈추지 않는다. Blueprint의 직접 NoticeInteractable 호출에도 동일한 시야·복귀 조건을 적용한다.

이번 수정에는 Ter.Suget.StateTree.InterestSightAndReturn 회귀 테스트를 추가했다. 복귀 첫 프레임, 기억 위치 보존, 복귀 완료 후 관심 허용, 발견 후 벽 차폐, 벽 뒤 직접 알림을 검사한다. 이번 수정 이후 빌드 및 테스트 실행은 아직 수행하지 않았다.
