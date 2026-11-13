# AI 공격 Trace와 피격 박스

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

몸통 돌진은 Parts에 Box 하나를 추가해 몸통 소켓, 중심 오프셋, 반크기를 설정하면 된다. BoxHalfExtent (30,40,50)은 전체 크기 60×80×100cm다. 박스의 이동은 샘플 사이를 Sweep하고 회전은 각 애니메이션 샘플의 방향을 사용한다. 한 Sweep 안에서 회전까지 연속 검사하는 것은 아니므로 크게 회전하는 공격은 모션과 범위를 따로 확인한다.

## 애니메이션 기준 샘플링

`AI Attack Trace` Notify는 플레이어의 무기 Trace처럼 원본 애니메이션을 1/120초 간격으로 샘플링한다. 렌더 프레임 사이에 지나간 포즈도 추출해 이전 샘플에서 다음 샘플까지 Sweep한다. 애니메이션에 저장된 키 프레임에서만 검사하는 방식은 아니다. 재생 속도는 애니메이션 진행 시간에 반영되며, 캐릭터 메시의 이동·회전은 샘플 사이에 보간한다.

기존 Notify와 TraceData 설정은 그대로 사용한다. 기본 메시의 손·발 등 서로 다른 뼈/소켓과, 그 메시에 소켓으로 부착한 무기를 지원한다. 여러 Part는 필요한 뼈 목록을 구간 시작 때 준비하고 샘플당 포즈를 한 번 추출해 함께 사용한다. 부착 무기의 소켓·부착 오프셋은 구간 시작 때 고정한다.

원본 포즈를 사용하므로 AnimBP의 슬롯 블렌딩·IK·Additive 결과는 반영하지 않는다. 몽타주는 단일 슬롯의 비 Additive 애니메이션을 사용해야 한다. 지원하지 않는 포즈나 소켓은 Trace 시작에 실패하며 현재 메시 포즈로 대체하지 않는다.

정상 Notify 종료는 남은 샘플과 정확한 끝 시점을 검사한다. 취소·중단 시에는 남은 공격 구간을 추가 검사하지 않고 정리한다. 애니메이션 시간이 뒤로 이동하면 기존 궤적을 연결하지 않고 구간을 닫는다. Notify와 몽타주 인스턴스를 구분해 이전 재생의 Tick/End가 새 구간을 조작하지 않게 한다.

애니메이션 정보 없이 직접 호출하는 기존 `StartTrace` / `UpdateTrace` / `EndTrace` API는 현재 소켓 기준 동작을 유지한다.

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

OnAttackTraceHit(Hit, HitId, bCanBeGuarded)에 동일한 접촉 결과를 전달한 뒤, C++ 공용 `FTerCombatHitDispatcher`가 `FTerCombatHitRequest`를 대상의 `ITerDamageable` 인터페이스로 보낸다. 가드·Perfect Guard·장갑·Health/Poise 분배는 대상 DamageReceiver가 판정한다.

bGuardableWindowOpen은 실제 Trace 구간과 프로필의 허용값을 따른다. 별도 `Ter.Combat.Event.GuardableWindow.Begin/End`는 이 값을 바꾸지 않는다. Begin은 시작 포즈의 접촉을 즉시 검사하고 정상 End는 남은 샘플을 검사한 뒤 닫는다.

일반 AI는 메시 등록 후 공격 시작/종료에 BeginAttack()/EndAttack()을 호출하고 OnTraceHit를 받으면 된다. 플레이어의 공격 Trace 구현을 공유하거나 수정하지 않는다.

## 보스 CombatHit 연결

보스 공격은 패턴 DA의 `Damage`를 `Ter.Combat.Data.Damage.Fixed`, `PoiseDamage`를 `Ter.Combat.Data.PoiseDamage`로 담아 공용 Dispatcher에 전달한다. Dispatcher는 `UTerGE_Damage`와 `UTerGE_PoiseDamage` Spec을 같은 `FTerGameplayEffectContext`로 만들고 HitResult, HitId, 가드 가능 여부와 공격 방향을 함께 보낸다.


패턴 시트의 `Damage`와 `PoiseDamage`는 각 타격의 체력 원본 피해와 강인도 피해다. 연타는 매 구간에서 같은 패턴 값을 적용한다. 두 열은 필수이며 0 이상 유한 숫자만 허용한다.

`Data/Parser/BossPartternDataParser`의 범위는 `Damage`와 `PoiseDamage` 열을 모두 포함해야 한다. TargetTable은 DT_BossPattern, TargetPatterns는 기존 패턴 DA 목록이다. Load Google Sheet Data 성공 후 DT와 대상 DA를 저장한다. DT만 CSV로 재가져오기하면 DA는 갱신되지 않는다.

`UBossAttackAbility`는 서버에서 Pattern DA 값을 읽고 Dispatcher를 호출한다. 대상 Actor는 `ITerDamageable`을 구현해야 하며, 실제 캐릭터는 자신의 DamageReceiver로 요청을 위임한다.


Perfect Guard GA가 유효한 방어 구간에 `Ter.Combat.State.PerfectGuard`를 부여하면 플레이어 DamageReceiver가 가드 가능 여부와 정면 판정을 확인한다.

## 받는 부위와 비용

피격은 AIHurtboxComponent의 단순 박스다. Crunch는 몸통·머리·좌우 상완/전완·좌우 다리의 8개 박스이며 상완과 전완은 같은 팔 Region을 공유한다. Get Hit Region(Hit)은 맞은 박스의 Region을 직접 읽는다. 적중 후 BoneName 조회, 부모 뼈 순회, PhysicsAsset 부위 판정은 하지 않는다. 부위별 피해 배율이나 별도 체력은 없다.

- 공격 Trace와 피격 박스에는 자체 Tick이 없다. Sweep은 활성 Notify의 Begin/Tick/End에서만 수행한다.
- 애니메이션 시간 샘플당 단일 팔은 3회, 양팔은 6회 Sweep한다. 모든 Part 합계는 샘플당 최대 32회다. 낮은 FPS나 빠른 재생에서는 Notify 한 번에 여러 시간 샘플을 처리한다.
- 소켓 유효성·모양 검증은 구간 시작 때 수행한다. 샘플은 inline 버퍼, Sweep 결과 배열은 재사용한다.
- 모든 Part가 같은 타격의 Actor 중복 목록을 공유한다. 여러 팔/피격 박스가 닿아도 한 번 전달하고 다음 타격에서는 다시 맞힐 수 있다.
- 접촉 callback에서 공격을 취소하면 남은 후보 전달도 중단한다.
- 연타 간격은 기존대로 월드 시간을 사용한다. 저스트닷지 검출기는 한 Notify 갱신의 여러 시간 샘플 안에서 중복 전달하지 않고 다음 갱신에서 다시 검출할 수 있다.
- 기본 SkeletalMesh는 공격 중에만 화면 밖에서도 뼈를 갱신하고 종료 시 원래 Tick 정책을 복원한다.
- 피격 박스는 `Enemy` Object Type의 QueryOnly 컴포넌트이며 Overlap 이벤트·물리 시뮬레이션·Navigation 영향이 없다. `Attack`에만 Overlap 응답하므로 `PlayerAttack` 프로필 Sweep의 대상이 된다.
- 이동 충돌은 캡슐이 담당하고, 보스 캡슐 설정은 기존대로 유지하며 메시 충돌은 꺼 둔다.

공격하지 않는 AI의 화면 밖 피격 박스는 기존 메시의 뼈 갱신 정책을 따른다. 모든 AI의 뼈를 상시 갱신하는 정책은 추가하지 않았다. 프레임 개선량은 측정하지 않았다.
