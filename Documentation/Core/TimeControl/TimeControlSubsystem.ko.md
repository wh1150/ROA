# Time Control Subsystem

기준일: 2026-11-18. 현재 C++ 구현 기준이며, 이번 문서 작성에서 빌드·PIE·성능 측정은 실행하지 않았다.

## 역할과 범위

`UTerTimeControlSubsystem`은 게임 World마다 생성되는 공통 시간 시스템이다.

- `World / Player / Real` 시간과 Delta 조회
- 싱글플레이용 지정 플레이어 Clock 누적
- 우선순위가 있는 월드 슬로모션과 액터 속도 보정
- 공격 Niagara의 슬로모션 보정
- 공격자·피격자의 히트스톱 적용과 복원

시간을 사용하는 객체는 별도로 Clock을 등록하지 않는다. `ETerTimeBasis`만 전달해 조회한다. 시간 기준은 Gameplay Tag가 아닌 enum이며, 일반 `FTimerManager`와 GAS의 시간 처리가 자동으로 전환되는 구조는 아니다. 필요한 곳만 기준별 타이머나 `UTerTimedGameplayEffect`를 사용한다.

## 시간 기준

| 기준 | 현재 시각 | Delta | 월드 일시정지 | 현재 히트스톱 |
|---|---|---|---|---|
| `World` | `UWorld::GetTimeSeconds()` | World Delta | 멈춤 | 시계는 계속 진행 |
| `Player` | 지정 플레이어의 공통 누적 시각 | World Delta × 지정 플레이어 `CustomTimeDilation` | 멈춤 | 시계는 계속 진행 |
| `Real` | `UWorld::GetRealTimeSeconds()` | World의 Real Delta | 시계는 진행 | 시계는 계속 진행 |

`Real`은 해당 World의 실제 경과 시간이다. 시스템 날짜나 저장 가능한 전역 시각이 아니다. World가 바뀌면 이전 World의 시각과 직접 비교하지 않는다.

예를 들어 월드 속도가 `0.25`, 플레이어 `CustomTimeDilation`이 `4`이면 실제 1초 동안 World는 약 0.25초, Player는 약 1초 진행한다. 플레이어 보정이 없다면 Player도 월드 슬로모션을 따른다.

### Real 시간과 일시정지 중 실행의 차이

Real 시계가 진행해도 이를 읽는 Tick·타이머·콜백이 일시정지 중 실행된다는 뜻은 아니다. 각 소비자의 실행 정책을 따로 확인해야 한다. 서브시스템은 일시정지 중 Tick을 허용하는 별도 override가 없다.

슬로모션 지속시간과 히트스톱 종료 시각도 Real로 기록하지만, 종료 처리는 서브시스템이 다음에 갱신될 때 수행된다. 일시정지 중 종료 시각을 넘겼다면 재개 후 갱신에서 만료 처리될 수 있다.

## 지정 플레이어와 Clock 수명

`ATerPlayerController::SetPawn()`이 `SetTimePlayer(InPawn)`을 호출한다. 일반 빙의·빙의 해제·리스폰 경로에서 현재 Pawn이 자동으로 지정된다.

- 기준 플레이어는 World당 하나이며, 모든 소비자가 같은 Player 시각을 읽는다.
- 소비자 자신의 Owner 속도가 아니라 지정 플레이어의 속도를 따른다.
- 플레이어는 약한 참조로 보관한다.
- 플레이어 교체 시 이전 플레이어의 경과 시간을 먼저 반영하고 새 기준점을 잡는다.
- 누적 시각은 플레이어 교체에도 유지된다. 지정 플레이어가 없는 동안은 마지막 시각을 유지한다.
- 같은 플레이어를 다시 지정해도 진행 중인 시간은 초기화하지 않는다.
- Clock은 World 수명에 속하며 저장·복제하지 않는다. 멀티플레이어별 독립 Clock은 지원하지 않는다.

실제 누적은 `UpdatePlayerClock()`에서 수행한다.

```text
PlayerTimeSeconds += (현재 World 시각 - 이전 World 시각)
                     × 지정 플레이어.CustomTimeDilation
```

같은 World 시각에 반복 조회하거나 Tick과 조회가 모두 발생해도 중복 누적하지 않는다. 서브시스템의 슬로모션 변경 직전에도 갱신하여, 이미 지난 구간을 변경된 배율로 계산하지 않도록 한다. 외부 코드가 직접 `CustomTimeDilation`을 변경하는 경우에는 그 코드의 변경·조회 순서도 검토해야 한다.

## 조회 API와 사용 방법

다음 함수는 Blueprint에서도 사용할 수 있다.

| 함수 | 용도 |
|---|---|
| `GetTimeSeconds(Basis)` | 종료 시각, 다음 실행 시각, 경과 시간 비교. 반환형 `double` |
| `GetDeltaSeconds(Basis)` | 매 프레임 회복량·진행량 계산. 반환형 `float` |
| `SetTimePlayer(Player)` | 기준 플레이어 지정. 일반 소비자는 호출할 필요 없음 |

### 쿨타임: 종료 시각 비교

```cpp
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"

// 시작 시: EndTime은 소비자가 보관하는 double 멤버.
if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
{
    EndTime = Time->GetTimeSeconds(ETerTimeBasis::Player) + CooldownSeconds;
}

// 이후 소비자의 갱신 시점에서 완료 여부를 판단한다.
if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
{
    const bool bFinished = Time->GetTimeSeconds(ETerTimeBasis::Player) >= EndTime;
    // bFinished에 따라 해당 기능의 완료 처리를 수행한다.
}
```

소비자는 대기 활성 여부와 종료 시각을 보관해야 한다. 진행 중 시간 기준을 변경하려면 남은 시간을 새 Clock 기준으로 다시 설정해야 한다. 서로 다른 기준의 시각을 그대로 빼지 않는다.

### 매 프레임 진행량

```cpp
if (auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
{
    const float Amount = RatePerSecond * Time->GetDeltaSeconds(ETerTimeBasis::Player);
    // Amount만큼 회복하거나 진행한다.
}
```

`GetDeltaSeconds()`는 매 호출마다 소비한 시간을 제거하는 API가 아니다. 같은 프레임 여러 번 적용하면 중복 처리된다. 매 프레임 실행되는 기능에 사용하고, 간헐적 갱신이나 주기 회복에는 현재 시각 차이 또는 실행 시각 비교를 사용한다.

컴포넌트 `DeltaTime`에는 이미 Owner의 `CustomTimeDilation`이 반영될 수 있다. 여기에 플레이어 배율을 다시 곱하지 않는다. 히트스톱으로 꺼지는 Movement Tick 안에서만 검사하면, Player 시계가 진행해도 완료 처리는 실행되지 않는다.

### 설정값: `FTerTimeValue`

```cpp
FTerTimeValue Lifetime = {0.3f, ETerTimeBasis::Player};
```

`Seconds`와 `Basis`를 묶은 설정 구조체다. 기본값은 `0초 / World`이며, 에디터 Details에서는 숫자와 enum이 한 줄에 표시되도록 커스터마이징되어 있다. 구조체 자체가 타이머를 실행하거나 만료를 검사하지는 않는다.

`TerTime::GetSample`, `TerTime::GetDeltaSeconds`, `FTerTimeClock`은 같은 헤더에 있는 계산 도구다. `FTerTimeClock`은 게임 서브시스템이 없는 에디터 프리뷰 등에 사용한다. `Reset()` 없이 처음 `Advance()`하면 기준점만 잡고 0을 반환한다. 일반 게임 로직은 서브시스템의 공통 조회 API를 사용한다.

## 기준별 타이머

종료 시각을 직접 보관·비교하지 않고 완료 콜백만 필요하면 서브시스템 타이머를 사용한다. C++ API다.

| API | 동작 |
|---|---|
| `SetTimer(Basis, Seconds, Callback)` | 지정 기준 시계가 `현재 + Seconds`에 도달하면 한 번 실행. `FGuid` 핸들 반환 |
| `RestartTimer(Handle, Seconds)` | 같은 기준으로 지금부터 다시 시작. 이미 실행·해제됐으면 `false` |
| `ClearTimer(Handle)` | 해제 |
| `GetTimerRemaining(Handle)` | 남은 시간. 없으면 음수 |

- 만료 검사는 서브시스템 Tick에서 한다. 타이머가 남아 있으면 Tick을 유지한다.
- 일시정지 중에는 서브시스템이 Tick하지 않는다. World·Player 타이머는 시계도 멈추고, Real 타이머는 재개 후 첫 Tick에 만료 처리된다.
- 기준 플레이어가 없으면 Player 시계가 멈추므로 Player 타이머도 진행하지 않는다.
- 만료된 타이머는 콜백 실행 전에 목록에서 제거한다. 콜백에서 다른 타이머를 설정·해제해도 된다.

## 시간 기준 Gameplay Effect: `UTerTimedGameplayEffect`

GAS의 GE 지속시간·주기는 World `FTimerManager`로만 동작한다. 다른 기준이 필요한 GE는 부모 클래스를 `UTerTimedGameplayEffect`로 지정한다. 부모를 바꾸지 않은 기존 GE는 영향이 없다.

- `Duration`(`FTerTimeValue`)에서 초와 기준(World / Player / Real)을 정한다. 0 이하이면 제거할 때까지 유지한다.
- Spec SetByCaller `Ter.Time.Data.Duration`이 있으면 `Duration.Seconds` 대신 사용한다.
- GAS에서는 Infinite로 유지되고, 내부 컴포넌트가 적용 시점에 서브시스템 타이머를 건다. 만료되면 `RemoveActiveGameplayEffect`로 제거한다. 다른 이유로 먼저 제거되면 타이머도 해제된다. 만료 처리는 권한 측에서만 한다.
- GAS의 남은 시간 조회는 Infinite로 보인다. 남은 시간·재시작은 `UTerTimedGameplayEffect::GetTimeRemaining` / `RestartDuration`을 사용한다.
- 데이터 검증: DurationPolicy는 Infinite여야 하고, Period는 아직 지원하지 않으며, 내부 컴포넌트를 지우면 오류다.
- GA의 타이머와 GAS 쿨타임 GE는 아직 전환하지 않았다.

## 슬로모션

다음 기능은 C++ API다. 요청 핸들 `FGuid`로 개별 취소한다.

| API | 동작 |
|---|---|
| `RequestSlowMotion` | Real 지속시간으로 진행하는 슬로모션 요청 |
| `RequestAnimationSlowMotion` | 외부에서 전달한 애니메이션 진행률로 평가하는 요청 |
| `UpdateSlowMotionProgress` | 애니메이션 요청의 진행률을 0~1로 갱신 |
| `CancelSlowMotion` | 지정 요청 제거 후 남은 요청 재평가 |

커브 X는 정규화 진행률, Y는 요청 시작 전 월드 배율에 곱할 값이다. 커브 결과는 `0.01~1`로 제한한다. 일반 요청은 양수의 유한한 지속시간과 비어 있지 않은 커브가 필요하다.

여러 요청이 겹치면 우선순위가 높은 요청을 선택한다. 우선순위가 같으면 더 작은 배율, 즉 더 강한 슬로모션을 선택한다. 여러 커브를 서로 곱하지 않는다.

`FullSpeedActor`는 `FullSpeedDelay`의 Real 시간이 지난 뒤 월드 슬로모션을 상쇄하도록 `CustomTimeDilation`을 보정한다. 이 보정은 선택되지 않은 요청의 유효한 대상에도 적용된다. 대상이 빠지면 기존 액터 배율을 복원한다. 모든 요청이 끝나면 기존 월드 배율을 복원한다.

애니메이션 요청은 메시 Owner를 속도 보정 대상으로 사용하며, 일반 지속시간 만료가 없다. 사용자는 종료 시 요청을 취소해야 한다. 메시·Owner가 유효하지 않거나 메시가 등록 해제되면 요청을 제거한다.

### 공격 Niagara 보정

`RegisterActorEffect(Effect, SourceActor)`로 공격 Niagara와 원본 액터를 연결한다. 원본 액터가 슬로모션 속도 보정 대상이면, Niagara Owner의 배율도 고려해 이펙트 재생 속도를 보정한다. 분리된 이펙트에도 적용할 수 있다.

필요한 동안 Force Solo를 사용하며, 비활성·유효하지 않은 항목은 정리한다. 정리 시 기존 Niagara 배율과 Force Solo 설정을 복원한다. 이는 Player Clock 소비자 등록과는 별개의 이펙트 보정 API다.

## 히트스톱

`RequestHitStop(Attacker, Victim, Duration, PoiseDamage)`는 유효한 `ACharacter`의 애니메이션을 일시정지하고 Character Movement Tick을 끈다. 물리 시뮬레이션 중인 메시는 적용하지 않는다.

```text
Ratio = Clamp(PoiseDamage / MaxPoiseDamage, 0, 1)
실제 지속시간 = Duration × Lerp(MinHitStopMultiplier, MaxHitStopMultiplier, Ratio)
```

설정은 Project Settings의 `Ter Time Control Settings`에서 관리한다. C++ 기본값은 `MaxPoiseDamage=100`, 최소 배율 `1`, 최대 배율 `2`다. 실제 값은 프로젝트 Config 설정을 따른다.

같은 캐릭터에 겹친 요청은 기존 종료 시각과 새 Real 종료 시각 중 더 늦은 값을 사용한다. `CancelHitStop()` 또는 만료 처리에서 기존 애니메이션 정지 상태와 Movement Tick 활성 상태를 복원한다.

히트스톱은 월드 배율과 플레이어 `CustomTimeDilation`을 변경하지 않는다. 따라서 Player Clock과 이를 사용하는 실드 회복·대쉬 충전은 계속 진행한다.

## 현재 적용 현황

| 대상 | 시간 기준과 갱신 방식 |
|---|---|
| 잔상 생성·윈도우 지속시간 | `SpawnTiming.Basis` 선택, 컴포넌트 Tick에서 확인 |
| 잔상 수명·페이드·소멸 연출 | `LifetimeTiming.Basis` 선택, 생성 간격과 독립 설정 |
| 실드 일반 재생 대기 | 고정 Player, 다음 실행 시각 비교 |
| 실드 주기 재생 | 고정 Player, 기존 간격·회복량 유지 |
| 실드 파괴 후 복구 대기 | 고정 Player, 종료 시각 비교 |
| 대쉬 순차 충전 | 고정 Player, 충전 중에만 Core Ticker로 확인 |
| 장비 이벤트 효과 지속시간·쿨타임 | 효과 정의의 `Duration.Basis`·`Cooldown.Basis` 선택 |

실드 3종과 대쉬 충전의 기존 float 설정은 유지하며, 시간 기준을 선택하는 enum 설정은 추가하지 않았다.

실드 대기·회복은 전투 컴포넌트 Tick을 사용한다. 회피 무적과 실드 처리 중 하나라도 남아 있으면 Tick을 유지한다. 실드 처리가 없고 회피 무적도 끝나면 Tick을 끈다. 사망·ASC 해제·실드 초기화 경로에서 예약을 해제한다.

대쉬 충전은 Movement Tick과 독립적이다. 추가 대쉬를 소비해도 진행 중인 첫 충전은 초기화하지 않는다. 누락된 충전 시점이 여러 개면 순차 반영하고, 모두 충전되면 Ticker를 종료한다. EndPlay에서도 Ticker를 제거한다. 대쉬 이동 자체의 지속시간은 이번 전환 대상이 아니다.

잔상은 게임 World에서 공통 시각을 조회한다. EditorPreview에는 서브시스템이 없어 별도 프리뷰 Clock을 사용한다. 일반 잔상 설정의 시간 기준 기본값은 World이며, 대쉬 프로필의 잔상 기본값은 Real이다. 기존 `bUseRealTime=true` 호출은 두 기준을 모두 Real로 덮어쓴다. Legacy float·enum 값은 런타임에서 읽지 않으므로 에셋 이전 시 신규 `SpawnTiming / LifetimeTiming`에 값을 입력해야 한다.

장비 효과 정의(`FTerEquipmentEffectDefinition`)의 `Duration`·`Cooldown`은 `FTerTimeValue`라서 효과마다 기준을 고른다.

- 쿨타임은 GE가 아니라 장비 효과 런타임이 다음 발동 가능 시각을 비교해 처리한다. 따라서 Instant GE를 포함한 모든 이벤트 효과에서 `Cooldown.Basis`를 그대로 쓴다.
- EventDuration의 `Duration.Basis`가 World이면 기존처럼 GAS Duration을 쓴다. Player·Real이면 GE를 Infinite로 적용한 뒤 `StartEffectTimer`로 만료시키고, 같은 효과가 다시 발동하면 `RestartEffectTimer`로 갱신한다.
- EventStack은 GAS 스택 갱신을 쓰므로 World만 허용한다.
- 아이템 효과 행(DataTable)의 초 값은 World로 변환된다.
- 장비 효과 레지스트리에는 일반 GE를 등록한다. `UTerTimedGameplayEffect`는 장비 효과 검증에서 지원하지 않는 컴포넌트로 거부된다.

그 밖의 GAS Duration·Period와 GA 내부 World 타이머는 공통 Clock으로 자동 전환되지 않는다.

## 성능과 검증

공통 Player 누적은 동일 World 시각에 한 번만 수행하며, 소비자별 플레이어 검색·등록 목록은 없다. 기준 플레이어 또는 슬로모션·히트스톱 요청이 있으면 서브시스템 Tick을 유지한다. 따라서 플레이어가 지정된 게임에서는 소비자가 쉬어도 공통 Clock은 계속 갱신된다.

완료 콜백이 필요하면 기준별 타이머를 쓴다. 기존 실드는 대기·회복 중 프레임마다 시각을 비교하고, 대쉬는 충전 중 프레임마다 Ticker에서 시각을 비교한다. 전체 성능 향상이나 기존 대비 무손실은 측정으로 확인해야 한다.

기존 자동화 테스트 항목:

- `Ter.System.Time.Basis`, `Ter.System.Time.Clock`
- `Ter.TimeControl.SharedPlayerClock`, `Ter.TimeControl.PlayerClockSlowMotion`
- `Ter.TimeControl.Timers`, `Ter.TimeControl.TimedGameplayEffect`
- `Ter.VFX.Afterimage.TimeSettings`, `Ter.VFX.Afterimage.PlayerTime`, `Ter.VFX.Afterimage.SplitTiming`

이 목록은 테스트 코드의 존재를 확인한 것이며 실행 통과 기록은 아니다. 실드·대쉬 전환은 다음 PIE 확인이 필요하다.

1. 정상 속도와 슬로모션에서 실드 대기·회복 주기·대쉬 순차 충전을 비교한다.
2. 히트스톱 중에도 실드·대쉬는 진행하고 게임 일시정지 중에는 멈추는지 확인한다.
3. 실드 재피격 시 일반·파괴 대기가 다시 시작되는지 확인한다.
4. 실드 완충·사망·초기화, 대쉬 완충·EndPlay에서 갱신이 종료되는지 확인한다.
5. 회피 무적 종료와 실드 회복이 겹쳐도 어느 쪽도 중단되지 않는지 확인한다.
6. 빙의 해제·리스폰 시 Clock 연속성과 플레이어 부재 구간 정지를 확인한다.

## 관련 코드

- [시간 타입](../../../Source/TerGame/Combat/TerTimeTypes.h)
- [서브시스템 API·Clock](../../../Source/TerGame/Combat/TerTimeControlSubsystem.h)
- [시간 기준 GE](../../../Source/TerGame/AbilitySystem/TerTimedGameplayEffect.h)
- [시간 계산·슬로모션·히트스톱](../../../Source/TerGame/Combat/TerTimeControlSubsystem.cpp)
- [히트스톱 설정](../../../Source/TerGame/Combat/TerTimeControlSettings.h)
- [기준 플레이어 갱신](../../../Source/TerGame/Player/TerPlayerController.cpp)
- [실드 회복](../../../Source/TerGame/Combat/Component/TerPlayerCombatComponent.cpp)
- [대쉬 충전](../../../Source/TerGame/Player/Component/TerCharacterMovementComponent.cpp)
- [잔상](../../../Source/TerGame/VFX/TerPlayerAfterimageComponent.cpp)
- [시간 구조체 Details](../../../Source/TerEditor/System/TerTimeValueDetails.cpp)
