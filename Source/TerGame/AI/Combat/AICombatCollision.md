# AI 공격 Trace와 피격 박스 사용

AI 공격은 `UAIAttackTraceComponent`가 소켓의 이전 위치와 현재 위치 사이를 Sphere Sweep하고, AI가 받는 판정은 `UAIHurtboxComponent`의 단순 박스를 사용한다. 플레이어의 기존 `Ter Attack Trace` 구현은 별도로 유지한다.

## 공격 구간 설정

1. `UAIAttackTraceData` 데이터 에셋에 공격 판정 프로필을 작성한다.
2. 공격 Montage의 실제 타격 구간에 `AI Attack Trace` NotifyState를 배치한다.
3. NotifyState의 `TraceData`, `HitId`, `BaseOffset`, `TipOffset`을 설정한다.
4. `bShowDebug`를 켜서 애니메이션 미리보기의 구체와 실행 중 Sweep 경로를 확인한다. 조정이 끝나면 끈다.

| 프로필 설정 | 의미 |
| --- | --- |
| `MeshComponentName` | 비우면 `SetTraceMesh()`로 등록한 메시를 사용한다. 지정하면 같은 Actor의 해당 이름 컴포넌트를 사용한다. |
| `BaseSocket`, `TipSocket` | 판정 위치를 얻을 소켓 또는 뼈 이름. 주먹은 두 이름을 같은 손 소켓으로 지정할 수 있다. |
| `SampleCount` | 1~32. `1`이면 Base 위치 한 개만 Sweep한다. 무기처럼 긴 판정은 Base~Tip 사이 샘플을 늘린다. |
| `TraceRadius` | Sweep 구체의 반경(cm). |
| `TraceChannel` | 기본 `CombatTrace` (`ECC_GameTraceChannel4`). |
| `bCanBeParried` | 해당 타격 자체의 패링 허용 여부. 플레이어 패링 성공을 뜻하지 않는다. |

NotifyState의 `BaseOffset`과 `TipOffset`은 각 소켓의 로컬 좌표 기준(cm)이다. 주먹은 `SampleCount=1`로 시작하고 `BaseOffset`과 반경을 조절한다. 이때 Tip 설정은 샘플 위치에 기여하지 않지만 유효한 이름은 지정해야 한다.

`HitId`는 `Punch1`, `Punch2`처럼 타격을 구분해 후속 규칙에 전달하는 이름이다. 중복 제거 키가 아니다. 연타는 타격마다 별도 NotifyState 구간을 배치한다. 한 Trace 컴포넌트에는 동시에 하나의 구간만 활성화할 수 있다.

## Ability와 연결

`ABossBaseCharacter`에는 `AttackTrace`가 있고 `BeginPlay()`에서 캐릭터 메시를 등록한다. `UBossAttackAbility`는 본 공격 시작 시 Trace 이벤트를 연결하고 `BeginAttack()`으로 허용한다. 준비 동작에서는 Trace를 허용하지 않는다. Recovery, 취소, Ability 종료와 Actor 종료 시에는 `EndAttack()`으로 정리한다.

파생 보스 GA Blueprint에서 다음 이벤트를 구현한다.

```text
OnAttackTraceHit(Hit, HitId, bCanBeParried)
  → Hit Actor가 유효한 공격 대상인지 검사
  → 플레이어의 패링 입력 상태·방향·무적 등 방어 규칙 판정
  → 패링 성공 시 성공 반응, 피해가 허용되는 경우에만 GameplayEffect 적용
```

이 이벤트에 전달되는 `bCanBeParried`는 프로필의 허용값과 보스의 현재 패링 가능 구간을 함께 검사한 결과다. 패링 가능 구간은 `Boss Gameplay Window` NotifyState의 `Boss.Event.ParryWindow.Begin/End`로 조절한다. 자동 패링 성공이나 피해 적용은 구현되어 있지 않으며 위 접점에서 연결해야 한다.

Trace Begin도 첫 접촉을 즉시 검사하므로 패링 구간은 타격 시작보다 먼저 열어야 한다. 두 Begin을 같은 시각에 두면 실행 순서에 따라 첫 접촉의 패링 허용값이 달라질 수 있다.

실제 타격 구간은 `AI Attack Trace`가 소유한다. `Boss.Event.AttackWindow.Begin/End`는 Sweep을 시작하거나 끝내는 명령이 아니므로 같은 구간을 여는 용도로 중복 배치하지 않는다.

일반 AI에서 직접 사용할 때는 `SetTraceMesh()`로 메시를 등록하고 공격 실행 시작/종료에 `BeginAttack()`/`EndAttack()`을 호출한다. 접촉은 컴포넌트의 `OnTraceHit(Hit, HitId, bCanBeParried)`를 받아 처리한다. 컴포넌트 자체는 보스의 패링 구간을 검사하지 않는다.

## 받는 부위 설정

AI Blueprint에 필요한 수만큼 `AIHurtboxComponent` 박스를 두고 Box Extent, 상대 위치/회전, `Region`을 조절한다. Crunch의 C++ 시작 구성은 몸통, 머리, 좌우 상완/전완, 좌우 다리의 8개 박스다. 상완과 전완은 같은 팔 Region을 공유한다.

`Region`은 `Unknown`, `Body`, `Head`, `LeftArm`, `RightArm`, `LeftLeg`, `RightLeg` 중 하나다. 부위별 피해 배율이나 별도 체력은 없다.

받은 공격의 `Hit`에서 Blueprint의 `Get Hit Region` 또는 C++의 다음 API로 부위를 읽는다.

```cpp
EAIHitRegion Region = UAIHurtboxComponent::GetHitRegion(Hit);
```

함수는 `Hit.GetComponent()`를 박스 컴포넌트로 확인하고 그 박스의 `Region`을 반환한다. 빈 Hit나 다른 컴포넌트는 `Unknown`이다. 공격 GA에서 전달되는 Hit는 공격받은 대상의 접촉 결과이므로, 이 함수는 대상이 AI 피격 박스를 사용할 때 적용한다.

박스를 SkeletalMesh의 소켓에 부착하는 것은 애니메이션을 따라 움직이기 위한 설정이다. 적중 후 `BoneName` 조회, 부모 뼈 순회, PhysicsAsset 부위 판정은 사용하지 않는다.

## 충돌과 비용

- 이동 충돌은 캐릭터 캡슐이 담당한다. 보스 캡슐은 `CombatTrace`와 `Visibility`를 무시하고 메시 충돌은 꺼 둔다.
- 피격 박스는 `QueryOnly`이며 `CombatTrace`와 `Visibility`에만 Overlap 응답한다. Visibility 응답은 기존 플레이어 Trace와 연결하기 위한 것이다.
- 공격 Trace와 피격 박스는 자체 Tick을 사용하지 않는다. 공격 Sweep은 활성 NotifyState 구간의 Begin/Tick/End에서만 수행한다.
- 등록한 기본 메시가 SkeletalMesh이면 공격 실행 중에만 화면 밖에서도 뼈 위치를 갱신하고, 종료 시 기존 애니메이션 Tick 설정으로 복원한다. 소켓 존재는 구간 시작 때 검사하고, 주먹의 샘플 1개는 소켓 변환도 1개만 읽는다.
- 피격 박스에는 Overlap 이벤트, 물리 시뮬레이션, Navigation 영향이 없다. Overlap 응답은 Sweep 결과를 얻기 위한 것이며 이벤트 생성과 별개다.
- 같은 구간에서는 Actor당 접촉을 한 번 전달한다. 여러 샘플이나 여러 부위 박스가 닿아도 중복 타격하지 않는다. 첫 검출 Hit의 부위를 전달하며 머리 등 특정 부위를 우선 선택하지 않는다.
- 새 구간에서 피격 목록이 초기화되므로 연속 공격의 다음 타격은 같은 대상을 다시 맞힐 수 있다. 피격 처리 중 공격이 취소되면 남은 접촉 전달도 중단한다.
- 샘플과 박스 수는 필요한 만큼만 사용한다. 주먹은 샘플 1개로 시작하고 범위/크기는 동작에 맞춰 조절한다.

공격하지 않는 AI의 화면 밖 피격 박스는 기존 메시의 뼈 갱신 정책을 따른다. 렌더되지 않는 AI도 정밀하게 맞혀야 하는 상황은 전투 거리·활성 상태에 따른 메시 갱신 정책을 추가로 정해야 한다. 현재는 모든 AI의 뼈를 상시 갱신하지 않는다.

## 연결된 시작 예시

`GA_Crunch_Basic01`은 `/Game/Ter/Boss/Crunch/Animation/AM_Crunch_Basic01_Trace`를 사용한다. 원본 Montage의 세그먼트와 동작을 복사하고 아래 구간을 추가했다. 다른 패턴의 타격 시점은 아직 배치하지 않았다.

| 타격 | Montage 시간(초) | 프로필 | 소켓 로컬 X 오프셋 |
| --- | --- | --- | --- |
| `Hook_Left` | 0.6267~0.7767 | `/Game/Ter/Boss/Crunch/Data/Combat/DA_Crunch_FistLeft` | +25cm |
| `GutPunch_Right` | 1.9767~2.0850 | `/Game/Ter/Boss/Crunch/Data/Combat/DA_Crunch_FistRight` | -25cm |

두 프로필은 샘플 1개, 반경 35cm로 시작한다. 패링 구간은 각각 0.60~0.82초, 1.95~2.12초이고 Recovery 이벤트는 2.6097초에 있다. 공격과 패링은 별도 Notify 트랙에 배치했다. 시작·끝의 Link Method는 `Proportional`이므로 Montage 세그먼트 재생 속도를 조절할 때 같은 애니메이션 지점을 따라간다. 애니메이션 자체를 바꾸면 구간을 다시 확인해야 한다.

박스 크기·오프셋·타격 구간은 모션에 맞춰 더 다듬을 시작값이다. Crunch Black Site 메시에서 훅/펀치 자세의 부착 이동과 박스 설정을 확인했으며 정밀한 실루엣 일치나 FPS 개선량을 보장하는 값은 아니다.

검증: `TerGameEditor Win64 Development` 빌드, `Ter.AI.AttackTrace`, `Ter.Boss.MontageExecution` 통과. 후자는 실제 에디터 프레임이 진행되는 Automation 창 또는 `Automation RunTests Ter.Boss.MontageExecution` 큐로 실행한다.
