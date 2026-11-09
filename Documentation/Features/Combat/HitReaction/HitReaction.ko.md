# 피격 모션 작업 정리

기준일: 2026-11-09

## 개요

피격 모션이 끝나기 전에 플레이어가 다시 행동할 수 있도록, 몽타주에 **`EndHitReaction` 노티파이**를 넣어 경직 종료 시점을 따로 지정한다. 애니메이션 길이와 실제 경직 시간을 분리하는 방식이다.

- 적용 대상: 플레이어의 Medium · Large · Falldown 피격. Light는 원래 행동을 막지 않아 제외.
- 초기 구현은 피격 경직 조기 해제와 방향 디버그 추가 작업이며, 이후 develop 병합으로 재피격 규칙이 바뀌었다. 아래 동작은 2026-11-09의 현재 C++와 대조했다.
- 2026-11-09 에디터에서 Medium · Large의 F/B/L/R 몽타주 8개와 `AM_Falldown_HitAndGetup`의 종료 노티파이 배치를 확인했다.

## EndHitReaction 노티파이

노티파이는 **경직만 해제**하고, 모션 전환은 다음 행동이 시작될 때 처리한다. 에디터에서는 `Ter End Hit Reaction`으로 보인다.

| 구간 | 동작 |
| --- | --- |
| 노티파이 이전 | 경직 유지, 이동·공격·대쉬 차단 |
| 이후, 입력 없음 | 남은 회복 모션과 루트모션을 끝까지 재생 |
| 이후, 이동·공격·대쉬·가드 입력 | 남은 피격 모션을 블렌드아웃하고 그 행동으로 전환 |
| 이후, 새 피격 | 새 경직 상태와 모션으로 전환 |

```mermaid
flowchart LR
    Hit["피격 시작<br/>경직 유지, 행동 차단"] --> Notify["EndHitReaction<br/>경직만 해제, 모션 유지"]
    Notify --> Idle["입력 없음<br/>회복 모션·루트모션 끝까지 재생"]
    Notify --> Action["이동·공격·대쉬·가드<br/>이전 루트모션 차단 후 블렌드아웃"]
    Notify --> Rehit["새 피격<br/>회복 모션 정리 후 새 경직 시작"]
```

**왜 새 노티파이인가:** 기존 `CanMove`는 공격·가드에서 쓰고 있어, 피격 분기를 넣으면 기존 동작을 건드리게 된다. 피격은 이동뿐 아니라 공격·대쉬까지 허용하므로 이름도 따로 두는 편이 의도가 분명하다.

**코드 위치**

- `Combat/Notify/TerAnimNotify_EndHitReaction.h/.cpp`: 몽타주 인스턴스 ID를 담아 `UTerPlayerCombatComponent::EndHitReaction()` 호출. 브랜칭 포인트로 동작하고, 에디터 프리뷰에서는 발동하지 않는다.
- `TerCombatComponent::EndHitReaction()`: 현재 피격 인스턴스를 '회복 모션'으로 넘기고 `FinishReaction()`으로 경직 해제. 모션은 멈추지 않는다.
- `TerCombatComponent::StopHitRecoveryMontage()`: 회복 모션의 루트모션을 끄고 몽타주 자체 블렌드아웃 설정으로 정지.
- `StopHitRecoveryMontage()` 호출처: 이동 입력(`TerCharacter`), 대쉬, 공격, 가드 어빌리티, 새 피격 시작, 사망.

## 안정성 처리

핵심은 두 가지다. 이전 피격이 새 경직을 풀지 못하게 막고, 루트모션은 이전 피격 모션에서만 끈다.

**새 피격 보호**

- 노티파이가 보낸 **몽타주 인스턴스 ID**가 현재 피격 인스턴스와 같을 때만 경직을 푼다. 몽타주 에셋만 비교하면 같은 모션이 연속 재생될 때 구분할 수 없다.
- 경직을 풀 때 `ReactionAnimationSerial`을 올려, 이전 모션의 종료 콜백이 새 피격 상태를 초기화하지 못하게 한다.
- 새 피격이 시작되면 남아 있던 회복 모션을 먼저 정리한다.

**남은 루트모션 정리**

- 노티파이 시점에는 루트모션을 끄지 않는다. 입력이 없으면 넘어지거나 밀려나는 이동이 그대로 재생된다.
- 행동이 시작되면 이전 피격 인스턴스에만 `PushDisableRootMotion()`을 걸고 블렌드아웃한다. 블렌드 중에도 이전 넉백 이동이 다음 행동에 섞이지 않는다.
- 캐릭터 공통 루트모션 모드를 Ignore로 바꾸지 않았다. 그러면 새 공격이나 새 피격의 루트모션까지 막힌다.

## 경직·면역 규칙

피격 반복은 세 가지가 따로 제어한다. Poise 시간 면역, Falldown 상태 면역, 경직 우선순위 규칙이다. `EndHitReaction`은 현재 경직을 종료하므로 Falldown 상태 면역도 끝나지만, Poise 시간 면역 타이머를 해제하지는 않는다.

| 항목 | 막는 것 | 기본값 | EndHitReaction과의 관계 |
| --- | --- | --- | --- |
| `ReactionImmunityDuration` (`TerPoiseComponent`) | Poise가 깨진 뒤 Poise 피해. HP·장갑 피해는 그대로 받음 | 0.7초 (C++). BP에서 변경 가능, 0이면 비활성 | 무관. 타이머는 계속 흐름 |
| Falldown 상태 면역 | Falldown 중 추가 피격 | — | 노티파이 시점에 해제 |
| 경직 우선순위 (`TerCombatComponent::BeginReaction`) | 새 경직 요청을 받을지 결정 | 아래 표 | 노티파이 이후에는 이전 경직의 우선순위 제한이 사라짐. 새 피격·Poise 파괴 등의 기존 조건은 별도로 필요 |

2026-11-09 에디터 조회에서 `BP_PlayerCharacter`와 `BP_PlayerCharacter_SchoolGirl`의 `ReactionImmunityDuration`은 모두 **0.1초**였다. 이는 BP에 저장된 값이며 C++ 기본값 0.7초와 다르다. 맵 인스턴스나 다른 파생 BP의 오버라이드는 별도로 확인한다. 노티파이 이후에도 시간 면역이 남아 있으면 Poise 피해를 받지 않으므로, 실제 새 경직은 아래 재피격 조건을 함께 따른다.

**경직 중 재피격 (develop 머지 이후)** — 새 피격으로 Poise가 다시 깨져야 적용된다.

| 현재 경직 | 새 피격 | 머지 이전 | 현재 |
| --- | --- | --- | --- |
| Medium | Medium | 재시작 안 함 | Medium 재시작 |
| Medium | Light | 무시 | Medium을 새 피격 방향으로 재시작 |
| Large | Medium · Light | 무시 | Large를 새 피격 방향으로 재시작 |
| Medium | Large | Large로 전환 | 동일 |

일반 몬스터는 `TerAdaptivePoiseComponent`를 쓴다. 시간 면역 0초, Poise가 깨질 때마다 최대 Poise +10, 마지막 파괴 후 2초간 추가 파괴가 없으면 초기화된다.

## 작업 방법

새 피격 모션을 넣을 때는 몽타주에 노티파이를 하나 배치하고 아래 시나리오를 확인하면 된다.

**노티파이 배치**

1. Medium · Large · Falldown 몽타주에 `Ter End Hit Reaction`을 추가한다. 위치는 `Content/Ter/Player/TestAnims/Hits/Katana_Animations/Hit/` 아래 Medium · Large 폴더와 `AM_Falldown_HitAndGetup`.
2. 몸이 완전히 원래 자세로 돌아오는 지점이 아니라, **다시 발을 딛고 행동할 수 있어 보이는 지점**에 둔다. Falldown은 기상 구간에 둔다.
3. 노티파이가 없으면 예전처럼 모션이 끝날 때까지 경직이 유지된다.

**방향 테스트**

- Debug 컴포넌트: Debug Mode → Hit → `Debug Hit Direction Degrees`를 설정하고 F9. 플레이어가 바라보는 방향 기준이다.
- 콘솔: `TerPlayerHitSmall` / `TerPlayerHitMiddle` / `TerPlayerHitLarge` / `TerPlayerHitFalldown` + 각도 (예: `TerPlayerHitMiddle 90`). 데미지 없이 피격 반응만 요청한다.

| 각도 | 공격이 들어오는 방향 |
| --- | --- |
| 0 | 정면 |
| 90 | 오른쪽 |
| 180 | 뒤 |
| -90 | 왼쪽 |

**확인할 시나리오**

- [ ] 입력 없이 끝까지 재생되고 루트모션도 유지되는가
- [ ] 노티파이 직후 이동·공격·대쉬·가드로 자연스럽게 전환되는가
- [ ] 같은 방향 연속 피격
- [ ] 노티파이 직전·직후 재피격
- [ ] 노티파이 직후 루트모션 공격·대쉬에 이전 넉백 이동이 섞이지 않는가

## 남은 작업과 주의사항

- [ ] `ReactionImmunityDuration` 값 조정 또는 제거 검토. 기본 Poise 컴포넌트는 보스 등과 공유하므로, 먼저 플레이어 BP에서만 낮춰(예: 0.3초) 비교한다.
- [x] 플레이어 BP 두 개의 저장된 면역 시간 확인: 2026-11-09 조회 기준 모두 0.1초.
- [ ] 위 시나리오 런타임 테스트. 코드 작업 당시에는 diff 검사만 했다.

주의: 노티파이는 `UTerPlayerCombatComponent`를 찾아 호출하므로 몬스터 몽타주에 넣어도 동작하지 않는다.

이번 문서 갱신에서는 노티파이와 경직·루트모션·면역 처리의 코드 경로 및 위 에셋 설정을 읽기 전용으로 확인했다. 코드·uasset 수정, 빌드, 자동화 테스트, 위 시나리오의 PIE 검증은 실행하지 않았다.
