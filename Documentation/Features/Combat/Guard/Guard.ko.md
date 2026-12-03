# 플레이어 가드

기준일: 2026-11-13. 현재 C++ 구현 기준이며, 아래 기본값은 DA·BP에서 변경할 수 있다.

## 2026-11-13 작업 정리

- 퍼펙트 가드는 정지용 전신 Left/Right와 이동용 상체 Left/Right 그룹으로 구성한다. 좌우 선택은 횟수 대신 공통 유지시간 `PerfectGuardSideHoldDuration`으로 결정한다. 첫 퍼가부터 실제 시간 기준으로 좌·우 구간을 반복하며 연속 상태 종료 시 Left부터 초기화한다.
- 기존 퍼가 모션 재생 중 다음 퍼가가 들어오면 이전 모션을 잔상으로 남긴다. 첫 퍼가에는 잔상이 없으며, 연속 재생은 새 몽타주의 `ChainStart`부터 시작한다.
- 잔상 포즈는 DA에서 현재 플레이어 포즈 또는 이전 몽타주의 `ChainStart` 포즈로 선택한다. `ChainStart` 포즈는 고정 자세이며 상체·걷기 하체를 별도로 합성하지 않는다.
- 잔상 위치는 원 중심 Offset과 수평 원 내부 랜덤 반경으로 조절한다. 높이는 Z Offset으로만 변경하며 몸·무기·페이드·소멸 기준점에 함께 적용한다.
- Moving Parry 대상은 리액션 태그 목록으로 분류한다. 대상 공격은 정지/이동 여부와 무관하게 이동 허용·퍼가 넉백 생략·전용 슬로우·이펙트를 사용하고, 실제 모션만 정지 전신/이동 상체로 나눈다.
- 가드 이펙트와 슬로우 커브·지속시간은 가드 DA에서 관리한다. Heavy Guard Dust의 루프 효과는 유지하고 별도 Loop Duration·Fade Out Time 제어는 제거했다.
- 잔상 풀이 모두 사용 중이면 새 잔상만 생략한다. 가드 잔상은 실제 시간 수명을 사용하며, 현재 포즈 모드는 실제 무기 위치를 복사하고 `ChainStart` 모드는 추출 포즈의 소켓 본 위치로 무기를 배치한다.
- Player Debug 컴포넌트에서 `RifleShot` 상시 퍼펙트 가드 보정을 켜고 끌 수 있다. 기본값은 켜짐이며 일반 타이밍 판정과 드론 연속 패링은 유지한다.

설정 위치와 제한은 아래 콘텐츠 설정을 참고한다. 코드는 논리·참조·diff를 확인했으며, 이번 변경의 빌드·플레이 검증과 DA 값 조절은 별도로 진행해야 한다.

## 동작

- E를 누르면 지상에서 가드를 시작하고, 누르고 있는 동안 유지한다. 유지 자세와 이동은 AnimBP의 Blend Space가 담당한다.
- 소·중경직 중에는 새 가드 입력으로 피격 반응을 즉시 취소하고 가드한다. 대경직·가드 크래시·사망 중에는 시작할 수 없다.
- 퍼펙트 가드는 실제 E 입력 시점부터 `PerfectGuardDuration` 동안 판정한다. 성공이나 자동 가드 복귀로 시간이 갱신되지는 않는다. E를 놓으면 판정 구간도 닫힌다.
- 가드 가능한 공격이 방어 범위 안에서 들어오면 아래 결과를 적용한다.

| 결과 | 처리 |
|---|---|
| 퍼펙트 가드 | 체력·재생 장갑 피해 없이 방어하고 반격 Poise 피해를 적용한다. 성공 모션은 배열에서 직전 모션을 제외하고 선택한다. |
| 일반 가드 | 체력 대신 재생 장갑에 피해를 적용한다. 피격 모션은 배열에서 무작위로 선택하며 연속 중복을 허용한다. |
| 가드 크래시 | 일반 가드로 재생 장갑이 소진되거나, 이미 0인 상태에서 일반 가드하면 발생한다. 이미 0이면 체력 피해도 받는다. 모션은 Combat Component의 `GuardBroken` 설정을 사용한다. |

## 해제와 재입력

- 일반 가드 피격·퍼펙트 가드 성공 모션 중 E를 놓으면 해제를 예약한다. 반응 모션이 끝나도 입력이 없을 때 `EndMontage`를 재생한다.
- 대기 중 E를 다시 누르면 해제 예약을 취소하고 가드를 유지한다. 새 입력 기준으로 퍼펙트 가드 판정 구간을 연다.
- 반응 모션이 없으면 E 해제 즉시 `EndMontage`를 재생한다. 해제 모션 중에도 재입력으로 가드에 복귀할 수 있다.
- 낙하 시에는 해제 대기를 거치지 않고 가드 판정·모션·밀림을 정리한다. 착지 후 E를 계속 누르고 있으면 기존 입력 복귀 로직으로 가드를 다시 시작한다.
- 공격·대시·점프 등 기존 어빌리티 취소 경로도 적용된다.

## 행동 다이어그램

다이어그램은 정상 입력 흐름을 나타낸다. 낙하 시에는 어느 가드 단계에서든 즉시 종료한다.

```mermaid
flowchart TD
    Input["E 입력"] --> CanGuard{"지상·가드 가능 상태?"}
    CanGuard -->|아니오| Ignore["가드 시작 안 함"]
    CanGuard -->|예| Guard["가드 시작·유지 / 입력 기준 판정 구간 열기"]
    Guard -->|방어 가능한 피격| Window{"퍼펙트 가드 구간?"}
    Window -->|예| Perfect["퍼펙트 가드 모션·이펙트"]
    Window -->|아니오| Armor{"장갑 소진 또는 이미 0?"}
    Armor -->|예| Break["가드 크래시"]
    Armor -->|아니오| Hit["일반 가드 피격 모션·이펙트"]
    Perfect --> Guard
    Hit --> Guard
    Guard -->|E 해제| Reacting{"가드 반응 모션 재생 중?"}
    Reacting -->|예| Pending["해제 예약 / 모션 종료 대기"]
    Pending -->|E 재입력| Guard
    Pending -->|모션 종료·입력 없음| EndMotion["가드 해제 모션"]
    Reacting -->|아니오| EndMotion
    EndMotion -->|모션 종료| End["가드 종료"]
    EndMotion -->|E 재입력| Guard
```

## 콘텐츠 설정

### 퍼펙트 가드 좌우 교대와 교체 잔상

가드 DA의 `Moving Parry Reaction Tags` 목록으로 이동 패링을 분류한다. 공격의 `ReactionStage`가 목록의 태그 또는 그 하위 태그와 맞으면 Moving 모션·넉백 생략·이동 허용·전용 슬로우·이펙트 처리를 모두 사용한다. Light도 목록에 `Ter.Combat.Reaction.Light`를 등록해야 하며 코드에서 자동 허용하지 않는다. 목록에 없으면 기존 전신 퍼가를 사용한다. 선택 UI는 `Ter.Combat.Reaction` 계열만 표시하고, 다른 계열의 기존 값은 데이터 검증 오류로 처리한다.

이동 허용 공격은 이동 입력·대기 중인 이동 입력 또는 수평 속도(1cm/s 초과)가 있으면 상체 모션을 사용하고, 정지 중에는 전신 모션을 사용한다. 비허용 공격은 이동 상태와 무관하게 기존 전신 모션을 사용한다. 모든 모션은 하나의 Left/Right 시간 구간을 공유한다. 첫 성공 시 실제 시간을 기록하고 `PerfectGuardSideHoldDuration`마다 Left/Right 구간을 반복한다. 기본값 0.3초는 첫 0.3초 Left, 다음 0.3초 Right이며, 퍼가 요청 시 해당 구간의 방향을 선택한다. 중간에 퍼가가 없어도 연속 상태가 유지되는 동안 구간은 흐르고, 재생할 때마다 시작 시간을 갱신하지 않는다. 슬로우의 영향을 받지 않으며 0.001초보다 작은 값은 0.001초로 처리한다. 각 그룹에서는 직전에 성공적으로 재생한 몽타주를 제외하고 선택하며, 후보가 하나면 그 몽타주를 사용한다.

첫 퍼가는 몽타주 처음부터 재생한다. 연속 퍼가로 모션을 교체할 때는 새 몽타주의 `ChainStart` 섹션부터 시작하며, 섹션이 없으면 처음부터 재생한다. 전신·상체 모두 같은 규칙이다. 섹션 이전의 노티파이는 실행하지 않으므로 필요한 판정·연출 노티파이를 확인해야 한다.

`DA_GuardMotion_Katana`의 모션 설정은 다음과 같다.

| 항목 | 용도 |
|---|---|
| `Moving Parry Reaction Tags` (`MovingParryAttackTags`) | 이동 패링 대상 리액션 태그 목록. 공격의 `ReactionStage`와 매칭 |
| `PerfectGuardLeftMontages` / `PerfectGuardRightMontages` | 정지 또는 이동 비허용 공격의 전신 모션 |
| `PerfectGuardSideHoldDuration` | 좌·우 공통 구간 길이(실제 시간). 기본값 0.3초, 최소 0.001초이며 전신·상체가 공유. 기존 반복 횟수 설정을 대체 |
| `MovingPerfectGuardLeftMontages` / `MovingPerfectGuardRightMontages` | 이동 허용 공격을 이동 중 막을 때의 Upper Body 모션 |
| `PerfectGuardAfterimagePreset` | 교체 잔상의 수명·머티리얼·소멸 효과. 비우면 잔상 컴포넌트 기본값 |
| `bPerfectGuardAfterimageUseChainStart` | 켜면 이전 모션의 `ChainStart` 포즈, 끄면 현재 표시용 포즈. 기본값 꺼짐 |
| `PerfectGuardAfterimageOffset` | 플레이어 로컬 기준 원 중심 보정(cm). X 앞, Y 오른쪽, Z 위. 기본값 0 |
| `PerfectGuardAfterimageRandomRadius` | 중심에서 수평 원 내부에 배치할 랜덤 반경(cm). 기본값 0 |
| `LightGuardHitMontages` | Light 일반 가드 피격 전용. 퍼가 좌우 순서에 참여하지 않음 |

기존 `PerfectGuardMontages`, `AfterimageAttackStage`, `AfterimagePoses` 설정은 제거했다. 기존 `LightPerfectGuard*` 모션·이펙트·슬로우 필드는 `MovingPerfectGuard*`로 교체했다. 에셋은 자동 분류·이전하지 않으며, 사용자 컴파일·에디터 재실행 후 네 모션 그룹과 대상 리액션 태그, 이펙트·슬로우를 지정해야 한다. 요청할 그룹이 비어 있으면 반대 그룹이나 기존 목록으로 대체하지 않고 모션을 생략한다. 공격 데이터나 노티파이의 `ReactionStage`가 대상이며, 공격 식별용 `AttackTag`는 이 판별에 사용하지 않는다.

첫 퍼가에는 잔상이 없다. 기존 퍼가 몽타주 인스턴스가 재생 중일 때 다음 퍼가가 들어오면, 기존 모션을 중단하거나 새 모션을 재생하기 전에 잔상을 한 번 캡처한다. `bPerfectGuardAfterimageUseChainStart`가 꺼져 있으면 현재 평가된 표시용 포즈를 사용한다. 켜져 있으면 교체되는 이전 몽타주의 `ChainStart` 시작 시점 포즈를 추출하며, 섹션이 없으면 현재 표시용 포즈를 사용한다. 상체 몽타주도 저장된 전체 포즈를 추출하며 현재 걷기 하체와 별도로 합성하지 않는다. 추출은 비가산 단일 슬롯 몽타주만 지원하며, 지원하지 않는 몽타주는 잔상을 생략한다. 잔상은 고정 자세이며 남은 애니메이션을 재생하지 않는다.

현재 포즈 모드에서는 무기의 실제 월드 Transform을 함께 저장한다. `ChainStart` 모드에서는 추출한 포즈의 소켓 본 위치를 계산해 무기를 배치한다. 두 모드 모두 Action 무기의 `ActionSocketName`과 부착 보정을 반영한다. 보이는 전환 중 무기는 포함하지만 숨겨진 무기와 전환 Ghost는 캡처하지 않는다.

수명·페이드·소멸 시작은 실제 시간 기준이다. 저스트 회피 슬로우 중에도 프리셋의 Lifetime을 사용한다. 모든 풀 슬롯이 사용 중이면 잔상만 생략하고 다음 퍼가 모션 재생과 좌우 교대는 계속한다.

위치 보정은 생성 시 한 번 계산한다. 플레이어의 Yaw 방향으로 원 중심 Offset을 회전하고, 그 중심의 수평 원 내부에서 랜덤 위치를 뽑는다. 반경은 높이를 바꾸지 않으며 Z Offset만 높이에 적용한다. 현재 포즈·`ChainStart` 모드 모두 몸·추가 부위·무기에 같은 보정을 적용하고, 페이드와 소멸 효과의 기준점도 함께 이동한다. 회피·노티파이 등 다른 잔상은 위치 보정 기본값 0을 사용한다.

자연 종료와 가드 해제·취소·다른 피격 반응에서는 연속 퍼가 상태를 초기화해 다음 성공을 Left부터 시작한다. 자연스러운 종료 블렌드 중에도 모션이 재생 중이면 교대를 이어가며, 외부 중단은 인스턴스 ID를 확인한다. 이동 비허용 공격의 기존 가드 해제 대기는 유지한다.

이동 허용 공격은 정지/이동 모션과 무관하게 루트모션·회복 경직·밀림을 적용하지 않는다. 정지 전신 모션 도중 유효한 이동 입력이 들어오면 전신 모션을 블렌드 아웃하고 가드 이동으로 복귀한다. 이때 잔상은 생성하지 않고 연속 상태를 초기화하므로 다음 퍼가는 Left부터 시작한다. 이미 상체 모션이면 이동 입력으로 끊지 않는다. 이동 비허용 공격은 기존 충격·밀림 처리를 사용한다.

### 기존 가드 설정

퍼펙트 가드 슬로우의 커브와 실제 시간 기준 지속시간은 Combat Component 대신 가드 DA에서 관리한다.

- `Guard | Perfect Guard Slow Motion`: 이동 패링 비허용 공격의 `Perfect Guard Slow Motion Curve` / `Duration`.
- `Guard | Moving Parry | Slow Motion`: 이동 허용 공격의 `Moving Perfect Guard Slow Motion Curve` / `Duration`. 정지 전신 모션을 사용해도 이 설정을 사용한다.
- 지속시간을 0으로 지정하면 해당 종류의 슬로우를 끈다. 회피 슬로우는 기존 Combat Component 설정을 유지한다.

이전 BP 설정은 `/Game/Ter/Player/Curvs/Curv_PerfectGuard_TimeDelay`, 지속시간 `0.3초`였다. 사용자 컴파일·에디터 재실행 후 `scripts/MigrateGuardSlowMotion.py`를 에디터 Python에서 한 번 실행하면 카타나 가드 DA로 이전한다. 이동 허용 공격용 커브는 기존 에셋 이름 `Curv_LightPerfectGuard_TimeDelay`를 유지하고 `MovingPerfectGuardSlowMotionCurve`에 연결한다. 없으면 원본에서 복제한다. 두 지속시간은 우선 기존 값으로 시작한다. 새 DA 필드의 C++ 기본값은 `0.35초`와 기존 기본 커브이며, 스크립트 실행 전에는 BP의 커스텀 설정이 자동 이전되지 않는다. 재실행하면 두 지속시간과 커브 참조를 이전 초기값으로 다시 설정한다.

`Guard | Light`의 `Light Guard Hit Montages`는 Light 일반 가드 피격에만 사용한다. 경직·밀림 없이 재생하며, 직전 몽타주는 제외하고 선택한다. 가드 해제·종료 또는 다른 반응에서는 기존 상체 반응을 정리하고, 재생 인스턴스의 루트모션은 비활성화한다. 비우면 기존 일반 가드 처리를 유지한다. 퍼가의 이동 허용 태그 판별과는 별도다.

카타나는 `/Game/Ter/Player/TestAnims/Hits/GhostSamurai_Bundle/Left/Bullet/`의 `GhostSamurai_DefenseL_Hit01_Root_Montage`, `GhostSamurai_DefenseL_Hit02_Root_Montage`를 등록한다. 두 에셋의 슬롯은 `UpperSlot`이며, AnimBP에서 이 슬롯을 상체에 블렌딩해야 한다. 새 필드는 사용자 컴파일·에디터 재실행 후 설정한다.

무기의 Animation Data Fragment에 연결된 `UTerGuardMotionData`에서 설정한다.

| 항목 | C++ 기본값 / 용도 |
|---|---|
| `StartMontage` / `EndMontage` | 가드 시작 / 해제 모션, 필수 |
| 전신·이동 상체 퍼가 Left/Right 네 그룹 | 퍼가 성공 시 공유 좌우 순서로 선택 |
| `GuardHitMontages` | Light 상체 반응을 사용하지 않는 일반 가드 피격 모션 |
| `PerfectGuardDuration` | 0.2초 |
| `ImpactReferencePoiseDamage` | 100, 최대 충격에 도달하는 입력 Poise Damage |
| `MinGuardPlayRate` / `MaxGuardPlayRate` | 0.8 / 1.5, 강한 공격일수록 느리게 재생 |
| `MaxGuardPushbackDistance` | 60cm, 최대 밀림 거리 |
| `GuardPushbackDuration` | 0.2초, Lerp 형태로 밀리는 시간 |
| `PerfectGuardPushbackMultiplier` | 0.5, 퍼펙트 가드 밀림 거리 배율 |

충격 강도는 `Clamp(입력 Poise Damage / 기준값, 0, 1)`이다. 일반 가드와 이동 비허용 퍼가는 이 강도로 재생속도와 밀림 거리를 정한다. 밀림은 공격 진행 방향의 수평 방향으로 적용한다.

Niagara 지정은 가드 DA의 `Guard | Effects`에서 관리한다: `GuardHitEffect`, `PerfectGuardEffect`, `MovingPerfectGuardEffect`, `GuardBreakEffect`. 무기 BP의 `UTerGuardEffectComponent`에는 생성 위치·스케일과 `EffectRotationOffset`만 남는다. 생성 방향은 캐릭터 정면에 회전 보정을 더하며, 기본 Yaw -90도는 이펙트의 +Y 방향을 정면에 맞추는 값이다.

이동 허용 공격의 퍼가는 정지/이동 모션과 무관하게 DA의 `MovingPerfectGuardEffect`를 사용한다. 비우면 `PerfectGuardEffect`를 사용한다. 일반 가드는 `GuardHitEffect`를 사용한다. 컴포넌트의 재생 함수에는 사용할 `GuardMotion` DA와 해당 공격의 이동 허용 여부를 전달한다. Blueprint 직접 호출은 새 DA 입력과 `bMovingParryAttack` 입력을 확인해야 한다.

사용자 컴파일·에디터 재실행 후 `scripts/MigrateGuardEffects.py`를 에디터 Python에서 한 번 실행하면 기존 카타나 BP 설정을 DA에 저장한다. 캡처된 값은 일반 가드 `NS_TerParry`, 퍼가 `NS_TerPerfectParry`, 가드 브레이크 `NS_TerGuardBreak`, 이동 허용 공격 전용은 비어 있음이다. 스크립트 실행 전에는 이펙트 지정값이 자동 이전되지 않는다. 재실행하면 이 네 값을 캡처 당시 값으로 덮어쓴다.

`Ter Perfect Guard Window` Notify는 비활성화되어 제거 가능하다. `Ter Guard Recovery (Deprecated)`도 현재 복귀 조건에서 사용하지 않아 제거 가능하며, 기존 에셋 참조를 위해 클래스만 유지한다. 사운드·이펙트 등 다른 연출용 Notify는 별도로 유지한다.

### Heavy Guard Dust

가드 DA의 `Guard | Heavy | Dust`에서 `HeavyGuardDustBurstEffect`, `HeavyGuardDustLoopEffect`, `HeavyGuardDustSockets`를 설정한다. Burst는 시작 시 한 번 생성하고, Loop는 밀리는 동안 소켓에 붙여 재생한다. 밀림 종료·가드 정리 시 루프를 비활성화하고 남은 파티클은 Niagara 설정에 따라 소멸한다. 별도의 `HeavyGuardDustLoopDuration`, `HeavyGuardDustFadeOutTime` 설정은 제거했으며 루프 이펙트 자체는 유지한다.

### 원거리 상시 퍼펙트 가드 디버그

Player Debug 컴포넌트의 `Ter | Debug | Guard` → `Always Perfect Guard Ranged Attacks` (`bAlwaysPerfectGuardRangedAttacks`)로 조절한다. 기본값은 `true`다. Player Debug 컴포넌트는 에디터 전용이라 패키지 빌드에는 없으며, 컴포넌트가 없으면 켜짐으로 동작한다.

- 켜짐: 가드 중 들어온 `RifleShot`을 타이밍과 무관하게 퍼펙트 가드로 처리한다. 가드 가능 여부와 방어 범위 검사는 유지한다.
- 꺼짐: `RifleShot`도 일반 퍼펙트 가드 타이밍 판정을 사용한다. 타이밍 밖이면 일반 가드로 처리한다.
- 드론 연속 패링 판정은 별도로 유지한다. 옵션 이름과 달리 모든 원거리 공격에 자동 적용하는 기능은 아니다.
- Player Debug 컴포넌트가 없으면 기존 보정 동작을 유지한다. `DebugMode` 표시 모드와 독립적으로 적용한다.

## 구현 위치와 확인 범위

- `TerGameplayAbility_Guard`: 입력·일반 가드 피격 모션·해제 대기·밀림·이펙트 호출.
- `TerPlayerCombatComponent`: 공격의 리액션 태그 판별, 정지/이동 퍼가 모션 선택, 인스턴스 추적, 좌우 교대, 교체 전 잔상 요청과 종료 정리.
- `TerPlayerAbilitySystemComponent`: 실제 입력 시간과 누른 상태 기록, 자동 가드 복귀.
- `TerPlayerDamageReceiverComponent` / `TerCombatComponent`: 방어 결과·가드 크래시·반응 모션 관리.
- `TerPlayerDebugComponent`: `RifleShot` 상시 퍼펙트 가드 보정 옵션.
- `TerPlayerAfterimageComponent`: 현재/몽타주 포즈 캡처, 몸·무기 위치 보정, 풀·수명·페이드·소멸 처리.
- `TerCharacter::OnMovementModeChanged`: 낙하 시 가드 취소.

소스 흐름과 설정 선언을 확인해 작성했다. 빌드·PIE 검증은 수행하지 않았다.

에셋 연결 후 확인할 항목:

1. 첫 전신·상체 퍼가는 각각 Left를 재생하고 잔상을 만들지 않는다.
2. 유지시간 0.3초에서 첫 구간은 Left, 다음 구간은 Right이며 이후 반복한다. 같은 구간의 퍼가는 같은 방향을 사용하고 교체마다 잔상을 남긴다. 요청이 없는 구간을 지나도 최초 시작 시간 기준으로 선택하며 슬로우 중에도 실제 시간을 사용한다.
3. 전신·상체 모션을 섞어도 시간 구간을 공유하며, 연속 재생이 구간 시작 시간을 갱신하지 않는다.
4. 자연 종료, 가드 해제·재입력, 대시·점프·피격·사망 후에는 Left부터 다시 시작한다.
5. Light 일반 가드 피격은 기존 상체 반응이고, 다음 퍼가는 Left부터 시작한다.
6. 풀을 모두 사용 중이어도 다음 퍼가 모션은 정상 재생하며, 저스트 회피 전후 잔상도 프리셋 수명대로 사라진다.
7. 같은 몽타주를 일반 Light 가드와 퍼가 목록에 넣어도 이전 인스턴스 정리가 새 인스턴스를 끊지 않는다.
8. 첫 퍼가는 처음부터, 연속 교체는 `ChainStart`부터 재생한다. 섹션이 없는 몽타주와 자연 종료 후 재시작은 처음부터 재생한다.
9. 목록에 지정한 리액션 및 하위 리액션 공격은 정지 시 전신, 이동 시 상체를 사용하고 같은 Moving 이펙트·슬로우를 쓴다. 목록에 Light가 없으면 Light도 기존 전신 퍼가를 사용한다.
10. 이동 허용 전신 모션 도중 이동 입력을 넣으면 모션을 정리하고 이동한다. 상체 모션은 이동 입력으로 끊기지 않는다.
11. 잔상 포즈 옵션을 끄면 현재 포즈, 켜면 이전 모션의 `ChainStart` 포즈를 사용한다. 해당 섹션이 없으면 현재 포즈를 사용하며, 상체 몽타주의 하체 자세도 확인한다.
12. Offset과 반경이 0이면 기존 위치에 생성한다. 중심을 옮기고 반경을 설정하면 현재 포즈·`ChainStart` 모두 수평 원 내부에 배치되며, 방향 전환 시 중심도 플레이어 Yaw를 따른다. 몸과 무기의 상대 위치 및 페이드·소멸 효과가 함께 이동하는지 확인한다.
13. Player Debug 옵션을 켜면 가드 범위 내 `RifleShot`은 상시 퍼가가 된다. 끄면 타이밍 안에서는 퍼가, 밖에서는 일반 가드가 되며 드론 연속 패링은 유지한다.
14. Heavy Guard Dust의 루프가 밀림 중 유지되고 종료·취소 시 비활성화되어 Niagara 설정대로 소멸하는지 확인한다.
