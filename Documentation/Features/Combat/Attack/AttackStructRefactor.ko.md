# 공격 데이터·실행 상태 구조 정리

기준일: 2026-10-23. 기존 공격 동작을 유지하면서 설정·실행 상태를 struct로 묶었다. 새 실행 클래스 추출과 협공·검기 전용 값의 변경은 포함하지 않는다.

## 변경 내용

| 구분 | 새 묶음 | 포함하는 값 |
|---|---|---|
| 현재 모션 | `FTerAttackExecutionContext` | 공격 데이터, 태그, 장비 슬롯, 계산된 명중 수치 |
| 후속타 | `FTerAttackFollowUpState` | 후속타 목록, 다음 인덱스 |
| 차지 | `FTerAttackChargeState` | 차지 Task, 시작 시간, 진행 타이머, 사운드, AnimInstance와 이전 RootMotion 모드 |
| 공격 이동 | `FTerAttackMovementState` | 이동 Task, Notify 구간, AnimInstance와 이전 RootMotion 모드 |
| 피해 설정 | `FTerAttackDamageSettings` | DamageMultiplier, PoiseDamageMultiplier, ReactionStage |
| 범위 형태 | `FTerAttackAreaShapeSettings` | Sphere/Box, Radius, BoxSize, 박스 LocalRotation |
| 무기 궤적 요청 | `FTerPlayerAttackRequest` | TraceData, Source Notify, 양 끝 오프셋, 피해·받는 Poise 배율, 반응 덮어쓰기 |
| 범위 시작 요청 | `FTerAttackAreaRequest` | 월드 Transform, CollisionShape, 채널·프로필, Source Notify, 재타격 간격 |

버스트 강화 모듈은 Ability 실행 단위의 참조를 유지한다. 후속타 전환에서 바뀌는 현재 모션과 함께 초기화하지 않는다. Task·후속타 목록은 UPROPERTY로 추적되는 실행 상태 안에 보관하며, 기존 Task 종료·타이머 해제·RootMotion 복구 순서를 유지한다.

`PoiseMultiplier`는 자신이 받는 Poise 피해의 배율이므로 적에게 주는 피해 설정과 분리해 그대로 둔다. 범위 Notify의 타이밍, 소켓·위치, 추종·반복 타격 규칙도 그대로 둔다.

## 에디터에서 바뀌는 위치

- 공격 모션 DataAsset: `Damage Settings` 아래에서 피해 배율·Poise 피해 배율·반응을 수정한다.
- `Ter Attack Area` Notify: `Area Shape` 아래에서 형태·크기·박스 회전을 수정한다.
- 시트의 열 이름은 유지한다. 시트 가져오기 도구가 새 DamageSettings에 값을 기록한다.
- StartTrace/StartArea를 직접 호출하는 C++에서는 요청 struct를 구성해 전달한다. 두 함수는 기존에도 BlueprintCallable 함수가 아니었다.

기존 Blueprint에서 옛 개별 프로퍼티를 직접 읽거나 쓰는 노드가 있다면 새 struct 접근으로 수정해야 한다. 숫자·태그·형태의 저장값 이전과 Blueprint 그래프 노드의 변경은 별개다. Blueprint 그래프의 전체 참조 검사는 이번 정적 검토에 포함하지 않았다.

## 기존 값 이전

옛 프로퍼티는 편집 UI에서 숨기고 저장값을 읽는 용도로 남겼다. `FTerAttackDataVersion`의 저장 버전이 없는 기존 패키지를 읽으면, Serialize에서 옛 피해 설정과 범위 형태·박스 회전을 새 struct로 옮긴다. 새 버전으로 저장된 에셋은 다시 이전하지 않는다.

런타임 복사·트랜잭션과 디스크 로드를 구분하기 위해 영속 아카이브 로드에서만 이전한다. 에셋 바이너리를 일괄 수정하거나 재저장하지 않았다. 사용자가 컴파일하고 에디터를 재시작한 뒤 기존 에셋을 열면 이전 경로가 실행된다. 구조 변경이므로 기존 에디터 세션의 Live Coding만으로 검증하지 않는다.

## 검증 상태

- 이전 멤버 참조, 변경한 StartTrace/StartArea의 C++ 호출부, 시트 가져오기, 기존 공격 프리셋 테스트를 새 구조에 맞췄다.
- 기존 피해·범위 값 이전과 새 값 재저장 보존을 확인하는 자동화 테스트를 추가했다.
- 추가 테스트: `Ter.Combat.AttackSettings.DamageMigration`, `Ter.Combat.AttackSettings.AreaMigration`.
- 기존 테스트: `Ter.Combat.AttackMotionPresetIsolation` 및 같은 파일의 명중 수치 테스트.
- 프로젝트 빌드·UBT·자동화 테스트 실행·PIE는 수행하지 않았다. 현재 검증은 소스와 엔진 API 검토, 참조 검색, diff 검사까지다.

사용자 컴파일 후에는 기존 공격 DA의 피해값과 기존 범위 Notify의 구·박스 크기·박스 회전이 유지되는지 먼저 확인한다. 그다음 약공격·차지 취소·후속타·이동 공격·반복 범위 판정을 확인한다. 공통 Area Notify를 사용하는 협공도 저장값 이전 확인 대상이지만 협공 전용 설정·로직은 변경하지 않았다.
