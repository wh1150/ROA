# 공격 방향 자동 보정

2026-11-20 기준. 일반 공격의 방향 보정과 돌진 공격의 회전 유도(`Ter Attack Aim Guide`)가 구현됐다. 대상 앞에서 멈추는 거리 맞춤은 추후 작업이다.

## 현재 동작

1. 공격 시작마다 기존 보정 상태를 초기화하고, 주변 `Enemy` 충돌 타입을 Overlap으로 한 번 검색한다.
2. 이동 입력이 있으면 입력 방향, 없으면 캐릭터 정면을 기준으로 후보를 평가한다.
3. 거리·전방 각도·높이 차이·대상 자격·가림 조건을 통과한 적만 선택한다. 전방 각도 밖의 적은 제외한다.
4. 방향 70%, 거리 30%의 비용을 계산하고 가장 낮은 후보를 선택한다. 직전 공격 대상에게는 비용을 낮추는 보너스를 준다. 이전 대상이라도 선정 조건은 통과해야 한다.
5. 선정 당시 위치로 목표 Yaw를 저장하고, 최대 회전 속도를 제한해 점진적으로 회전한다. 공격 도중 움직이는 대상을 계속 추적하지 않는다.
6. 보정 시간 만료, 타격 시작, 대상 자격 상실 또는 공격 종료·취소 시 보정을 끝낸다. 다음 공격에서는 대상 위치와 방향을 다시 계산한다.

휠키로 켜는 기존 수동 락온은 별도 기능이다. 유효한 수동 락온이 있으면 해당 방향을 우선하며 자동 보정 후보 탐색은 생략한다. 자동 보정 대상을 수동 락온 대상으로 등록하지 않는다.

일반 공격에는 새 컴포넌트나 별도의 보정용 Notify를 추가할 필요가 없다. 기존 공격 시작·타격 Notify·종료 경로를 사용한다. 사용자 옵션 UI는 연결하지 않았으며 bool로 제어한다.

## 튜닝 위치

플레이어 Movement Component의 `LocomotionData`에 연결된 `UTerCharacterMovementProfile` 데이터 에셋에서 `Attack Aim Assist` 항목을 조절한다. 현재 플레이어 에셋은 `Content/Ter/Player/DA_PlayerMovmentProfile.uasset`이다.

아래는 C++ 초기값이며, 데이터 에셋에 저장된 값이 우선한다.

| 항목 | 초기값 | 의미 |
|---|---:|---|
| `bEnableAttackAimAssist` | true | 자동 보정 활성화 |
| `AttackAimAssistSearchDistance` | 300cm | 플레이어와 대상 충돌 실린더 표면 사이의 최대 수평 간격 |
| `AttackAimAssistSearchHalfAngle` | 45° | 기준 방향에서 좌우로 허용하는 각도 |
| `AttackAimAssistMaxHeightDifference` | 150cm | 충돌 실린더 하단 사이의 허용 높이 차이 |
| `AttackAimAssistDuration` | 0.15초 | 최대 보정 시간. 타격이 먼저 시작되면 조기 종료 |
| `AttackAimAssistRotationSpeed` | 360°/s | 자동 보정의 최대 회전 속도 |
| `AttackAimAssistPreviousTargetBonus` | 0.2 | 직전 대상의 비용에서 빼는 값. 0이면 우대 없음 |

탐색 거리는 실제 공격 사거리와 별개다. 회전만 보정하므로 너무 먼 적을 선택해도 공격이 닿게 해주지는 않는다. 기존 `AttackRotationSpeed`는 수동 락온·입력 방향 회전에 사용하며 자동 보정 속도와 구분한다.

## 디버그 확인

플레이어 Debug Component의 `DebugMode`를 `Targeting`으로 설정한 뒤 공격한다. Shipping에서는 표시하지 않는다.

- 하늘색 Sphere와 선: 수동 락온 대상.
- 초록색 Sphere와 선: 현재 자동 보정 대상.
- 노란색 Sphere와 화살표: 마지막으로 선정에 성공한 대상과 당시 저장한 방향. 새 선정에 실패하거나 대상이 제거돼도 기록은 남는다.
- `Attack #`와 `selection`: 공격 처리 횟수와 이번 선정 결과.
- `Search EXECUTED / SKIPPED`, `rejected`, `blocked by`: 탐색 실행 여부, 후보 탈락 조건, 가림 검사에 걸린 액터·컴포넌트.

`Valid`는 액터 참조의 유효성이고, `Targetable`은 기존 락온 자격 검사 결과다. `Targetable`에는 탐색 거리·각도 조건이 포함되지 않는다. 표시되는 대상 중심 거리도 위 표의 충돌 표면 간 탐색 거리와 다르다.

### 감지용 Sphere에 의한 오판정 수정

새 후보가 검색돼도 `BP_LookAtObject_C_1 / TerLookAtSource`가 가림 검사에 걸려 선정되지 않는 문제가 있었다. `TerLookAtSource`는 벽이 아닌 시선 대상 등록용 감지 Sphere다.

가림 검사를 오브젝트 타입 쿼리에서 `Visibility` 채널 검사로 변경했다. 이제 WorldStatic·WorldDynamic·Obstacle 중 Visibility를 차단하는 컴포넌트만 장애물로 판단하므로, Visibility를 무시하는 감지 Sphere는 보정을 막지 않는다.

## 돌진 공격 유도

돌진 공격은 애니메이션 루트 모션으로 전진하고, 거리는 모션 워핑의 `RootMotionModifier_Scale`로 조절한다. 루트 모션은 매 프레임 캐릭터 정면 기준으로 적용되므로 몸을 돌리면 이동 방향도 따라간다. 이동을 따로 유도하지 않고 회전만 보정한다. `Ter Attack Movement`의 `Move`는 시작 순간 방향으로 고정 이동하므로 유도가 필요한 돌진에는 쓰지 않는다.

1. 몽타주의 전진 구간에 `Ter Attack Aim Guide` Notify State를 깐다. 구간 동안 공격 시작 때 선정된 대상의 **현재 위치**를 향해 `TurnSpeed`로 회전하며, 타격이 시작돼도 계속된다.
2. 같은 Notify의 `TargetSearchDistance`, `TargetSearchSideAngle`로 그 공격의 대상 탐색 범위를 덮어쓴다. 0이면 이동 프로필 값을 쓴다. 대상 탐색은 Notify 시작 전인 공격 시작 시점에 실행되므로, 공격 시작 때 몽타주에서 첫 번째 Aim Guide를 찾아 이 값을 읽는다. 돌진 거리와 공격 범위를 더한 거리로 넓히고, 각도는 크게 꺾이지 않도록 좁게 잡는다.
3. 대상과의 충돌 표면 간격이 `EndGuideDistance` 이하가 되거나, 정면과 대상 방향의 각도가 `EndGuideAngle`을 넘으면(지나침) 그 구간의 유도를 끝낸다. 대상 자격을 잃어도 끝난다.

선정된 대상이 없으면 유도하지 않으며, 이 구간이 입력 방향 회전을 허용하지도 않는다. 수동 락온이 있으면 락온 회전이 우선한다. 공격 종료·취소·다음 공격 시작 시 유도 상태를 초기화한다.

| `Ter Attack Aim Guide` 항목 | 초기값 | 의미 |
|---|---:|---|
| `TargetSearchDistance` | 0 (프로필 300cm) | 공격 시작 때 대상을 고르는 거리 |
| `TargetSearchSideAngle` | 0 (프로필 45°) | 공격 시작 때 대상을 고르는 한쪽 각도. 30이면 좌우 30°씩 총 60° |
| `TurnSpeed` | 270°/s | 유도 중 최대 회전 속도 |
| `EndGuideDistance` | 30cm | 이 간격 이하로 붙으면 유도 종료 |
| `EndGuideAngle` | 90° | 대상이 이 각도 밖으로 빠지면 유도 종료 |

## 공중 공격과 적 캡슐

점프 내려찍기(`AM_Burst_JumpSmash`, 버스트 4타)처럼 공중에서 루트 모션으로 전진하는 공격은, Flying·Falling 중 적(Enemy 오브젝트 타입)의 충돌 실린더 옆면에서 수평 전진만 멈춘다. 내려오는 동작은 그대로 두어 적 머리 위에 올라타지 않는다. 착지 거리는 Motion Warping 타겟 없이 애니메이션 원래 궤적을 쓴다.

- `Ter Attack Movement`(Airborne) 구간이 끝나면 Falling으로 바뀌며, Falling 중에는 엔진이 루트 모션의 Z를 무시하고 중력만 적용한다. 구간 끝에 아직 공중이면 내려찍기가 공중에서 나간다.
- Motion Warping `Skew Warp`의 `Ignore Z Axis`는 목표 높이를 현재 높이로 잡아 내려오는 동작을 상쇄한다. 거리가 먼 대상일수록 공중에 남아 위 문제가 생겼으므로 이 공격에는 쓰지 않는다.
- 확인: 플레이어 Debug Component의 `DebugMode = Capsule`에서 캡슐 궤적, 이동 모드 전환 시점·높이, 적 앞 정지 지점을 볼 수 있다.

## 관련 코드

- [Movement Component](../../../../Source/TerGame/Player/Component/TerCharacterMovementComponent.cpp): 대상 선정, 이전 대상 보너스, 회전 보정과 가림 검사.
- [Movement Profile](../../../../Source/TerGame/Player/Data/TerCharacterMovementProfile.h): bool 및 튜닝값.
- [Player Debug Component](../../../../Source/TerGame/Player/Component/TerPlayerDebugComponent.cpp): 대상 기록, 진단 텍스트와 Sphere 표시.
- [공격 Ability](../../../../Source/TerGame/Player/Combat/Abilities/TerGameplayAbility_Attack.cpp): 공격 시작·종료와 기존 전진 처리.
- [Aim Guide Notify](../../../../Source/TerGame/Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerAttackAimGuide.h): 돌진 유도 구간과 튜닝값.
