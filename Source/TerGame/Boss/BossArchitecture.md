# 보스 기반 코드와 UML

## 범위

UE 5.8 / 단일 플레이 프로토타입의 C++ 기반이다. 현재 보스는 Crunch이며, 다음 보스도 `ABossBaseCharacter`를 상속할 수 있다.
기존 `UTerAbilitySystemComponent`, `UTerGameplayAbility`, `UTerAttributeSet`, `UTerAbilitySet`을 활용한다.

실제 Crunch 메시/AnimBP, Montage, Pattern Data 인스턴스, StateTree 에셋은 아직 만들거나 수정하지 않았다.
타격 Trace, 플레이어에게 적용할 Damage/Poise GE, 패링 성공 규칙, GameplayCue, 공격 고유 준비 이동, PhaseTransition은 실제 패턴을 만들면서 연결한다.
네트워크 복제는 이번 단일 플레이 기반의 범위에 포함하지 않았다.

## 파일별 역할

| 파일 | 역할 |
|---|---|
| BossBaseCharacter.h/.cpp | ASC 소유·초기화, Ability 부여, HP/Poise 상태 전환, 경직·사망 |
| Crunch/CrunchBossCharacter.h | Crunch 전용 파생 클래스. BP에서 에셋 지정 |
| BossAttributeSet.h/.cpp | Health/MaxHealth/Poise/MaxPoise, 값 범위 보정 |
| BossAIController.h/.cpp | 명시적 타겟 지정, StateTree 시작/종료, 거리·각도, 공격 준비 중 회전 |
| BossPatternData.h | Ability 클래스, 이상적/물리적 거리, 점수, 태그 조건 |
| BossPatternSelectorComponent.h/.cpp | GAS 활성화 가능 여부 필터, 거리 점수, 최근 패턴 감점, 가중치 추첨 |
| BossAttackAbility.h/.cpp | Montage 실행, GAS Commit, 이벤트 수신, 방향 확정, 취소 시 회전 복구 |
| BossJumpAttackAbility.h/.cpp | 도약 공격. Commit까지 Motion Warping 착지 지점을 타겟 앞으로 갱신, Flight 구간 Flying 전환 |
| BossJumpWarpModifier.h/.cpp | 도약 공격 Warp. 수평 Root Motion만 타겟 거리에 맞게 균일 배율 |
| BossStaggerAbility.h/.cpp | 경직 Montage 실행. 종료를 Character에 알리는 GAS 경로 |
| BossAnimNotify.h/.cpp | 단일 Gameplay Event 발신 |
| BossAnimNotifyState.h/.cpp | 공격/패링 구간 시작·끝 이벤트 발신 |
| BossStateTreeTasks.h/.cpp | 패턴 선택·활성화 후 해당 Ability 종료/취소 감시 |
| BossGameplayTags.h/.cpp | C++에서 등록하는 공통 상태·이벤트 태그 |
| Tests/BossLifecycleTest.cpp | GE 피격·Poise Break·복구·경직 중 사망 검증 |

## 클래스 UML

아래 실선 관계는 작성한 C++ 구조다. BP_Boss_Crunch는 앞으로 만들 에셋이다.

```mermaid
classDiagram
    direction TB
    class ACharacter
    class IAbilitySystemInterface
    class ABossBaseCharacter {
        +AbilitySystemComponent
        +Attributes
        +PatternSelector
        +InitialAbilitySet
        +StaggerAbilityClass
        +ActivatePattern()
        +FinishStagger()
        +IsDead()
        +IsStaggered()
        +OnBossDied()
        +OnStaggerStarted()
    }
    class ACrunchBossCharacter
    class BP_Boss_Crunch {
        <<Blueprint>>
        Crunch Mesh
        AnimBP
        Pattern Assets
    }
    class UTerAbilitySystemComponent
    class UTerAttributeSet
    class UBossAttributeSet {
        Health
        MaxHealth
        Poise
        MaxPoise
    }
    class UTerAbilitySet
    class UBossPatternSelectorComponent {
        Patterns
        RecentPatterns
        +SelectPattern()
        +RecordPattern()
    }
    class UBossPatternData {
        AbilityClass
        IdealMinDistance
        IdealMaxDistance
        HardMinDistance
        HardMaxDistance
        BaseUtility
        RequiredTags
        BlockedTags
    }
    class AAIController
    class ABossAIController {
        TargetActor
        DistanceToTarget
        AngleToTarget
        DesiredAction
        +StartCombat()
        +EndCombat()
    }
    class UStateTreeAIComponent
    class FBossAttackTask {
        +EnterState()
        +Tick()
        +ExitState()
    }
    class UTerGameplayAbility
    class UGameplayAbility
    class UBossAttackAbility {
        AttackMontage
        +OnAttackEvent()
        +OnAttackFinished()
        +EndAbility()
    }
    class UBossStaggerAbility {
        StaggerMontage
    }
    class UAnimMontage
    class UBossAnimNotify
    class UBossAnimNotifyState

    ACharacter <|-- ABossBaseCharacter
    IAbilitySystemInterface <|.. ABossBaseCharacter
    ABossBaseCharacter <|-- ACrunchBossCharacter
    ACrunchBossCharacter <|-- BP_Boss_Crunch
    ABossBaseCharacter *-- UTerAbilitySystemComponent
    ABossBaseCharacter *-- UBossAttributeSet
    ABossBaseCharacter *-- UBossPatternSelectorComponent
    ABossBaseCharacter --> UTerAbilitySet : initial grants
    UTerAttributeSet <|-- UBossAttributeSet
    UBossPatternSelectorComponent --> UBossPatternData : candidates
    UBossPatternData --> UGameplayAbility : configured class
    AAIController <|-- ABossAIController
    ABossAIController --> ABossBaseCharacter : possesses
    ABossAIController *-- UStateTreeAIComponent
    UStateTreeAIComponent ..> FBossAttackTask : asset task
    FBossAttackTask --> UBossPatternSelectorComponent : select
    FBossAttackTask --> ABossBaseCharacter : activate
    UGameplayAbility <|-- UTerGameplayAbility
    UTerGameplayAbility <|-- UBossAttackAbility
    UTerGameplayAbility <|-- UBossStaggerAbility
    UBossAttackAbility --> UAnimMontage : plays
    UBossStaggerAbility --> UAnimMontage : plays
    ABossBaseCharacter --> UBossStaggerAbility : configured class
    UBossAnimNotify ..> UBossAttackAbility : gameplay event via ASC
    UBossAnimNotifyState ..> UBossAttackAbility : window events via ASC
```

## 공격 시퀀스 UML

```mermaid
sequenceDiagram
    participant Arena as 아레나/BP
    participant AI as BossAIController
    participant ST as StateTree Attack Task
    participant Selector as PatternSelector
    participant Boss as BossBaseCharacter
    participant ASC as Ter ASC
    participant GA as BossAttackAbility
    participant Anim as Montage/Notify

    Arena->>AI: StartCombat(Player)
    AI->>AI: TargetActor/거리/각도 설정
    AI->>ST: StateTree 시작 후 Attack 상태 진입
    ST->>Selector: SelectPattern(DistanceToTarget)
    Selector->>ASC: CanActivateAbility, 태그 조건 확인
    Selector-->>ST: 가중치 추첨한 PatternData
    ST->>Boss: ActivatePattern(Pattern)
    Boss->>ASC: TryActivateAbility(SpecHandle)
    ASC->>GA: ActivateAbility
    GA->>ASC: CommitAbility (비용/쿨다운)
    GA->>Boss: 준비 중 타겟 추적 활성화
    GA->>Anim: Montage 실행
    Boss->>Selector: 활성화 성공 시 최근 사용 기록
    Anim->>ASC: Boss.Event.Commit
    ASC->>GA: Gameplay Event
    GA->>Boss: 타겟 추적 해제 / 방향 확정
    Anim->>ASC: AttackWindow / ParryWindow 이벤트
    ASC->>GA: OnAttackEvent (파생 BP 판정 연결점)
    Anim-->>GA: Montage 종료 또는 취소
    GA->>GA: OnAttackFinished / 회전 정책 복구
    GA->>ASC: EndAbility
    ASC->>Boss: OnAbilityEnded
    ST->>ASC: 다음 Tick에서 선택한 Spec 활성 상태 확인
    ST-->>AI: Succeeded 또는 Failed
    Note over ST,AI: 후속 Recover/Observe/Evaluate 전이는 StateTree 에셋에서 설정
```

## 경직과 사망

- 일반 피격: HP가 감소한다. 피격마다 Montage를 재생하거나 공격을 취소하지 않는다.
- Poise가 0 이하: Stagger 상태/태그 설정 → 현재 패턴 취소 → AI 이동 중지 → Stagger Ability 활성화.
- Stagger Ability 종료: Poise를 MaxPoise로 복구 → Stagger 상태/태그 해제.
- Stagger Ability 미지정 또는 활성화 실패: `OnStaggerStarted`에서 BP 연출을 처리하고 종료 시 `FinishStagger`를 호출한다.
- HP가 0 이하: Dead 상태/태그 설정 → Stagger 상태 해제 → Ability 취소 → 이동 비활성화 → AI 종료 → `OnBossDied`.
- 공격 Ability는 GAS 취소가 가능하도록 유지한다. 일반 피격으로 공격을 끊지 않는 규칙과 Poise Break 취소 규칙을 구분한다.

## Pattern 선택 규칙

1. RequiredTags/BlockedTags 및 선택적으로 Hard Range를 검사한다.
2. 이미 부여된 Ability Spec을 찾고, 활성 중이거나 GAS의 CanActivateAbility가 실패하면 제외한다.
3. 이상적 거리 안에서는 거리 점수를 전부 주고, 밖에서는 DistanceFalloff에 따라 점수를 낮춘다.
4. 최근 사용한 패턴에 감점을 준다.
5. `max(0, BaseUtility + DistanceUtility * DistanceScore - RecentPatternPenalty)`를 가중치로 추첨한다.
6. 점수 합이 0이거나 후보가 없으면 nullptr를 반환한다.
7. 실제 활성화 성공 후에만 이력을 기록한다. 쿨다운 시간을 선택기가 별도로 보관하지 않는다.

거리 단위는 UE cm이며 현재 비교 값은 Actor 중심 간 수평 거리다. 캡슐 표면 간 거리로 해석하면 안 된다.
다른 Pattern Data가 같은 Ability 클래스를 참조할 수는 있지만, 공격 고유 실행 설정은 Ability 쪽에 있으므로 첫 5개 패턴은 각각의 BP Ability로 구분하는 편이 명확하다.
Ideal Range는 선택 선호도다. 공격 고유 준비 이동을 만들 때에는 이동 후 실제 실행 조건을 다시 검사한다.

## 도약 공격 (Crunch JumpSlam)

- 선택: `DA_Crunch_JumpSlam`은 Hard/Ideal Range 500~1500cm다. 근접 패턴의 Hard Range(최대 450~650cm)와 겹치지 않으므로 멀리 떨어졌을 때 이 패턴이 공격 후보가 된다.
- 착지: `UBossJumpAttackAbility`가 Commit 전까지 `JumpTarget`을 `타겟 위치 - 보스→타겟 방향 × LandingOffset`(기본 200cm, 내려찍는 주먹의 전방 거리)으로 갱신하고 Commit에서 고정한다.
- Montage `AM_Crunch_JumpSlam` 세그먼트: Windup / Ascent / Fall / Slam / SlamHold / Recovery. 상승·낙하·내려치기 속도와 내려찍은 뒤 유지 시간은 해당 세그먼트 Play Rate로 조절한다. 착지(Root Z가 0으로 돌아오는 프레임)와 주먹이 땅에 닿는 프레임은 Slam 세그먼트 끝으로 같다.
- Notify: Motion Warping(`Boss Jump Warp`, `JumpTarget`, 회전 Warp 끔)과 Boss Gameplay Window(`Boss.Event.Flight.Begin/End`)는 상승 시작~착지, Commit은 도약 순간. 세 Notify와 섹션은 Proportional로 세그먼트에 연결되어 Rate를 바꿔도 같은 애니메이션 프레임을 따라간다(`UTerMontageEditorLibrary::SetNotifyLinkMethod`).
- Motion Warping Notify는 Montage에 둔다. AS 안의 Warp 구간 탐색(`bSearchForWindowsInAnimsWithinMontages`)은 세그먼트 Play Rate를 시간 변환에 반영하지 않는다.
- Montage 섹션 배열은 시간 순서여야 한다. 엔진이 인접 인덱스로 섹션 범위를 계산하므로, 섹션을 나중에 끝에 추가하면 구간이 반복 재생될 수 있다.
- 검증: `Ter.Boss.JumpAttack.Distances`가 임시 월드에서 BP_BossCrunch와 타겟을 5/7.5/10/12.5/15m에 두고 GA를 실행해 착지 오차(허용 50cm), 이륙 높이, 최고점까지의 이동 비율(35~70%), Ability 종료, Walking 복귀를 확인한다.
- `UBossJumpWarpModifier`(Boss Jump Warp): 남은 수평 Root Motion을 타겟까지 남은 수평 거리에 맞춰 균일하게 늘리고, 수직 이동은 애니메이션 그대로 둔다. 거리와 관계없이 높이·상승/하강 이동 비율·착지 프레임이 애니메이션과 같다. Skew Warp는 체공 중 남은 이동 방향(아래쪽 포함) 기준으로 기울여 늘리므로, Ignore Z를 켜면 남은 궤적이 현재 높이로 눌려 하강이 사라지고 끄면 거리마다 이동 분배가 달라진다. 평평한 바닥 기준이며 높이가 다른 지형에 착지하면 Flight.End 이후 Falling으로 바닥을 찾는다.
- Flight 구간: Walking은 Root Motion 수직 이동을 버리므로 Flying으로 전환한다. 공중에서 취소돼도 EndAbility에서 Falling으로 되돌린다.

## 에디터 연결 순서

1. `ACrunchBossCharacter`를 부모로 `BP_Boss_Crunch`를 만든다. Skeletal Mesh/AnimBP/캡슐 크기를 설정한다.
2. 제공 애니메이션에서 실제 사용할 클립을 골라 프로젝트 작업용 복제본을 만든다. 원본은 보존한다.
3. 작업용 클립/Montage에 `Boss Gameplay Event` Notify를 넣고 EventTag를 `Boss.Event.Commit`으로 설정한다.
4. `Boss Gameplay Window` NotifyState에 AttackWindow.Begin/End 또는 ParryWindow.Begin/End 태그를 설정한다.
5. `UBossAttackAbility`를 부모로 공격 BP를 만들고 AttackMontage를 지정한다. AnimBP에는 Montage가 사용하는 Slot을 연결한다.
6. 일반 Montage 공격 BP에서는 ActivateAbility를 중복 구현하지 않는다. 판정은 OnAttackEvent에서, 정리는 OnAttackFinished에서 처리한다. 공격 고유 준비 이동이 필요하면 별도 Ability 실행 흐름을 작성한다.
7. 타격 Window에서는 실제 손/발 Socket Trace와 중복 피격 방지, 플레이어 ASC에 적용할 GE를 작성한다. NotifyState 자체에는 개체별 피격 목록을 저장하지 않는다.
8. `UBossStaggerAbility`를 부모로 경직 BP를 만들고 StaggerMontage를 지정한다. Character의 StaggerAbilityClass에 연결한다.
9. `UBossPatternData` 데이터 에셋을 만들고 AbilityClass·거리·점수를 지정한 뒤 Character의 PatternSelector.Patterns에 넣는다.
10. `ABossAIController`를 부모로 Controller BP를 만들고 StateTree AI 스키마를 쓰는 StateTree를 연결한다. 스키마의 AIControllerClass는 이 Controller로 지정한다.
11. StateTree의 Boss Attack Task.AIController를 AIController Context에 바인딩한다. 거리·TargetActor·DesiredAction도 해당 Controller Context에서 바인딩한다.
12. Character BP의 AIControllerClass를 위 Controller BP로 지정한다. NavMesh와 이동 가능한 바닥을 준비한다.
13. 아레나 진입 시 Controller의 StartCombat(Player)를 호출한다.

## StateTree 구성

```text
Combat
├─ Evaluate       DesiredAction을 보고 아래 상태로 전이
├─ Approach       기본 Move To Task, TargetActor 추적
├─ TurnToTarget   Boss Turn To Target Task, 공격 전 제자리 방향 정렬
├─ Reposition     Boss Attack Task, Purpose=Reposition 후보 실행
├─ Attack         Boss Attack Task
├─ Observe        짧은 Delay/도발 → Evaluate
└─ Stagger        Stagger 상태가 해제될 때까지 대기 → Evaluate
```

- Attack/Reposition 성공은 Evaluate로, 활성화 실패/취소는 Observe로 연결한다. 후딜은 GA/몽타주가 담당한다.
- Evaluate에는 DesiredAction == TurnToTarget 전이를 추가하고, 회전 Task.AIController를 Controller Context에 바인딩한다. 회전 성공은 Evaluate, 실패는 Observe로 연결한다. 회전 중 Stagger 전이는 High로 처리한다.
- Controller는 사용 가능한 Attack 후보가 있을 때 Abs(AngleToTarget) <= AttackFacingTolerance(기본 15도)이면 Attack을 선택한다. 중거리 공격도 접근보다 우선한다. 후보가 없으면 멀리서는 Approach, 가까이서는 Inactive/Observe로 기다린다.
- 가까운 측후방 타겟에는 실행 가능한 Reposition 후보를 먼저 확인한다. 없거나 쿨다운이면 일반 공격 전 정렬을 사용한다. 목적별 후보 검사와 랜덤 선택은 같은 가중치 계산을 공유한다.
- 후보가 계속 없을 때는 Observe의 짧은 Delay를 거친다. 즉시 실패→재진입 반복을 피한다.
- Combat 상위 상태에서 DesiredAction == Stagger를 우선 검사해 Stagger로 전이한다.
- StateTree 에셋은 지속적으로 상태 변화를 검사하도록 Tick 전이를 설정한다.
- 사망은 Character가 직접 StateTree를 중지한다. 사망 Montage/잔해 연출은 OnBossDied에서 처리한다.
- PhaseTransition/Intro는 실제 패턴·아레나 요구가 정해지면 추가한다.
- Montage 후딜과 Recover Delay는 각각 공격 동작과 행동 사이 템포다. 둘 다 길게 잡으면 보스가 지나치게 느려진다.
- 몽타주 기반 후딜만 사용할 때는 Attack 성공을 Evaluate로 직접 연결한다. Recover의 고정 Delay는 모든 공격에 동일하게 더해지는 선택적 휴지기이며, 공격 자체의 후딜을 대신하지 않는다.
- TurnToTarget은 공격 전 정렬이며 공격 중에는 재진입하지 않는다. 준비 구간의 제한된 추적은 기존 Attack GA가 담당하고 Boss.Event.Commit Notify 이후에는 추적을 중단한다.

### 애니메이션 없는 패턴 확인

`BossDebugPatternAbility`의 공통 실행 기반과 근접 2종/SprintAttack/Shockwave/Reposition 클래스 5개를 사용한다.
기존 Boss Attack Task가 실행하고 개별 선딜·행동·후딜 완료를 기다린다. 타격/VFX는 없으며, 이동은 직선 Sweep과 NavMesh 확인으로 처리한다.
DA 값과 StateTree 연결 순서는 [BossDebugPatterns.md](BossDebugPatterns.md)를 참고한다. 별도 AIController나 임시 전투 루프를 만들지 않는다.

## 검증

- 공격 전 정렬 추가: TerGameEditor 빌드 성공, `Ter.Boss.AttackFacing` 자동 테스트 통과(정면/후방 타겟, 점진적 회전, 거리 우선 판단, 타겟 해제). 보고서: `Saved/BossFacingTests/index.json`.
- ST_Crunch의 기존 TurnToTarget 상태에 회전 Task 및 Controller 바인딩, Evaluate 선택 전이, 성공/실패/경직 전이를 연결하고 에셋 컴파일·저장을 완료했다. 기존 Recover Duration은 보존했다.
- 실제 몽타주 포함 PIE 확인은 기존 CrunchPlayerCharacter 컴파일 오류 확인창으로 보류되었다. 새 회전 애니메이션은 아직 연결하지 않았다.

- 2026-10-01: UE 5.8 TerGameEditor / Win64 / Development 최종 빌드 성공.
- 자동 테스트 `Ter.Boss.HealthPoiseLifecycle`: Result=Success (1개 테스트 통과).
- 테스트 결과는 프로젝트의 `Saved/BossTests/index.json`, 상세 로그는 `Saved/Logs/TerGame.log`에 저장된다.
- 테스트는 에셋 없는 임시 월드에서 Instant GE로 일반 피격, Poise Break, Poise 복구, 경직 중 사망과 태그 해제를 검사한다.
- 실제 Crunch Montage 재생, 방향 확정, Root Motion, 타격/패링 판정, StateTree 에셋 전이는 에셋 연결 후 PIE 검증이 필요하다.
