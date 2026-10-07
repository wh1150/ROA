# AI 공격 Trace와 피격 박스

## 테스트 큐브로 확인하기

`BP_AICombatTestDummy`는 `AAICombatTestDummy`를 사용하는 테스트 전용 큐브다. 보스의 실제 `OnTraceHit`를 구독하며 ASC에 적용된 보스 GE의 SetByCaller 피해량을 받아 테스트용 HP를 계산한다. 기본 체력은 100이고 타격당 피해는 CSV의 해당 패턴 Damage를 사용한다.

`L_OJMTest`에는 보스 앞 180cm에 `AICombatTestDummy`를 배치하고 `BP_BossCrunch1`에 연결해 두었다. 이 맵에서는 아래 3번부터 진행하면 된다.

1. 테스트 맵에 `/Game/Ter/AI/Debug/BP_AICombatTestDummy`를 배치한다. 큐브 중앙을 보스의 주먹이 지나갈 높이에 둔다.
2. 큐브의 Details → Combat Test → `Trace Source`에서 테스트할 보스를 지정한다. 비워두면 PIE 시작 때 AI Trace 소유자가 정확히 하나인 경우만 자동 연결한다.
3. PIE를 시작하고 F8로 마우스 제어를 풀어 Outliner의 실행 중 큐브를 선택한다. Combat Test의 `Start Boss Test` 버튼을 누르면 지정한 보스가 이 큐브를 목표로 정상 AI 패턴을 선택한다. 이 버튼은 에디터 미리보기에서는 동작하지 않는다.
4. 큐브 위 체력/횟수 표시와 화면 로그를 확인한다. Output Log에서 `AICombatTest`로 필터하면 전체 타격 기록을 볼 수 있다.
5. 실행 중 `Perfect Guard Test Mode`를 변경한 뒤 `Reset Test`를 눌러 ASC의 Perfect Guard 태그를 갱신하고 체력과 횟수를 초기화한다.

피해는 빨간 테두리와 `HIT`, 테스트 Perfect Guard는 초록 테두리와 `PERFECT GUARD`로 약 0.35초 표시한다. 로그에는 실제 재생 GA 이름, HitId, 월드 시간, 가드 허용 여부, 실제 감소량, 남은 HP와 횟수를 기록한다. 같은 타격에서 여러 샘플/팔이 닿아도 한 번, 연타의 다음 구간에서는 다시 피해가 들어가야 한다.

테스트 Perfect Guard는 큐브 ASC의 `Ter.Combat.State.PerfectGuard` 태그와 공격의 `bCanBeGuarded`로 GE 적용을 막는 모의 판정이다. 플레이어 입력·방향·Perfect Guard 성공 경직은 검사하지 않는다. 가드 불가 프로필이면 이 모드를 켜도 피해를 받는다. 체력 0에서 큐브는 사라지지 않으며 Reset Test로 계속 시험할 수 있다.

패턴별 확인은 GA의 AttackMontage에서 해당 `AI Attack Trace` Notify의 `bShowDebug`를 켜고 실제 범위와 큐브 접촉을 비교한다. 양팔 사이 빈 공간, 공격 범위 밖, 취소 이후에는 접촉 로그가 없어야 한다. Start Boss Test는 정상 AI 선택을 사용하므로 모든 패턴을 정해진 순서로 강제 실행하는 기능은 아니다.

큐브는 Tick·물리·Overlap 이벤트·Navigation 영향을 사용하지 않는다. `Player` Object Type으로서 `EnemyAttack` 프로필 Sweep에만 공격 대상으로 잡히므로 이동 장애물이 되지 않는다. 모양을 늘릴 때는 Actor Scale로 시각 큐브와 HitBox를 함께 조절한다. 테스트용 Actor는 실제 플레이 맵에 상시 배치하지 않는다.

공격은 플레이어 코드와 별개인 `UAIAttackTraceComponent`를 사용한다. 보스와 일반 AI가 사용할 수 있다. 데미지 후보와 가드 허용 여부는 **같은 접촉 결과와 같은 타격 구간**을 사용한다. 별도의 큰 가드 범위는 없다.

## 에디터에서 조절할 곳

| 위치 | 역할 | 조절할 항목 |
| --- | --- | --- |
| BP_BossCrunch의 Hurtbox 박스 | 보스가 맞는 부위 | 박스 위치·회전·크기, Region |
| Data의 기존 8개 패턴 DA | 어떤 공격 GA를 선택할지 | AbilityClass, 선택 조건 |
| Data/Combat의 공격 DA | 공격하는 부위와 크기 | Parts, bCanBeGuarded |
| 각 GA의 AttackMontage | 공격 동작과 판정 시간 | AI Attack Trace Notify의 시작·끝 |

직접 배치한 피격 박스는 이번 공격 설정에서 수정하지 않는다. 피격 박스를 늘려도 공격 범위가 커지지는 않는다.

## 공격 DA의 Parts

Parts는 한 타격에서 함께 사용할 부위 목록이다. 각 부위를 독립적으로 검사하므로 양팔 사이 빈 공간을 공격 범위로 채우지 않는다.

| 설정 | 의미 |
| --- | --- |
| Shape = Sphere | 각 샘플의 이전→현재 위치를 구체 Sweep한다. |
| BaseSocket / TipSocket | 부위 시작/끝의 소켓 또는 뼈. 샘플 1개면 Base만 사용한다. |
| SampleCount / TraceRadius | 시작~끝에 배치할 구체 수 / 구체 반경(cm). |
| BaseOffset / TipOffset | 각 소켓의 로컬 좌표에서 시작/끝 위치를 옮긴다. |
| Shape = Box | BaseSocket에 붙은 박스 중심의 이전→현재 위치를 Sweep한다. |
| BoxHalfExtent / BoxRotation | 각 축 반크기(cm) / 소켓 회전에 더할 박스 회전. |
| bCanBeGuarded | 같은 접촉에 가드를 허용할지. Perfect Guard 성공을 뜻하지 않는다. |

MeshComponentName을 비우면 SetTraceMesh()에 등록한 메시를 사용한다. AI 공격은 `EnemyAttack` 프로필로 Sweep한다. 기존 TraceChannel 필드는 에셋 호환을 위해 deprecated 상태로 남아 있으며 런타임 판정에는 사용하지 않는다. 모양의 크기는 월드 cm, 오프셋은 소켓 로컬 좌표다.

몸통 돌진은 Parts에 Box 하나를 추가해 몸통 소켓, 중심 오프셋, 반크기를 설정하면 된다. BoxHalfExtent (30,40,50)은 전체 크기 60×80×100cm다. 박스의 이동은 연속 검사하고 회전은 현재 방향을 사용하므로 크게 회전하는 공격은 모션과 범위를 따로 확인한다.

## 연결된 Crunch 8개 패턴

모든 GA는 프로젝트의 /Game/Ter/Boss/Crunch/Animation 몽타주를 사용한다. Basic02~04, Heavy01~03은 기존 몽타주를 복사했고 세그먼트·속도·기존 이동 Notify를 보존했다. Basic01과 FrontDash에는 공격 Notify를 갱신/추가했다.

| 패턴 | 타격 부위 | Montage 판정 시간(초) |
| --- | --- | --- |
| Basic01 | 왼팔 훅 → 오른팔 복부 펀치 | 0.6267~0.7933 / 1.9850~2.1383 |
| Basic02 | 오른팔 훅 → 왼팔 어퍼컷 | 0.5286~0.6952 / 1.7710~1.9376 |
| Basic03 | 왼팔 펀치 → 오른팔 펀치 → 왼팔 어퍼컷 | 0.7000~0.8333 / 2.1286~2.2714 / 2.9286~3.0619 |
| Basic04 | 왼팔 어퍼컷 → 오른팔 펀치 → 왼팔 펀치 | 0.4556~0.5667 / 1.4611~1.5722 / 2.1922~2.3033 |
| Heavy01 | 양팔 횡방향 스윙 | 1.2333~1.4333 |
| Heavy02 | 오른팔 어퍼컷 | 0.8600~1.0267 |
| Heavy03 | 양팔 내리찍기 | 1.8944~2.0153 |
| DashAttack | 앞으로 내민 왼팔 | 0.3876~1.2286 |

프로필 경로는 /Game/Ter/Boss/Crunch/Data/Combat이다.

- DA_Crunch_FistLeft: lowerarm_l→hand_l, 손 끝 X 오프셋 +25cm.
- DA_Crunch_FistRight: lowerarm_r→hand_r, 손 끝 X 오프셋 -25cm.
- DA_Crunch_BothArms: 위 왼팔·오른팔을 독립적인 2개 Part로 사용.

기존 Fist 이름은 유지하지만 주먹과 전완을 함께 덮는다. 팔당 샘플 3개, 반경 35cm다. Black Site 메시의 전완 시작~손 끝은 약 91cm, 샘플 간격은 약 46cm라 구체가 겹친다. 정확한 메시 실루엣은 아니므로 크기·오프셋·구간은 플레이하면서 다듬을 시작값이다.

Dash는 포즈와 캡처에서 왼팔을 앞으로 내밀고 오른팔은 뒤에 둔다. 현재는 앞쪽 왼팔을 사용한다. Heavy03은 양팔 접촉을 처리하며 별도 지면 충격파는 추가하지 않았다.

## 판정 시간 조절

GA의 AttackMontage를 열고 AI Attack Trace 트랙의 구간을 움직이거나 길이를 조절한다. Notify의 TraceData로 부위를 선택하고 HitId로 타격을 구분한다. 연타는 타격마다 별도 구간을 둔다. 양팔 동시 공격은 Notify 하나에 BothArms DA를 연결한다. 두 공격 Notify 구간을 겹치게 두지 않는다.

같은 DA를 사용하는 공격은 크기·가드 설정도 함께 바뀐다. 특정 타격만 따로 조절하려면 DA를 복제하고 해당 Notify의 TraceData를 교체한다.

새 Notify의 시작·끝 Link Method는 Proportional이다. 세그먼트 속도를 바꾸면 같은 애니메이션 지점을 따라간다. 애니메이션 자체를 교체하거나 편집하면 구간을 다시 확인한다. 기존 Notify 오프셋은 호환을 위해 Advanced에 남겼지만 새 설정은 DA Part의 오프셋에서 조절한다.

Notify의 bShowDebug를 켜면 미리보기에서 모양을, 실행 중에는 Sweep 경로를 확인할 수 있다. 조정 후에는 끈다. 별도 Perfect Guard Notify는 필요 없고 Basic01의 기존 별도 Perfect Guard 구간은 제거했다.

## Ability와 피해/방어 연결

보스는 본 공격 시작에 BeginAttack()을 호출한다. 준비 동작에서는 판정을 허용하지 않는다. Recovery, 취소, Ability 종료, Actor 종료 시 EndAttack()으로 정리한다.

OnAttackTraceHit(Hit, HitId, bCanBeGuarded)에 동일한 접촉 결과를 전달한다. 여기서 플레이어의 가드 입력 상태·방향·무적 등을 검사해 성공 반응 또는 피해 GameplayEffect를 처리한다. 현재 작업은 접촉 판정과 데이터 연결이며 **HP 피해 적용·플레이어 Perfect Guard 성공 처리는 이 이벤트에 연결해야 한다.**

bGuardableWindowOpen은 실제 Trace 구간과 프로필의 허용값을 따른다. 별도 `Ter.Combat.Event.GuardableWindow.Begin/End`는 이 값을 바꾸지 않는다. Begin은 첫 접촉을 즉시 검사하고 End는 마지막 이동을 검사한 뒤 닫는다.

일반 AI는 메시 등록 후 공격 시작/종료에 BeginAttack()/EndAttack()을 호출하고 OnTraceHit를 받으면 된다. 플레이어의 공격 Trace 구현을 공유하거나 수정하지 않는다.

## 보스 GE 피해 연결

`GE_BossDamage`의 Details → Boss → Damage → `Damage SetByCaller Tag`에서 피해 태그를 확인하고 수정한다. 기본값은 `Ter.Combat.Data.Damage.Fixed`다. 보스 코드와 테스트 큐브 모두 선택한 GE의 이 속성을 읽으므로 태그를 코드에 별도로 맞춰 넣지 않는다. 실제 타격 수치는 패턴 DA의 Damage에 둔다. 플레이어 Modifier/Execution도 이 태그를 읽어야 한다. 대상 Attribute가 없는 빈 Modifier는 GE 적용을 막으므로 추가하지 않는다.

에셋 폴더는 `/Game/Ter/Boss/Ability/GA`와 `/Game/Ter/Boss/Ability/GE`를 사용한다. 기존 GA는 Content Browser에서 이동하여 DA의 AbilityClass 참조를 보존한다. `GE/GE_BossDamage`는 네이티브 `BossDamageEffect`를 부모로 생성하고 각 공격 GA의 DamageEffect에 같은 GE 클래스를 지정한다. 네이티브 기본 GE는 Instant이며 플레이어 AttributeSet을 가정하는 Modifier/Execution은 없다. 플레이어 체력 속성이 준비되면 이 한 GE의 수신 Attribute/Execution을 연결한다. 보스 측은 플레이어 HealthAttributeSet을 만들거나 등록하지 않는다.

패턴 시트의 `Damage`는 각 타격의 피해량이다. Basic 4종은 20, Heavy01/02는 35, Heavy03/DashAttack은 50, Reposition은 0이다. 연타는 매 구간에서 동일 피해를 적용한다. Damage 열은 필수이며, 누락되면 DT와 DA를 수정하지 않고 시트 범위를 확인하라는 오류를 반환한다. 0 이상 유한 숫자만 허용한다.

`Data/Parser/BossPartternDataParser`의 범위는 Damage가 있는 M열을 포함해야 한다(예: A1:M10). DataParser의 TargetTable은 DT_BossPattern, TargetPatterns는 기존 패턴 DA 목록이다. Load Google Sheet Data 성공 후 DT와 대상 DA를 저장한다. DT만 CSV로 재가져오기하면 DA는 갱신되지 않는다. bSaveNormalizedJson을 켜면 가져온 헤더와 피해 수치를 Saved/GoogleSheetLoader의 JSON으로 확인할 수 있다.

`UBossAttackAbility`는 Spec의 SourceObject인 Pattern DA에서 Damage를 읽고 서버에서 `UBossDamageLibrary::ApplyDamage`를 호출한다. `Ter.Combat.Data.Damage.Fixed`에 양수 SetByCaller 값을 넣고 HitResult를 EffectContext에 보존하여 대상 ASC에 GE를 적용한다. 대상 Actor는 IAbilitySystemInterface로 실제 ASC를 반환해야 한다. 플레이어 담당자가 GE의 Modifier/Execution과 자신의 AttributeSet을 연결해야 실제 플레이어 HP가 줄어든다. 메시지 버스는 피해 적용에 사용하지 않는다.

테스트 큐브는 ASC의 OnGameplayEffectAppliedDelegateToSelf에서 BossDamageEffect 계열 GE의 SetByCaller 값을 읽어 임시 HP를 계산한다. 게임용 Health AttributeSet을 사용하지 않는다. GE가 실제로 적용되지 않으면 큐브 HP도 차감하지 않는다. BP_AICombatTestDummy는 Compile 후 저장한다.

Perfect Guard GA가 유효한 방어 구간에 `Ter.Combat.State.PerfectGuard`를 부여하면 가드 가능한 공격의 GE 적용을 건너뛴다. 방향 검사·입력·성공 경직은 별도 플레이어 연동이다. 테스트 큐브의 Perfect Guard Test Mode를 바꾼 뒤 Reset Test를 누르면 이 태그를 갱신한다.

에디터 검증은 `Ter.AI.AttackTrace`, `Ter.Boss.SheetImport`와 실제 패턴 큐브 테스트로 진행한다.
## 받는 부위와 비용

피격은 AIHurtboxComponent의 단순 박스다. Crunch는 몸통·머리·좌우 상완/전완·좌우 다리의 8개 박스이며 상완과 전완은 같은 팔 Region을 공유한다. Get Hit Region(Hit)은 맞은 박스의 Region을 직접 읽는다. 적중 후 BoneName 조회, 부모 뼈 순회, PhysicsAsset 부위 판정은 하지 않는다. 부위별 피해 배율이나 별도 체력은 없다.

- 공격 Trace와 피격 박스에는 자체 Tick이 없다. Sweep은 활성 Notify의 Begin/Tick/End에서만 수행한다.
- 현재 단일 팔은 3회, 양팔은 6회 Sweep한다. 모든 Part 합계는 최대 32회다.
- 소켓 유효성·모양 검증은 구간 시작 때 수행한다. 샘플은 inline 버퍼, Sweep 결과 배열은 재사용한다.
- 모든 Part가 같은 타격의 Actor 중복 목록을 공유한다. 여러 팔/피격 박스가 닿아도 한 번 전달하고 다음 타격에서는 다시 맞힐 수 있다.
- 접촉 callback에서 공격을 취소하면 남은 후보 전달도 중단한다.
- 기본 SkeletalMesh는 공격 중에만 화면 밖에서도 뼈를 갱신하고 종료 시 원래 Tick 정책을 복원한다.
- 피격 박스는 `Enemy` Object Type의 QueryOnly 컴포넌트이며 Overlap 이벤트·물리 시뮬레이션·Navigation 영향이 없다. `Attack`에만 Overlap 응답하므로 `PlayerAttack` 프로필 Sweep의 대상이 된다.
- 이동 충돌은 캡슐이 담당하고, 보스 캡슐 설정은 기존대로 유지하며 메시 충돌은 꺼 둔다.

공격하지 않는 AI의 화면 밖 피격 박스는 기존 메시의 뼈 갱신 정책을 따른다. 모든 AI의 뼈를 상시 갱신하는 정책은 추가하지 않았다. 프레임 개선량은 측정하지 않았다.

검증: TerGameEditor Win64 Development 빌드, Ter.AI.AttackTrace, Ter.Boss.MontageExecution 통과. 독립 팔 사이 빈 공간, 중복 차단, Box 크기·회전·오프셋·이동, 초기/최종 접촉, 취소, 뼈 갱신 복원을 검사한다. Boss 테스트는 실제 에디터 프레임이 진행되는 Automation RunTests Ter.Boss.MontageExecution 큐로 실행한다.
