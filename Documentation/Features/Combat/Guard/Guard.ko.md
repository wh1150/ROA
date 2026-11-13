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

### 이동 가능한 퍼펙트 가드 잔상

`DA_GuardMotion_Katana`의 `Guard | Perfect Guard Afterimage`에서 설정한다.

- `Afterimage Attack Stage`: 임시 대상은 `Ter.Combat.Reaction.Light`. 현재는 공격의 ReactionStage를 비교하며, 전용 분류 태그를 도입할 때는 `IsAfterimagePerfectGuard()`의 판별 부분을 교체한다.
- `Afterimage Poses`: 잔상용 몽타주와 `Start Time` / `End Time`(초) 목록. 항목 하나를 무작위 선택한 뒤 그 시간 범위에서 포즈 하나를 추출한다. 두 시간을 같게 지정하면 고정 포즈다.
- `Perfect Guard Afterimage Preset`: 기존 `TerAfterimagePreset`을 지정해 수명·머티리얼·소멸 효과를 관리한다. 비우면 캐릭터 잔상 컴포넌트의 기본 설정을 사용한다. 한 번에 한 개를 생성하므로 프리셋의 생성 간격은 반복 생성에 사용하지 않는다.

목록이 비어 있으면 기존 퍼펙트 가드를 유지한다. 설정된 대상 공격의 퍼펙트 가드에서는 본체의 기존 성공 몽타주와 밀림을 생략하고, 기존 AnimBP의 가드 이동을 유지한다. Light 상체 모션은 아래 별도 설정을 사용한다. 성공 사운드·이펙트·슬로모션은 기존 처리를 사용하며, 일반 가드에서는 잔상을 생성하지 않는다.

지정 포즈 잔상은 가드 진입으로 손으로 이동 중인 실제 Action 무기도 포함한다. 원본 무기의 전환 위치·일시적인 숨김 대신 목표 손 부착 Transform을 사용한다. 기존 대시·노티파이 잔상은 손에 도착한 무기만 캡처한다.

가드 지정 포즈 잔상의 수명·페이드·소멸 시작 시점은 실제 시간 기준이다. 따라서 저스트 회피 슬로우 도중에 생성해도 프리셋의 Lifetime만큼 유지된다. `M_AfterImage_Fresnel_Upper`의 기본 불투명도도 기존 수명 페이드와 높이 마스크를 곱해 수명이 끝나면 0이 되도록 연결한다.

무기 잔상은 가드 DA의 `ActionSocketName`으로 설정된 실제 부착 소켓과 목표 부착 보정을 사용한다. 몽타주 포즈는 표시용 메시 기준으로 추출하고, 소켓의 본 계층과 로컬 보정으로 위치를 계산한다. `SK_Complete`에 `weapon_r` 본이 없어도 표시용 `SK_Torso`의 샘플 포즈로 무기 위치를 구한다.

포즈는 단일 슬롯·비가산 몽타주에서 추출하며, 잔상 메시와 본 계층이 호환되어야 한다. 몽타주 노티파이와 루트 이동은 실행하지 않는다. 본체 AnimBP의 라이브 IK 리타겟 결과를 캡처하는 방식은 아니므로 최종 자세와 무기 정렬은 에디터에서 확인해야 한다.

첫 설정에는 기존 `PerfectGuardMontages`의 패링 몽타주를 사용해도 된다. 새 애니메이션은 필수가 아니다. 가드 자세가 선명한 구간을 지정하고, 가드 이동 중 Light 퍼가·연속 퍼가·가드 해제·다른 강도의 퍼가를 확인한다.

새 C++ 필드를 추가했으므로 사용자 컴파일 및 에디터 재실행 후 에셋에 값을 입력한다.

### 기존 가드 설정

퍼펙트 가드 슬로우의 커브와 실제 시간 기준 지속시간은 Combat Component 대신 가드 DA에서 관리한다.

- `Guard | Perfect Guard Slow Motion`: Light 이외 공격의 `Perfect Guard Slow Motion Curve` / `Duration`.
- `Guard | Light | Perfect Guard Slow Motion`: Light 공격의 `Light Perfect Guard Slow Motion Curve` / `Duration`. 잔상·상체 모션 목록 설정 여부와 무관하게 Light 공격이면 이 설정을 사용한다.
- 지속시간을 0으로 지정하면 해당 종류의 슬로우를 끈다. 회피 슬로우는 기존 Combat Component 설정을 유지한다.

이전 BP 설정은 `/Game/Ter/Player/Curvs/Curv_PerfectGuard_TimeDelay`, 지속시간 `0.3초`였다. 사용자 컴파일·에디터 재실행 후 `scripts/MigrateGuardSlowMotion.py`를 에디터 Python에서 한 번 실행하면 카타나 가드 DA로 이전한다. Light용 커브는 `Curv_LightPerfectGuard_TimeDelay`로 복제해 별도로 편집할 수 있다. 두 지속시간은 우선 기존 값으로 시작한다. 새 DA 필드의 C++ 기본값은 `0.35초`와 기존 기본 커브이며, 스크립트 실행 전에는 BP의 커스텀 설정이 자동 이전되지 않는다. 스크립트를 다시 실행하면 DA의 두 지속시간과 커브 참조를 이전 초기값으로 다시 설정한다.

`Guard | Light`의 `Light Guard Hit Montages`에 상체 몽타주를 지정하면 Light 일반 가드와 퍼펙트 가드에서 경직·밀림 없이 재생한다. 직전에 재생한 몽타주는 제외하고 선택하며, 가드 해제·종료 또는 다른 반응이 들어오면 기존 상체 반응을 정리한다. 재생 인스턴스의 루트모션은 비활성화한다. 목록이 비어 있으면 기존 처리를 유지하며, 잔상 퍼가의 잔상 설정은 별도로 적용된다.

카타나는 `/Game/Ter/Player/TestAnims/Hits/GhostSamurai_Bundle/Left/Bullet/`의 `GhostSamurai_DefenseL_Hit01_Root_Montage`, `GhostSamurai_DefenseL_Hit02_Root_Montage`를 등록한다. 두 에셋의 슬롯은 `UpperSlot`이며, AnimBP에서 이 슬롯을 상체에 블렌딩해야 한다. 새 필드는 사용자 컴파일·에디터 재실행 후 설정한다.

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

Niagara 지정은 가드 DA의 `Guard | Effects`에서 관리한다: `GuardHitEffect`, `PerfectGuardEffect`, `LightPerfectGuardEffect`, `GuardBreakEffect`. 무기 BP의 `UTerGuardEffectComponent`에는 생성 위치·스케일과 `EffectRotationOffset`만 남는다. 생성 방향은 캐릭터 정면에 회전 보정을 더하며, 기본 Yaw -90도는 이펙트의 +Y 방향을 정면에 맞추는 값이다.

Light 퍼펙트 가드는 DA의 `LightPerfectGuardEffect`를 사용한다. 비우면 `PerfectGuardEffect`를 사용한다. Light 판별은 공격의 ReactionStage 기준이며, 잔상이나 상체 모션 목록 설정 여부와는 무관하다. 일반 가드는 `GuardHitEffect`를 사용한다. 컴포넌트의 재생 함수에는 사용할 `GuardMotion` DA를 전달한다. 기존 Blueprint에서 함수를 직접 호출했다면 새 DA 입력도 연결해야 한다.

사용자 컴파일·에디터 재실행 후 `scripts/MigrateGuardEffects.py`를 에디터 Python에서 한 번 실행하면 기존 카타나 BP 설정을 DA에 저장한다. 캡처된 값은 일반 가드 `NS_TerParry`, 퍼가 `NS_TerPerfectParry`, 가드 브레이크 `NS_TerGuardBreak`, Light 전용은 비어 있음이다. 스크립트 실행 전에는 이펙트 지정값이 자동 이전되지 않는다. 재실행하면 이 네 값을 캡처 당시 값으로 덮어쓴다.

`Ter Perfect Guard Window` Notify는 비활성화되어 제거 가능하다. `Ter Guard Recovery (Deprecated)`도 현재 복귀 조건에서 사용하지 않아 제거 가능하며, 기존 에셋 참조를 위해 클래스만 유지한다. 사운드·이펙트 등 다른 연출용 Notify는 별도로 유지한다.

## 구현 위치와 확인 범위

- `TerGameplayAbility_Guard`: 입력·모션 선택·해제 대기·밀림·이펙트 호출.
- `TerPlayerAbilitySystemComponent`: 실제 입력 시간과 누른 상태 기록, 자동 가드 복귀.
- `TerPlayerDamageReceiverComponent` / `TerCombatComponent`: 방어 결과·가드 크래시·반응 모션 관리.
- `TerCharacter::OnMovementModeChanged`: 낙하 시 가드 취소.

소스 흐름과 설정 선언을 확인해 작성했다. 빌드·PIE 검증은 수행하지 않았다.
