# 플레이어 가드

기준일: 2026-10-12. 현재 C++ 구현 기준이며, 아래 기본값은 DA·BP에서 변경할 수 있다.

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

무기의 Animation Data Fragment에 연결된 `UTerGuardMotionData`에서 설정한다.

| 항목 | C++ 기본값 / 용도 |
|---|---|
| `StartMontage` / `EndMontage` | 가드 시작 / 해제 모션, 필수 |
| `PerfectGuardMontages` / `GuardHitMontages` | 성공 / 일반 가드 피격 모션 배열 |
| `PerfectGuardDuration` | 0.2초 |
| `ImpactReferencePoiseDamage` | 100, 최대 충격에 도달하는 입력 Poise Damage |
| `MinGuardPlayRate` / `MaxGuardPlayRate` | 0.8 / 1.5, 강한 공격일수록 느리게 재생 |
| `MaxGuardPushbackDistance` | 60cm, 최대 밀림 거리 |
| `GuardPushbackDuration` | 0.2초, Lerp 형태로 밀리는 시간 |
| `PerfectGuardPushbackMultiplier` | 0.5, 퍼펙트 가드 밀림 거리 배율 |

충격 강도는 `Clamp(입력 Poise Damage / 기준값, 0, 1)`이다. 일반·퍼펙트 가드 모두 이 강도로 재생속도와 밀림 거리를 정한다. 밀림은 공격 진행 방향의 수평 방향으로 적용한다.

무기 BP에는 `UTerGuardEffectComponent`를 추가하고 위치·스케일을 보면서 조절한다. `GuardHitEffect`와 `PerfectGuardEffect`에 각각 Niagara를 지정한다. 생성 방향은 캐릭터 정면에 `EffectRotationOffset`을 더하며, 기본 Yaw -90도는 이펙트의 +Y 방향을 정면에 맞추는 값이다. 이펙트 전용 소켓이나 DA는 사용하지 않는다.

`Ter Perfect Guard Window` Notify는 비활성화되어 제거 가능하다. `Ter Guard Recovery (Deprecated)`도 현재 복귀 조건에서 사용하지 않아 제거 가능하며, 기존 에셋 참조를 위해 클래스만 유지한다. 사운드·이펙트 등 다른 연출용 Notify는 별도로 유지한다.

## 구현 위치와 확인 범위

- `TerGameplayAbility_Guard`: 입력·모션 선택·해제 대기·밀림·이펙트 호출.
- `TerPlayerAbilitySystemComponent`: 실제 입력 시간과 누른 상태 기록, 자동 가드 복귀.
- `TerPlayerDamageReceiverComponent` / `TerCombatComponent`: 방어 결과·가드 크래시·반응 모션 관리.
- `TerCharacter::OnMovementModeChanged`: 낙하 시 가드 취소.

소스 흐름과 설정 선언을 확인해 작성했다. 빌드·PIE 검증은 수행하지 않았다.
