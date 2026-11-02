# 보스 기반 코드와 UML

2026-10-07 현재 C++ 구현 기준이다. StateTree는 패턴을 예약하고 준비한 뒤 실행하며, GA가 준비·공격·이동·후딜을 소유한다. 최초 설계 대화와 개편 계획은 `docs`에 참고 자료로 보존한다.

## 범위

UE 5.8 / 단일 플레이 프로토타입의 C++ 기반이다. 현재 보스는 Crunch이며, 다음 보스도 `ABossBaseCharacter`를 상속할 수 있다.
기존 `UTerAbilitySystemComponent`, `UTerGameplayAbility`, `UTerAttributeSet`, `UTerAbilitySet`을 활용한다.

메시/AnimBP, Montage, Pattern Data, StateTree 에셋은 BP에서 연결한다. 아래 내용은 코드의 역할과 연결 기준이며, 모든 에셋의 현재 설정을 검증했다는 뜻은 아니다.
타격 Trace, 플레이어에게 적용할 Damage/Poise GE, Perfect Guard 성공 규칙, GameplayCue, PhaseTransition은 실제 패턴을 만들면서 연결한다.
네트워크 복제는 이번 단일 플레이 기반의 범위에 포함하지 않았다.

## 파일별 역할

| 파일 | 역할 |
|---|---|
| BossBaseCharacter.h/.cpp | ASC 소유·초기화, Ability 부여, HP/Poise 상태 전환, 경직·사망 |
| Crunch/CrunchBossCharacter.h | Crunch 전용 파생 클래스. BP에서 에셋 지정 |
| BossAttributeSet.h/.cpp | `UTerMonsterAttributeSet`의 보스 에셋 호환용 하위 타입과 보스 기본값 |
| BossAIController.h/.cpp | 명시적 타겟 지정, StateTree 시작/종료, 거리·각도, 공격 준비 중 회전 |
| BossPatternData.h | Ability 클래스, 이상적/물리적 거리, 점수, 태그 조건 |
| BossPatternSelectorComponent.h/.cpp | GAS 활성화 가능 여부 필터, 거리 점수, 최근 패턴 감점, 가중치 추첨 |
| BossAttackAbility.h/.cpp | Montage 실행, GAS Commit, 이벤트 수신, 방향 확정, 취소 시 회전 복구 |
| BossJumpAttackAbility.h/.cpp | 도약 공격. Commit까지 Motion Warping 착지 지점을 타겟 앞으로 갱신, Flight 구간 Flying 전환 |
| BossJumpWarpModifier.h/.cpp | 도약 공격 Warp. 수평 Root Motion만 타겟 거리에 맞게 균일 배율 |
| BossAIController.h/.cpp | 타겟·거리·각도 갱신, 다음 패턴 예약, 준비 시간 제한, 행동 결정 |
| BossPatternData.h | Ability 클래스, 목적·계열, 거리·각도·쿨다운·점수·태그 조건 |
| BossPatternSelectorComponent.h/.cpp | GAS/거리/쿨다운 필터, 최근 패턴·계열 감점, 계열 개수 보정, 가중치 추첨 |
| BossAttackAbility.h/.cpp | 준비/공격 Montage, 추적·수치 이동 구간, 후딜 완료, 취소 시 이동·회전 복구 |
| BossStaggerAbility.h/.cpp | 경직 Montage 실행. 종료를 Character에 알리는 GAS 경로 |
| BossAnimNotify.h/.cpp | 단일 Gameplay Event 발신 |
| BossAnimNotifyState.h/.cpp | 공격/가드 가능 구간 시작·끝 이벤트 발신 |
| BossStateTreeTasks.h/.cpp | 예약 판단, 전투 거리 확보, 방향 정렬, 예약한 Ability 실행·종료 감시 |
| BossGameplayTags.h/.cpp | C++에서 등록하는 공통 상태·이벤트 태그 |
| Data/BossBalanceData.h | 보스 공통 DT 행 및 패턴 시트 DT 행 |
| TerEditor/Boss/Data/BossBalanceDataParser.h/.cpp | 시트 검증 후 DT 및 연결된 패턴 DA 갱신 |
| Tests 및 TerEditor/Boss/Data의 Test 파일 | 방향·예약·생명주기·DT·Montage·시트 가져오기 검증 |

## 클래스 UML

BP는 C++ 부모를 상속하고 메시·AnimBP·GA·DA를 지정한다.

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
    class BP_BossCrunch {
        <<Blueprint>>
        Crunch Mesh
        AnimBP
        Pattern Assets
    }
    class UTerAbilitySystemComponent
    class UTerAttributeSet
    class UTerCharacterAttributeSet {
        Health
        MaxHealth
        Poise
        MaxPoise
    }
    class UTerMonsterAttributeSet
    class UBossAttributeSet
    class UTerAbilitySet
    class UBossPatternSelectorComponent {
        Patterns
        RecentPatterns
        +SelectPattern()
        +RecordPattern()
    }
    class UBossPatternData {
        AbilityClass
        Purpose
        CategoryTag
        StartFacingTolerance
        CooldownTime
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
        PendingPattern
        +DecideNextAction()
        +StartCombat()
        +EndCombat()
    }
    class UStateTreeAIComponent
    class FBossDecideTask
    class FBossSpacingTask
    class FBossTurnToTargetTask
    class FBossAttackTask {
        +EnterState()
        +Tick()
        +ExitState()
    }
    class UTerGameplayAbility
    class UGameplayAbility
    class UBossAttackAbility {
        AttackMontage
        PreparationMontage
        AttackPhase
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
    ACrunchBossCharacter <|-- BP_BossCrunch
    ABossBaseCharacter *-- UTerAbilitySystemComponent
    ABossBaseCharacter *-- UBossAttributeSet
    ABossBaseCharacter *-- UBossPatternSelectorComponent
    ABossBaseCharacter --> UTerAbilitySet : initial grants
    UTerAttributeSet <|-- UTerCharacterAttributeSet
    UTerCharacterAttributeSet <|-- UTerMonsterAttributeSet
    UTerMonsterAttributeSet <|-- UBossAttributeSet
    UBossPatternSelectorComponent --> UBossPatternData : candidates
    UBossPatternData --> UGameplayAbility : configured class
    AAIController <|-- ABossAIController
    ABossAIController --> ABossBaseCharacter : possesses
    ABossAIController *-- UStateTreeAIComponent
    UStateTreeAIComponent ..> FBossAttackTask : asset task
    UStateTreeAIComponent ..> FBossDecideTask
    UStateTreeAIComponent ..> FBossSpacingTask
    UStateTreeAIComponent ..> FBossTurnToTargetTask
    FBossDecideTask --> ABossAIController : decide
    ABossAIController --> UBossPatternSelectorComponent : reserve
    ABossAIController --> UBossPatternData : pending
    FBossSpacingTask --> ABossAIController : spacing goal
    FBossTurnToTargetTask --> ABossAIController : align
    FBossAttackTask --> ABossAIController : read reservation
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
    participant ST as StateTree
    participant Selector as PatternSelector
    participant Boss as BossBaseCharacter
    participant ASC as Ter ASC
    participant GA as BossAttackAbility
    participant Anim as Montage/Notify

    Arena->>AI: StartCombat(Player)
    AI->>AI: TargetActor/거리/각도 설정
    AI->>Selector: SelectPattern(DistanceToTarget, Purpose)
    Selector->>ASC: CanActivateAbility, 태그 조건 확인
    Selector-->>AI: 계열 보정 후 추첨한 PatternData
    AI->>AI: PendingPattern 예약
    AI->>ST: StateTree 시작 / DesiredAction 결정
    opt 거리 또는 방향 준비가 필요함
        ST->>Boss: Combat Spacing / Turn To Target
        ST->>AI: 같은 예약의 거리·각도 재검사
    end
    ST->>Boss: ActivatePattern(PendingPattern)
    Boss->>ASC: TryActivateAbility(SpecHandle)
    ASC->>GA: ActivateAbility
    GA->>ASC: CommitAbility (비용/쿨다운)
    GA->>Boss: 회전 정책 저장 / 제한된 추적 설정
    GA->>Anim: 준비 Montage(선택) 후 공격 Montage
    Boss->>Selector: 활성화 성공 시 이력·DA 쿨다운 기록
    Anim->>ASC: Boss.Event.Commit
    ASC->>GA: Gameplay Event
    GA->>Boss: 타겟 추적 해제 / 방향 확정
    Anim->>ASC: Tracking / Movement / Ter.Combat AttackWindow / GuardableWindow 이벤트
    ASC->>GA: OnAttackEvent (파생 BP 판정 연결점)
    Anim->>GA: Boss.Event.Recovery (추적·수치 이동 중지)
    Note over GA,Anim: 후딜도 Montage 실행 시간에 포함
    Anim-->>GA: Montage 종료 또는 취소
    GA->>GA: OnAttackFinished / 회전 정책 복구
    GA->>ASC: EndAbility
    ASC->>Boss: OnAbilityEnded
    ST->>ASC: 다음 Tick에서 선택한 Spec 활성 상태 확인
    ST->>AI: 예약 해제 / 취소 시 짧은 재시도 제한
    Note over ST,AI: 성공은 Evaluate, 실패는 Observe. 공통 Recover Delay 없음
```

## 경직과 사망

- 일반 피격: HP가 감소한다. 피격마다 Montage를 재생하거나 공격을 취소하지 않는다.
- Poise가 0 이하: Stagger 상태/태그 설정 → 현재 패턴 취소 → AI 이동 중지 → Stagger Ability 활성화.
- Stagger Ability 종료: Poise를 MaxPoise로 복구 → Stagger 상태/태그 해제.
- Stagger Ability 미지정 또는 활성화 실패: `OnStaggerStarted`에서 BP 연출을 처리하고 종료 시 `FinishStagger`를 호출한다.
- HP가 0 이하: Dead 상태/태그 설정 → Stagger 상태 해제 → Ability 취소 → 이동 비활성화 → AI 종료 → `OnBossDied`.
- 공격 Ability는 GAS 취소가 가능하도록 유지한다. 일반 피격으로 공격을 끊지 않는 규칙과 Poise Break 취소 규칙을 구분한다.

## Pattern 선택 규칙

1. Purpose, RequiredTags/BlockedTags, DA 쿨다운 및 실행 거리 조건을 검사한다. 준비 Montage가 있는 공격은 너무 가까운 시작 위치에서 준비를 허용할 수 있다.
2. 이미 부여된 Ability Spec을 찾고, 활성 중이거나 GAS의 CanActivateAbility가 실패하면 제외한다.
3. 이상적 거리 안에서는 거리 점수를 전부 주고, 밖에서는 DistanceFalloff에 따라 점수를 낮춘다.
4. 최근 사용한 패턴이면 RecentPatternPenalty를 더한다. 직전과 같은 유효 계열이면 한 번 더 더한다.
5. `max(0, BaseUtility + DistanceUtility * DistanceScore) / (1 + Penalty)`를 계산한다. 낮은 점수의 후보가 반복 감점만으로 영구 소거되지 않게 한다.
6. 각 가중치를 같은 CategoryTag의 실행 가능한 후보 개수로 나누고 추첨한다. 평타 4개가 있다는 이유만으로 헤비 1개보다 확률이 커지지 않게 한다.
7. 후보가 없으면 nullptr를 반환한다. 실제 활성화 성공 후에만 이력과 DA의 다음 허용 시간을 기록한다. 예약만으로는 쿨다운을 소비하지 않는다.

거리 단위는 UE cm이며 현재 비교 값은 Actor 중심 간 수평 거리다. 캡슐 표면 간 거리로 해석하면 안 된다.
다른 Pattern Data가 같은 Ability 클래스를 참조할 수는 있지만, 공격 고유 실행 설정과 GAS 쿨다운은 Ability 쪽에 있다. 현재 공격들은 패턴별 BP Ability로 구분한다.
Ideal Range는 선택 선호도다. 공격 고유 준비 이동을 만들 때에는 이동 후 실제 실행 조건을 다시 검사한다.

## 도약 공격 (Crunch JumpSlam)

- 선택: `DA_Crunch_Heavy03`(PatternID `Crunch_Heavy03`, 시트 관리)은 Hard Range 500~1500cm, Ideal Range 1000~1500cm다. 근접 패턴 중 Heavy02(Hard 최대 650cm)와 500~650cm 구간이 겹치고, 그보다 멀면 점프만 공격 후보가 된다.
- 착지: `UBossJumpAttackAbility`가 Commit 전까지 `JumpTarget`을 `타겟 위치 - 보스→타겟 방향 × LandingOffset`(기본 200cm, 내려찍는 주먹의 전방 거리)으로 갱신하고 Commit에서 고정한다.
- Montage `AM_Crunch_JumpSlam` 세그먼트: Windup / Ascent / Fall / Slam / SlamHold / Recovery. 상승·낙하·내려치기 속도와 내려찍은 뒤 유지 시간은 해당 세그먼트 Play Rate로 조절한다. 착지(Root Z가 0으로 돌아오는 프레임)와 주먹이 땅에 닿는 프레임은 Slam 세그먼트 끝으로 같다.
- Notify: Motion Warping(`Boss Jump Warp`, `JumpTarget`, 회전 Warp 끔)과 Boss Gameplay Window(`Boss.Event.Flight.Begin/End`)는 상승 시작~착지, Commit은 도약 순간. 세 Notify와 섹션은 Proportional로 세그먼트에 연결되어 Rate를 바꿔도 같은 애니메이션 프레임을 따라간다(`UTerMontageEditorLibrary::SetNotifyLinkMethod`).
- Motion Warping Notify는 Montage에 둔다. AS 안의 Warp 구간 탐색(`bSearchForWindowsInAnimsWithinMontages`)은 세그먼트 Play Rate를 시간 변환에 반영하지 않는다.
- Montage 섹션 배열은 시간 순서여야 한다. 엔진이 인접 인덱스로 섹션 범위를 계산하므로, 섹션을 나중에 끝에 추가하면 구간이 반복 재생될 수 있다.
- 검증: `Ter.Boss.JumpAttack.Distances`가 임시 월드에서 BP_BossCrunch와 타겟을 5/7.5/10/12.5/15m에 두고 GA를 실행해 착지 오차(허용 50cm), 이륙 높이, 최고점까지의 이동 비율(35~70%), Ability 종료, Walking 복귀를 확인한다.
- `UBossJumpWarpModifier`(Boss Jump Warp): 남은 수평 Root Motion을 타겟까지 남은 수평 거리에 맞춰 균일하게 늘리고, 수직 이동은 애니메이션 그대로 둔다. 거리와 관계없이 높이·상승/하강 이동 비율·착지 프레임이 애니메이션과 같다. Skew Warp는 체공 중 남은 이동 방향(아래쪽 포함) 기준으로 기울여 늘리므로, Ignore Z를 켜면 남은 궤적이 현재 높이로 눌려 하강이 사라지고 끄면 거리마다 이동 분배가 달라진다. 평평한 바닥 기준이며 높이가 다른 지형에 착지하면 Flight.End 이후 Falling으로 바닥을 찾는다.
- Flight 구간: Walking은 Root Motion 수직 이동을 버리므로 Flying으로 전환한다. 공중에서 취소돼도 EndAbility에서 Falling으로 되돌린다.
- 착지 연출: GA의 `LandingCueClass`가 `/Game/Ter/Boss/Crunch/GameplayCues/GC_Crunch_JumpLanding`을 참조한다. 본 공격의 Flight.Begin에서 LandedDelegate를 구독하고, Flight.End 이후 실제 바닥 접촉 시 `GameplayCue.Ter.Boss.Crunch.JumpLanding`을 한 번 Execute한다. 종료·취소 시 구독을 해제하므로 취소 후 추락은 공격 착지 연출을 만들지 않는다.
- GC는 착지 순간 메시 위치·방향을 받아 기존 `NS_TerCrunchSlam`(오프셋 6.45/123.06/4, 스케일 1.5), `Ter.Sound.Boss.Crunch.JumpAttack.Impact`, `BP_TerCrunchSlamGroundBreak`를 재생한다. 지면 파괴는 기존 Notify와 같은 Visibility 지면 Trace 및 바닥 법선 조건을 사용한다. GA·CDO 읽기와 피해 판정은 GC에 없다.
- 몽타주의 위 세 직접 재생 Notify는 공통 `Ter Gameplay Cue Preview`로 대체한다. 미리보기 Notify는 ASC가 없는 메시에서만 GC를 직접 실행한다. 이륙 먼지, 공중 강화, 후딜 손 파편, Fluid 상호작용 Notify는 유지한다. `Ter.Boss.JumpLandingCue`가 실제 몽타주로 정상 착지·공중 취소·재시전·중복 착지 이벤트를 검사한다.
- 펀치·착지 GC는 엔진 `GameplayCueNotify_Static`을 직접 상속하는 Blueprint다. `OnExecute` 그래프가 Niagara·사운드·Actor 생성을 조합하며, 효과별 설정값도 Blueprint 변수가 소유한다. GA는 엔진 기본 GC 타입만 참조하고, 패턴별 네이티브 GC 클래스는 두지 않는다. 공통 C++ `TerGameplayCueLibrary`에는 범위 Context 직렬화·Blueprint 데이터 접근·메시 해석·미리보기 Notify만 둔다. 기존 연쇄 폭발 Actor의 계산·타이머 수명 관리는 재사용한다.

## 에디터 연결 순서

1. `ACrunchBossCharacter`를 부모로 `BP_BossCrunch`를 만든다. Skeletal Mesh/AnimBP/캡슐 크기를 설정한다.
2. 제공 애니메이션에서 실제 사용할 클립을 골라 프로젝트 작업용 복제본을 만든다. 원본은 보존한다.
3. 작업용 클립/Montage에 `Boss Gameplay Event` Notify를 넣고 EventTag를 `Boss.Event.Commit`으로 설정한다.
4. `Boss Gameplay Window` NotifyState에 `Ter.Combat.Event.AttackWindow.Begin/End` 또는 `Ter.Combat.Event.GuardableWindow.Begin/End` 태그를 설정한다.
5. `UBossAttackAbility`를 부모로 공격 BP를 만들고 AttackMontage를 지정한다. AnimBP에는 Montage가 사용하는 Slot을 연결한다.
6. 일반 Montage 공격 BP에서는 ActivateAbility를 중복 구현하지 않는다. 판정은 OnAttackEvent에서, 정리는 OnAttackFinished에서 처리한다. 필요한 패턴만 PreparationMontage·준비 이동 값을 설정한다.
7. 타격 Window에서는 실제 손/발 Socket Trace와 중복 피격 방지, 플레이어 ASC에 적용할 GE를 작성한다. NotifyState 자체에는 개체별 피격 목록을 저장하지 않는다.
8. `UBossStaggerAbility`를 부모로 경직 BP를 만들고 StaggerMontage를 지정한다. Character의 StaggerAbilityClass에 연결한다.
9. `UBossPatternData` 데이터 에셋에 PatternID·Purpose·AbilityClass·CategoryTag·거리·시작 허용각·쿨다운을 지정하고 Character의 PatternSelector.Patterns에 넣는다.
10. `ABossAIController`를 부모로 Controller BP를 만들고 StateTree AI 스키마를 쓰는 StateTree를 연결한다. 스키마의 AIControllerClass는 이 Controller로 지정한다.
11. StateTree의 Boss Attack Task.AIController를 AIController Context에 바인딩한다. 거리·TargetActor·DesiredAction도 해당 Controller Context에서 바인딩한다.
12. Character BP의 AIControllerClass를 위 Controller BP로 지정한다. NavMesh와 이동 가능한 바닥을 준비한다.
13. 아레나 진입 시 Controller의 StartCombat(Player)를 호출한다.

## StateTree 구성

```text
Combat
├─ Evaluate       Boss Decide Task → DesiredAction에 따라 전이
├─ Approach       Boss Combat Spacing Task → 공격에 맞는 중심 간 거리 확보
├─ TurnToTarget   Boss Turn To Target Task, 공격 전 제자리 방향 정렬
├─ Reposition     Boss Attack Task, Purpose=Reposition 후보 실행
├─ Attack         Boss Attack Task
├─ Observe        Boss Observe Task, 타겟을 바라보며 옆걸음 → Evaluate
└─ Stagger        Stagger 상태가 해제될 때까지 대기 → Evaluate
```

- Attack/Reposition 성공은 Evaluate로, 활성화 실패/취소는 Observe로 연결한다. 후딜은 GA/몽타주가 담당한다.
- 각 Task의 AIController를 Controller Context에 바인딩한다. Evaluate의 Tick 전이는 Stagger(High), Reposition, Approach, TurnToTarget, Attack, Inactive → Observe를 각각 DesiredAction과 비교한다.
- Controller는 DecisionInterval(기본 0.2초)마다 판단한다. PendingPattern을 먼저 예약하고 그 패턴의 거리·StartFacingTolerance를 맞춘다. -1이면 보스 공통 AttackFacingTolerance를 사용한다.
- 준비 중에는 같은 예약을 유지한다. 후보가 무효가 되거나 PreparationTimeout(기본 3초)이 지나면 예약을 해제하고 잠시 기다린다. GA 실행 중에는 타겟 이동만으로 행동을 바꾸지 않는다.
- 가까운 측후방 상황이 RearTargetHoldTime(기본 0.35초) 이상 유지되면 실행 가능한 Reposition 후보를 먼저 확인한다. 없으면 일반 공격을 예약하고 방향을 정렬한다.
- Approach 성공은 Evaluate, 실패는 Observe다. On Tick → Evaluate 조건은 DesiredAction == Attack / Reposition / TurnToTarget이다. 일반 Move To Task는 제거하고 Boss Combat Spacing만 둔다.
- TurnToTarget 성공은 Evaluate, 실패는 Observe다. Observe는 Boss Observe Task로 타겟을 바라본 채 ObserveMontages(좌/우 옆걸음 루트모션) 중 하나를 무작위로 골라 반복 재생하고, MinDuration(0.5초) 이후 DesiredAction이 Inactive가 아니면 Evaluate로 돌아간다. 회전은 ObserveTurnSpeed를 쓰며 타겟을 계속 바라보므로 옆걸음이 타겟 주위를 도는 원이 된다. Stagger는 상태가 해제되면 Evaluate로 돌아간다.
- 실행/이동/회전/대기 상태에서 DesiredAction == Stagger를 High 우선순위로 검사한다.
- 사망은 Character가 직접 StateTree를 중지한다. 사망 Montage/잔해 연출은 OnBossDied에서 처리한다.
- PhaseTransition/Intro는 실제 패턴·아레나 요구가 정해지면 추가한다.
- 기존 Recover 상태는 참조 전이를 제거한 뒤 삭제한다. 후딜은 GA/몽타주에 있고 공통 Delay를 더하지 않는다.
- TurnToTarget은 공격 전 정렬이며 공격 중에는 재진입하지 않는다. 예약 패턴의 시작 허용각 밖이면 90도 미만은 90도, 90도 이상은 180도 회전 몽타주를 재생하고, 재생 시간 동안 현재 타겟 방향까지 돈다. 몽타주가 없으면 TurnToTargetSpeed로 보정한다.
- 회전 몽타주는 예약 하나당 한 번만 쓴다. 그 뒤 남은 방향 오차는 공격 선딜의 Tracking 구간이 맡는다. PreAlign 공격만 다시 정렬한다.
- 준비 도약(PrepareOptions)은 사전 정렬 없이 출발한다. 웅크림~체공 동안 PrepareTurnSpeed로 타겟을 향해 돌고, 도약 방향과 거리는 이륙(Prepare.LiftOff) 순간의 타겟 위치로 다시 계산한다.

## 공격 중 추적·이동

- `Boss.Event.Commit` 또는 `Boss.Event.Tracking.End`에서 추적을 중지한다. Tracking.Begin/End로 패턴별 추적 구간을 지정할 수 있다. TrackingTurnSpeed와 TrackingMaxAngle은 속도와 구간 내 누적 회전을 제한한다.
- Movement.Begin/End 사이에 GA의 MovementSpeed·MovementDirection을 적용한다. 준비 Montage 중에는 PreparationMovementSpeed·PreparationMovementDirection을 사용한다. 방향은 이동 구간 시작 시 확정한다.
- 루트모션이 있는 Montage에는 수치 이동과 수동 추적 회전을 겹치지 않는다.
- Recovery Notify는 추적·공통 수치 이동을 멈추고 후딜 상태를 표시한다. GA는 실제 Montage 완료까지 유지된다.
- 고정거리 돌진은 `UBossDashAttackAbility`를 부모로 사용한다. `Dash.Begin/End` Window로 돌진하고 착지부터 `Slide.Begin/End` Window로 감속 이동한다. 공통 `Movement.Begin/End`를 같은 구간에 겹치지 않는다. 모든 태그는 `Boss.Event` 하위의 C++ Native Tag다.
- 대쉬 기본값: DashDistance=2500, DashSpeed=5000(돌진 0.5초), SlideDuration=0.625초. Crunch GA는 DashSpeed=3000을 사용한다. DashSpeed는 거리/실제 돌진 구간 시간으로 설정한다. 착지 Notify가 늦어도 돌진 거리 제한에 도달하면 자동으로 Slide를 시작한다. 조기 착지, Slide.End, Montage 종료 또는 장애물로 목표 거리보다 짧게 이동할 수 있다.
- Slide는 최초 돌진 방향과 착지 직전 전방 속도를 유지한다. 감속 곡선(1-2.4t+1.8t²-0.4t³)은 착지 직후 강하게 제동하고 정지 직전 완만해진다. SlideDistanceRatio 대신 SlideDuration으로 시간을 직접 지정한다. 이론상 거리는 착지 속도*SlideDuration*0.3이므로 속도 3000, 시간 0.625초에서 약 563cm다. 수치 적분으로 프레임에 따른 소량의 거리 오차가 있다.
- 착지 Slide가 시작된 뒤 Recovery를 보내면 후딜 상태에서도 Slide는 유지된다. Slide.End, GA 취소/완료는 이동을 정리한다. 수평 수치 이동이며 캡슐을 공중으로 띄우지는 않는다.
- 취소·경직·사망으로 End Notify가 생략돼도 GA 종료 시 이동 Task와 추적을 해제하고 회전 정책을 복구한다.

## 1인치 펀치

- 보스 Ability 소스는 `Boss/Ability`에 둔다. 클래스 이름은 그대로 유지한다.
- `UBossInchPunchAbility` → `GA_Crunch_ExplodePunch` → `DA_Crunch_ExplodePunch`로 연결한다.
- `AM_Crunch_ExplodePunch`의 약 3초 `Boss.Event.Explosion`에서 전방 박스 피해를 한 번 발생시킨다. 연속으로 보이는 작은 폭발들은 추가 피해를 주지 않는다.
- GA Class Defaults → Boss|Explosion의 `ExplosionBoxSize`가 전체 길이(X)/너비(Y)/높이(Z), 단위 cm다. 기본값은 (1000, 400, 400). 박스는 `Muzzle_01`부터 보스 Actor의 수평 정면으로 뻗으며, 폭발 순간의 위치와 방향으로 고정된다. 피해 70, Poise 피해 300, 가드 가능. 펀치 피해는 패턴 DA에 둔다.
- `bDrawExplosionBox`를 켜면 판정에 사용한 것과 동일한 박스를 2초간 표시한다. VFXTest 미리보기도 같은 GA 기본값을 읽는다.
- GA의 `ExplosionCueClass`는 `/Game/Ter/Boss/Crunch/GameplayCues/GC_Crunch_PunchExplosion`이다. `GameplayCue.Ter.Boss.Crunch.PunchExplosion`을 ASC에서 Execute하며, GC의 `ExplosionChainClass`가 기존 `BP_TerBossPunchExplosionChain`을 생성한다. 위치·수평 방향과 크기는 폭발 순간 값으로 전달한다. 크기는 `FTerPunchExplosionCueContext`의 `BoxSize`에 복사하며, Context는 GAS의 복제·복사 경로를 지원한다(크기 전송 정밀도 0.1cm). GC는 GA 클래스나 CDO를 읽지 않는다. GA의 hard class reference로 GC와 연출 의존성을 함께 로드한다. Cue 검색은 기존 엔진 기본 `/Game` 범위를 유지한다.
- GC의 `SoundTag`, `SoundSocket`, `SoundDelay`에 기존 폭발음 `Ter.Sound.Boss.Crunch.Explode`, `Muzzle_01`, 약 0.0374초를 이관했다. 연출 체인의 단발 타이머가 기존 SoundSubsystem으로 부착 재생하며, 몽타주의 해당 폭발음 Notify는 제거한다. 발소리·스윙음·차지음은 유지한다. 체인은 박스 크기로 폭발 위치와 Niagara `User.ExplosionSize`를 계산하고 다음 폭발만 예약한다. Niagara와 예약 사운드가 완료되면 체인을 제거한다. `ReferenceBurstDiameter`는 User.ExplosionSize=1일 때 주 폭발의 기준 직경으로, Niagara 아트 변경 시 보정한다. 장식 연기/불꽃은 판정 밖으로 퍼질 수 있다.
- Cue 태그는 GC Blueprint 기본값에서 지정한다. 네이티브 부모에는 태그를 지정하지 않는다. UE 5.8에서 이름으로 유추할 수 없는 태그를 부모로부터 상속하면 검색용 `GameplayCueName`이 None으로 남을 수 있으므로, 저장 후 태그와 검색용 이름이 일치하는지 확인한다.
- 첫 폭발 중심은 손 소켓에 고정한다. 이후 폭발 크기는 박스 최소 변의 60~80%로 변주해 좌우/상하 랜덤 배치 여백을 확보한다. `PositionSpreadFraction`(기본 0.2)은 각 축 전체 크기에 대한 흩어짐 비율이며, 주 폭발 반경을 고려한 여백으로 제한된다. `TimeJitter`(기본 0.08초)는 예정 시각을 흔들어 인접 폭발의 순서도 섞는다. 시작 시 계획을 한 번 정렬하고 다음 예정 시각에만 타이머를 깨운다. 손에서 시작하는 첫 연출은 박스 뒤로 일부 퍼질 수 있지만 피해 판정은 전방 박스로 유지한다.
- 몽타주의 `Ter Punch Explosion Preview` Notify는 ASC가 없는 미리보기 액터에만 연출을 재생한다. 실제 보스는 GA만 재생하므로 중복되지 않는다. 기존 `BP_TerPunchExplosionChain`과 `AN_TerPunchExplosionChain`은 수작업 프로토타입으로 보존하지만 실제 공격 몽타주에서는 사용하지 않는다.
- 폭발은 EnemyAttack 프로필로 판정하고 같은 대상의 여러 Hurtbox를 한 번만 처리한다. HitId는 `InchPunchExplosion`이다.
- 폭발 시작 전에 경직/사망/취소로 GA가 종료되면 폭발은 발생하지 않는다. 이미 시작된 장식 연출은 끝까지 재생한다.
- 검증: `Ter.Boss.InchPunch`는 실제 GA/몽타주를 재생하여 폭발 전 대기, 범위 안/밖, 중복 이벤트/다중 Hurtbox, 취소 및 후딜 종료를 확인한다.
- `Ter.Boss.InchPunchCuePayload`는 폭발 크기 스냅샷, Context 복사 및 직렬화 왕복을 확인한다. `Automation RunTests Ter.Boss.InchPunch` 필터로 두 테스트를 함께 실행할 수 있다.

### Crunch 그로기 고장 연출

- `BP_BossCrunch.GroggyCueClass`는 `/Game/Ter/Boss/Crunch/GameplayCues/GC_Crunch_Groggy`를 참조한다. 태그는 `GameplayCue.Ter.Boss.Crunch.Groggy`다.
- Cue BP의 Class Defaults → Attached Effects → Effects에서 6개 부위의 Niagara, Socket, Offset, Rotation, Scale, Disabled Emitters를 편집한다. 양팔 오일 누출은 제외했다. 기존 BP에 저장된 배치를 이전했으며, 가슴 Offset.X는 C++ 기본값 18.5가 아닌 실제 BP 값 32.5다. 양팔 불씨는 기존과 같이 `NE_TerGroggy_ElectricArc`를 비활성화한다.
- 공통 `ATerGameplayCueAttachedLoop`가 WhileActive에서 한 번 부착하고 Removed에서 방출을 멈춘다. 남은 입자는 종료 후 컴포넌트를 정리한다. 반복 알림은 중복 생성하지 않으며 Cue 회수·소유자 제거 시에도 정리한다. 효과별 C++ 클래스나 BP 그래프는 필요하지 않다.
- 기존 `bGroggyGlowSuppressed` RepNotify가 각 클라이언트에서 비복제 Cue Add/Remove를 호출한다. 별도 Cue multicast를 중복 전송하지 않는다. 회복 섹션·반응 종료·사망·EndPlay의 기존 상태 전환 지점을 사용한다. 게임 판정, 발광 및 엔진음 제어는 캐릭터에 남긴다.
- `Automation RunTests Ter.Boss.GroggyCue`로 시작, 중복 알림, 부착 위치·크기, 회복, 재진입, 사망 및 소유자 제거 정리를 확인한다.
- 애니메이션 검증은 Automation 창 또는 `Automation RunTests Ter.Boss.InchPunch`로 실제 에디터 프레임에서 실행한다. 동기 MCP 테스트 루프에서는 AnimInstance가 같은 엔진 프레임에 머물러 몽타주가 진행되지 않는다.

## 시트와 DT/DA

보스 공통 값은 `Boss Balance Data Parser.TargetTable`에 지정한 DT에 저장한다. BP_BossCrunch의 BalanceRow로 자신의 행을 선택한다.
Controller의 공통 수치는 StartCombat 때 생성된 인스턴스에 적용한다. BP Class Defaults의 값은 DT가 없을 때 사용할 기본값이므로 시트 로드로 바뀌지 않는다. TurnToTargetSpeed는 회전 몽타주가 없는 경우에 적용한다. 몽타주가 있으면 재생 시간에 맞춰 회전한다.
패턴은 `Boss Pattern Balance Data Parser.TargetTable`에 패턴 DT를, TargetPatterns에 갱신할 DA들을 연결한다. 시트 RowName과 DA PatternID를 맞춘다. 로드 범위는 마지막 열까지 포함한다.

| 시트 열 | 동작 |
|---|---|
| CategoryTag | C++에 등록된 태그를 DT/DA에 부여. `None`은 제거 |
| StartFacingTolerance | 공격 예약 후 정렬할 허용각, -1은 공통값 사용 |
| CooldownTime 및 기존 수치 열 | DT/DA에 함께 갱신 |

열 이름은 공백 없이 정확히 작성한다. CategoryTag/StartFacingTolerance 열이 없는 기존 시트는 DA의 수동 설정을 보존한다. 선택 열 TrackingTurnSpeed(-1 이상)/TrackingMaxAngle(0~180도)은 DT와 연결된 BossAttackAbility Blueprint 기본값을 갱신하며, 열이 없으면 GA 수동 설정을 보존한다. 존재하는 열의 빈 셀이나 미등록 태그·잘못된 범위·대상 ID/GA 연결 오류는 전체 로드를 거부하며 DT/DA/GA를 수정하지 않는다. PatternID·Purpose·GA 클래스·몽타주 연결은 시트에서 바꾸지 않는다. 로드 후 DT·DA·변경 GA를 저장한다.

| 패턴 | CategoryTag | StartFacingTolerance 시작값 |
|---|---|---:|
| Basic01~04 | Boss.Pattern.Category.Basic | 45 |
| Heavy01~02 | Boss.Pattern.Category.Heavy | 30 |
| SprintAttack / JumpAttack | Boss.Pattern.Category.GapClose | 20 |
| Reposition | Boss.Pattern.Category.Reposition | -1 |

## 검증

자동 테스트는 `Ter.Boss.`로 실행한다.

| 테스트 | 확인 대상 |
|---|---|
| AttackFacing | 패턴 예약, 거리·방향, 실행 중 행동 유지, 쿨다운, 계열 선택, 추적 상한 |
| BalanceRuntime | 공통 DT의 HP/Poise/이동/AI/이력 설정 |
| HealthPoiseLifecycle | GE 피격, Poise Break, 복구, 경직 중 사망 |
| MontageExecution | 몽타주 실행, 준비 이동, 추적·이동 이벤트, 후딜 완료, 취소 시 복구 |
| SheetImport | DT/DA 동시 갱신, 태그·각도, 입력 실패 시 값 보존 |

실제 Crunch 애니메이션, NavMesh 이동, 벽 충돌, StateTree 에셋 전이, 타격/Perfect Guard의 체감은 PIE에서 별도로 확인한다.
