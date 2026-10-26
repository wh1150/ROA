# 태그 기반 사운드 — 팀 적용 가이드

## 변경 목적

게임 코드는 음원 파일·배열·피치·감쇠·동시 재생 제한을 알 필요 없이 사건 태그로 소리를 요청한다. `UTerSoundSubsystem`이 태그를 이미 로드된 `USoundBase`로 해석해 엔진에 전달한다.

카탈로그 DA의 데이터는 **태그 → 사운드 에셋**뿐이다. SoundWave, SoundCue, 재생 가능한 MetaSound Source/Preset을 같은 슬롯에 넣는다. Attenuation·Concurrency·기본 음량·랜덤·피치·루프·SoundClass는 적합한 사운드 에셋에서 작성한다.

일반 단발음의 활성 컴포넌트 배열, 자체 최대 동시 수 검사, 자체 거리 제한/쿨다운, 상시 Tick은 없다. 제어가 필요한 부착음과 음악만 컴포넌트를 사용한다. 태그화는 네트워크 복제를 제공하지 않는다.

## 현재 구현 상태

- 브랜치: `feat/sound/fixrefac` (`develop`의 `d3ef99b8` 기준)
- C++ 구현: 하드 참조 카탈로그·등록/해제·2D/UI/위치/부착 재생·음악 전환·캐릭터 소유 컴포넌트·Experience 로딩 연결.
- 플레이어 호출부(Dash, JustDodge, Guard/PerfectGuard, 피격, 차지, 무기 Swing/Hit)는 리팩토링 전 구현을 유지한다. 태그 전환은 플레이어 담당자가 별도로 진행한다. 아래 플레이어·무기 태그와 호출 예시는 전환 시 참고용이다.
- Notify: 태그와 Attached 모드 추가. 유효한 태그가 있으면 기존 직접 에셋 설정을 읽지 않는다.
- 보스 기본 클래스에 `SoundCatalogComponent`를 제공한다. Crunch 전용 카탈로그는 이 컴포넌트에서 지정하고, UI·BGM·환경음은 기존 Experience 액션에서 지정한다. 플레이어 기본 클래스에는 컴포넌트를 추가하지 않는다.

**카탈로그를 캐릭터 컴포넌트 또는 Experience 중 해당 수명의 소유자에 연결해야 소리가 난다.** C++은 예전 Character.SoundData를 읽어서 자동 변환하거나 미등록 태그의 음원을 추측하지 않는다. 미등록 요청은 음원을 로드하거나 늦게 재생하지 않고 최초 한 번 경고 후 건너뛴다.

## 파일 구성

| 파일 | 역할 |
|---|---|
| `Source/TerGame/Sound/TerSoundCatalog.h/.cpp` | 최소 DA, 데이터 검증 |
| `Source/TerGame/Public/Sound/TerSoundCatalogComponent.h`, `Private/Sound/TerSoundCatalogComponent.cpp` | 캐릭터별 카탈로그 지정과 BeginPlay/EndPlay 등록·해제 |
| `Source/TerGame/Sound/TerSoundTags.h/.cpp` | 게임플레이 기본 사건 태그 |
| `Source/TerGame/Sound/TerSoundSubsystem.h/.cpp` | 등록·조회·재생·음악 수명 |
| `Source/TerGame/GameModes/TerGameFeatureAction_PreloadSounds.h/.cpp` | Experience 준비 장벽 안에서 음원 로드·등록·해제 |
| `Source/TerGame/Sound/TerAnimNotify_Sound.h/.cpp` | 애니메이션의 태그 재생 요청 |
| `Source/TerGame/Combat/Component/TerAttackSoundComponent.h/.cpp` | 기존 무기 음원 배열·순환 재생 유지, 담당자 전환 대상 |
| `Source/TerGame/Private/Tests/TerSoundSubsystemTests.cpp` | 등록 원자성·스코프·GC 수명 테스트 |

## 에디터에서 적용하기

Crunch 실험 음원에는 WaveformEditor의 트림·페이드 편집 데이터가 저장되어 있다. **WaveformEditor 활성화는 사용자가 직접 적용한다.** 현재 브랜치의 `.uproject`는 develop 설정을 유지하며, 플러그인이 꺼져 있으면 해당 음원의 `WaveformTransformations` import 경고가 발생한다. 이 상태에서 음원을 재저장하지 말고 플러그인을 먼저 활성화한다.

1. 새 네이티브 클래스가 추가되었으므로 에디터를 종료하고 `TerGameEditor Win64 Development`를 빌드한 뒤 다시 연다. Live Coding만으로 새 클래스 등록을 확인하지 않는다.
2. Content Browser에서 **Data Asset → TerSoundCatalog**를 생성한다. 예: `/Game/Ter/Audio/Data/DA_Sound_Player`. 이 경로는 팀이 선택하는 예시이며 코드에 하드코딩되어 있지 않다.
3. `Sounds` 맵에 아래 기본 태그와 원하는 에셋을 배정한다. 태그가 다른 카탈로그에 중복되지 않게 한다.
4. 캐릭터 전용 소리는 캐릭터 BP에서 **SoundCatalogComponent → Sound → Catalog**에 DA를 지정한다. `BeginPlay`에 등록하고 `EndPlay`에 해제하므로 해당 카탈로그를 Experience에도 넣을 필요가 없다. 다른 Actor도 같은 컴포넌트를 추가해서 사용할 수 있다.
5. UI·BGM·환경음은 해당 Experience 또는 ActionSet의 `Actions`에 **Preload Sound Catalogs**를 추가하고 `Catalogs`에 DA를 지정한다. 빈 액션은 유효하지 않다. 캐릭터용을 옮긴 뒤 빈 액션이 남으면 그 액션을 제거한다.
6. 변경한 BP/DA/Experience를 저장하고 검증한다. Experience 경로는 `SOUND PRELOAD: ... catalogs ready ...` 로그를 출력한다. 캐릭터 컴포넌트는 별도 로드 없이 등록하므로 이 로그가 없는 것이 정상이다.

카탈로그와 음원은 모두 하드 참조다. 캐릭터는 클래스/패키지를 준비할 때, Experience는 해당 Experience 에셋을 준비할 때 의존성을 함께 로드한다. 액션은 기존 비동기 준비·등록 경로를 유지하며 이미 로드된 참조도 처리한다. 별도 Primary Asset 스캔 규칙이나 태그 루트→카탈로그 설정표는 필요 없다.

하드 참조가 반드시 매 스폰마다 동기 로드한다는 뜻은 아니다. 클래스 자체를 비동기로 미리 로드하면 의존성도 그 준비 과정에 포함된다. 반대로 처음 보는 캐릭터 클래스를 전투 중 동기로 로드하면 지연이 생길 수 있다. 카탈로그에 연결하는 Game Feature 음원은 소유자 패키지를 로드할 때 이미 마운트되어 있어야 한다.

기존 soft `Sounds` 맵은 엔진의 속성 변환으로 hard 참조로 읽힌다. 기존 카탈로그를 에디터에서 열어 값이 유지되는지 확인하고 **재저장한 뒤** PIE/패키징한다. 변환하지 않은 예전 패키지를 비동기로 처음 읽는 것에 의존하지 않는다.

### C++ 기본 태그

| 상수 (`TerSoundTags::`) | 실제 태그 |
|---|---|
| `Player_Dash` | `Ter.Sound.Player.Dash` |
| `Player_JustDodge` | `Ter.Sound.Player.JustDodge` |
| `Player_GuardHit` | `Ter.Sound.Player.GuardHit` |
| `Player_PerfectGuard` | `Ter.Sound.Player.PerfectGuard` |
| `Player_GuardBreak` | `Ter.Sound.Player.GuardBreak` |
| `Player_HitNormal` | `Ter.Sound.Player.HitNormal` |
| `Player_HitLight` | `Ter.Sound.Player.HitLight` |
| `Player_HitMedium` | `Ter.Sound.Player.HitMedium` |
| `Player_HitHeavy` | `Ter.Sound.Player.HitHeavy` |
| `Player_ChargeStart` | `Ter.Sound.Player.ChargeStart` |
| `Player_ChargeEnd` | `Ter.Sound.Player.ChargeEnd` |
| `Weapon_Swing` | `Ter.Sound.Weapon.Swing` |
| `Weapon_Hit` | `Ter.Sound.Weapon.Hit` |

새 태그는 프로젝트 Gameplay Tags 또는 C++ 네이티브 태그로 정의한 뒤 카탈로그에 등록한다. 태그는 정확 일치 조회다. 자식 태그가 없다고 부모 태그의 음원을 대신 재생하지 않는다. 현재 AttackSoundComponent에는 태그 선택 필드가 없으며, 무기별 태그 선택 방식은 담당자가 전환할 때 결정한다.

## 플레이어 담당자 적용 절차

이 절은 **앞으로 적용할 작업 안내**다. 이 브랜치는 `develop`의 `d3ef99b8`에서 새로 시작해 `9392f824`와 `db32b931`의 공용 사운드·보스 변경만 선택해서 가져왔다. 플레이어·캐릭터·무기 호출부는 해당 develop 버전과 동일하며, 플레이어 카탈로그 컴포넌트도 추가하지 않았다. 기존 `SoundData`와 무기 음원 배열을 사용하는 호출은 호환 API로 계속 동작한다. 플레이어 담당자는 최신 develop의 상태 구조체와 전투 로직을 유지한 채 아래 절차를 적용한다.

### 1. 카탈로그 연결부터 준비

1. 플레이어용 `TerSoundCatalog` DA를 만들고 사용할 태그에 기존 음원을 연결한다. 기존 볼륨·피치·랜덤 설정도 필요한 Cue/MetaSound로 옮긴다. 기존 `SoundData`를 자동으로 읽어 변환해 주지는 않는다.
2. 플레이어 BP의 **Add Component → Ter Sound Catalog**로 `UTerSoundCatalogComponent`를 추가하고 `Catalog`를 지정할 수 있다. C++ 기본 서브오브젝트가 필요하면 플레이어 담당자가 직접 추가한다. 현재 `ATerCharacter`에는 이 컴포넌트가 없다.
3. 컴포넌트는 BeginPlay에 등록하고 EndPlay에 해제한다. 재생 요청은 등록 이후에 실행해야 한다. 플레이어 전용 카탈로그를 Experience에도 중복 연결할 필요는 없다.
4. 무기용 카탈로그는 실제 음원 소유 수명에 맞춰 플레이어 또는 무기 Actor에 연결한다. 동일 태그를 서로 다른 카탈로그에서 중복 등록하지 않는다. 무기별 음원이 다르면 무기별 태그를 정의한다.

### 2. 담당 코드에서 호출을 교체

아래는 현재 소스 기준 대상이다. 최신 develop에서 상태 구조체나 변수명이 바뀌었다면 해당 구조를 유지하고 사운드 요청 부분만 수정한다. 이 브랜치의 예전 플레이어 파일을 통째로 가져오지 않는다.

| 대상 파일·기능 | 사용할 태그 (`TerSoundTags::`) | 전환 방법 |
|---|---|---|
| `Player/Abilities/TerGameplayAbility_Dash.cpp` 대시 | `Player_Dash` | 단발 `PlayAtLocation` |
| `Combat/Component/TerPlayerCombatComponent.cpp` 저스트 회피·일반 피격 | `Player_JustDodge`, `Player_HitNormal` | 기존 판정 조건을 유지하고 재생 요청만 교체 |
| 같은 컴포넌트의 가드 붕괴·자세 붕괴 피격 | `Player_GuardBreak`, `Player_HitLight/Medium/Heavy` | 기존 리액션 단계와 하위 단계 선택 동작을 확인해서 매핑 |
| `Player/Combat/Abilities/TerGameplayAbility_Guard.cpp` 가드 | `Player_GuardHit`, `Player_PerfectGuard` | 기존 퍼펙트 가드 판정을 유지하고 요청만 교체 |
| `Player/Combat/Abilities/TerGameplayAbility_Attack.cpp` 차지 | `Player_ChargeStart`, `Player_ChargeEnd` | 시작음은 정지 가능한 컴포넌트를 보관, 완료음은 단발 재생 |
| `Combat/Component/TerAttackSoundComponent.h/.cpp` 무기 | `Weapon_Swing`, `Weapon_Hit` 또는 무기별 태그 | 기존 배열·순환 동작의 이전 방식을 먼저 결정 |

GA의 단발 재생 예시:

```cpp
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"

if (AActor* Avatar = GetAvatarActorFromActorInfo())
{
    if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
    {
        Sound->PlayAtLocation(TerSoundTags::Player_Dash, Avatar->GetActorLocation(), Avatar);
    }
}
```

`SourceActor`에는 실제 발생 주체를 전달한다. 메시에 따라 움직일 소리는 `SpawnAttached(Tag, Mesh)`를 사용한다. 반환된 `UAudioComponent*`를 기존 차지 상태의 약한 참조에 저장하고, 취소·완료·어빌리티 종료 시 기존 정지 경로에서 `Stop()` 및 참조 초기화를 수행한다. 현재 브랜치는 `ChargeSoundComponent`를 사용하지만 develop에서 `ChargeState.SoundComponent`로 바뀌었다면 새 상태 구조를 그대로 사용한다.

### 3. 단순 치환하면 달라지는 동작

- **차지 길이:** 현재 플레이어는 `bMatchChargeDuration`일 때 음원 길이 / 차지 시간으로 Pitch를 계산한다. 태그 재생 API에는 볼륨·피치·시작 파라미터 인자가 없으므로 단순 치환하면 이 동작을 잃는다. 음원 고정 길이로 충분한지, MetaSound 파라미터나 반환 컴포넌트 제어가 필요한지 담당자가 먼저 결정한다. 초기 파라미터를 넣고 재생하는 API는 현재 없다.
- **위치:** 기존 차지 시작음은 `SpawnSFXAtLocation`으로 시작 위치에 고정된다. `SpawnAttached`로 바꾸면 캐릭터를 따라간다. 의도한 동작인지 확인한다.
- **변형 재생:** 기존 무기는 3개 슬롯 순환, 피격음은 직전 음원 제외를 사용한다. Cue의 단순 랜덤으로 바꾸면 동일하지 않다. 순서·중복 방지·리액션 하위 단계 선택을 보존할 방법을 결정하고 확인한다.
- **기존 데이터:** 볼륨·랜덤 피치·Attenuation·Concurrency는 태그 이름만 바꾼다고 이전되지 않는다. 연결한 사운드 에셋에서 확인한다. 모든 호출과 BP 참조 이전이 끝나기 전에는 `SoundData`, 음원 배열, 호환 API를 제거하지 않는다.

### 4. 전환 후 확인

플레이어 생성 후 첫 재생, 대시·회피·가드·피격 단계별 소리, 무기 교체, 차지 취소·완료·어빌리티 종료 시 시작음 정지, 이동 시 부착 위치, 재스폰 후 재등록을 PIE에서 확인한다. 미등록 태그 경고와 패키징 시 음원 포함 여부도 확인한다. C++ 변경 후에는 에디터 종료 → 전체 빌드 → 재실행으로 검증한다.

## 호출 방법

```cpp
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"

if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
{
    Sound->PlayAtLocation(TerSoundTags::Player_Dash, GetActorLocation(), this);
}
```

위 예시는 Actor 메서드 기준이다. 컴포넌트라면 `GetOwner()`의 위치/포인터를 전달한다. `SourceActor`는 엔진의 소유자별 Concurrency에 쓰이므로 발생 주체를 정확히 넘긴다. 다른 월드의 Actor/Component를 전달한 요청은 거부한다.

| API | 사용 목적 |
|---|---|
| `Play2D(Tag)` | 위치 없는 게임 소리. 게임 일시정지에 따름 |
| `PlayUI(Tag)` | 위치 없는 UI 소리. 일시정지 메뉴에서도 재생 |
| `PlayAtLocation(Tag, Location, SourceActor)` | 위치가 고정된 일회성 소리. 컴포넌트 반환·전수 추적 없음 |
| `SpawnAttached(Tag, Component, SocketName)` | 이동 대상을 따라가는 소리. 제어 가능한 `UAudioComponent*` 반환 |
| `PlayMusic(Tag, FadeDuration)` | 같은 음원은 재시작하지 않고 다른 음원과 교차 전환 |
| `StopMusic(FadeDuration)` | 현재 음악을 페이드아웃/정지 |

제어음은 반환된 컴포넌트를 `TWeakObjectPtr<UAudioComponent>`로 보관하고 취소·완료 시 `Stop()`한다. 자동 파괴되므로 이후 접근 전에 유효성을 확인한다. 부착 대상 Owner가 파괴되면 함께 정지한다. 게임플레이 복제를 이미 처리하는 RPC/GameplayCue 등의 각 클라이언트에서 로컬 재생을 요청한다.

## 사운드 에셋 작성 기준

- 감쇠/공간화: 사운드의 Attenuation 설정에서 작성한다. DA override는 없다.
- 동시 수/재요청 간격: Concurrency에서 작성한다. 같은 Concurrency 그룹을 공유하는 여러 태그가 제한도 공유할 수 있다. 태그별 제한과 자동으로 동일하지는 않다.
- 소유자별 Concurrency: `Limit To Owner`와 실제 SourceActor를 함께 사용한다.
- 랜덤 소리·랜덤 피치·레이어링: 태그 경로에서는 필요한 Cue/MetaSound에서 작성한다. 플레이어·무기의 기존 순환·중복 방지 동작은 담당자 전환 전까지 그대로 유지한다.
- 차지: 플레이어의 기존 위치 고정 재생과 차지 시간에 맞춘 피치 계산은 유지한다. 태그로 전환할 때 부착 여부·길이·음높이·파라미터 설계를 담당자가 결정한다. 초기 MetaSound 파라미터 전달 API는 이번 범위에 없다.
- 사용자 분류: Music/Effects/Dialogue에 맞는 기존 SoundClass를 배정한다. 태그 이름은 SoundClass를 자동 변경하지 않는다.
- UI pause 동작: SoundClass만으로 PlayUI와 Play2D의 실행 의미가 같아지는 것은 아니다. 호출 API를 목적에 맞게 고른다.

## 음악과 볼륨

음악은 현재 곡과 전환 중 이전 곡을 최대 한 개씩 보관한다. 빠른 교체 시 더 오래된 전환 곡은 정지한다. 생성 컴포넌트는 AutoDestroy를 사용하며 종료 때는 Subsystem도 정리한다.

미등록/미로딩 태그 또는 새 컴포넌트 생성 실패는 현재 곡을 유지한다. **컴포넌트 생성 성공 뒤 오디오 스레드가 거부하는 경우까지 성공을 보장하지 않는다.** 음악의 Concurrency는 교차 전환 동안 적어도 두 곡이 겹칠 수 있도록 작성한다. MaxCount=1/PreventNew 같은 설정은 교차 전환을 막을 수 있다.

음악은 월드 전환을 유지하도록 생성하지만, 카탈로그의 마지막 등록 스코프가 해제되면 해당 태그의 음악도 정지한다. 다음 Experience까지 음악을 유지하려면 그 카탈로그의 등록 스코프가 실제로 겹치거나 별도 유지 소유자가 있어야 한다.

사용자 Master/Music/Effects/Dialogue 값은 기존 `TerGameUserSettings`에서 저장·적용한다. 기존 Subsystem 볼륨 노드는 이 설정에 위임하며 소리에 같은 사용자 배율을 다시 곱하지 않는다. 저장은 기존 옵션 화면의 저장 흐름을 사용한다.

`SetBGMDuckMultiplier`는 사용자 설정과 별개인 일시 효과다. 0 요청은 음악의 재생 위치를 잃지 않기 위해 엔진에서 정지로 취급되지 않는 0.001 페이드 수준을 사용한다. 완전 정지는 StopMusic으로 요청한다.

## 등록·로딩의 소유권

- 컴포넌트와 액션은 해당 GameInstance의 Subsystem에 등록한다. 컴포넌트에는 Tick·별도 비동기 요청·재생 시 로더가 없다. Dedicated Server에서는 등록을 건너뛴다. 하드 참조 음원은 클래스/패키지 의존성이므로 서버가 해당 클래스를 로드할 때도 포함될 수 있다.
- 카탈로그 전체가 유효하고 모든 Sound가 준비되어야 등록된다. 하나라도 실패하면 해당 카탈로그는 일부만 공개되지 않는다.
- 다른 카탈로그의 동일 태그는 오류다. 같은 카탈로그 객체를 여러 소유자가 등록하는 것은 참조 횟수로 관리한다.
- 수동 통합 시 `RegisterCatalog()`가 true를 반환한 횟수만큼 `UnregisterCatalog()`를 호출한다. false인 등록에는 해제 책임이 생기지 않는다.
- 등록 맵과 카탈로그가 Sound를 강하게 보유한다. 마지막 스코프 해제 때 매핑을 제거하고 액션은 자신이 가진 핸들을 해제한다. Actor 클래스/CDO·카탈로그·재생 컴포넌트 등이 여전히 참조하면 음원은 남는다. 캐릭터 파괴가 즉시 음원 메모리 해제를 보장하지는 않는다.
- 비동기 취소·액션 해제 후 이전 완료 콜백은 재등록하지 않는다. 로드/등록 실패는 오류를 기록하고 Experience 준비 완료를 보류한다. 기존 로딩 장벽에는 실패 UI 반환 계약이 없으므로 잘못된 액션은 로딩 화면에서 막힌다. 출시 전 데이터 검증으로 먼저 확인한다.

## 기존 에셋 이전 범위

- 기존 Blueprint의 raw Sound 재생 노드는 `Sound|Legacy`로 남기고 deprecated 표시했다. 신규 작성에는 태그 API를 사용한다.
- 기존 Notify는 SoundTag가 비어 있으면 기존 Sound/Volume/Pitch/Attenuation/Concurrency 값을 사용한다. 유효한 SoundTag가 있으면 전부 무시한다. Attached는 태그 경로에서만 사용한다.
- Notify의 LocationOffset은 위치 고정 모드에서 사용하고, Attached 모드는 소켓 원점에 붙는다. 기존 RotationOffset은 레거시 경로에만 남는다.
- 플레이어는 Character.SoundData와 기존 DataAsset 타입을 계속 사용한다. 플레이어 담당자의 전환 전에는 기존 SoundData 할당을 비우지 않는다.
- AttackSoundComponent는 기존 SwingSounds/HitSounds 배열과 순환 재생을 유지한다. 무기 사운드의 태그 전환도 플레이어 담당자가 별도로 진행한다.
- 대사 라인별 음성 로딩·취소·언어 데이터는 이번에 변경하지 않았다. 별도의 대사 태그 사전을 중복 생성하지 않는다.

실제 BP/애니메이션 참조 조사와 에셋 저장은 아직 남아 있다. 모든 참조 이전과 패키지 검증 후에만 레거시 API/필드/타입을 제거한다.

## 검증과 재현

검증 결과는 아래 명령을 실제 실행한 뒤 마지막 절에 기록한다. 자동화 테스트는 소리 출력 없이 등록 계약을 검사하며 실제 청취 검증을 대체하지 않는다.

```powershell
& 'C:\UE_5.8\Engine\Build\BatchFiles\Build.bat' TerGameEditor Win64 Development '-Project=C:\Users\User-Pc\Documents\Unreal Projects\Ter\TerGame.uproject' -WaitMutex -NoHotReloadFromIDE

& 'C:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'C:\Users\User-Pc\Documents\Unreal Projects\Ter\TerGame.uproject' '-ExecCmds=Automation RunTests Ter.Sound' '-TestExit=Automation Test Queue Empty' '-DisablePlugins=NarshaMCP,UE_MCP_Bridge' -unattended -nopause -nullrhi -nosplash -NoSound '-log=TerSoundTests.log'
```

테스트: `Ter.Sound.Catalog.ExactTagsAndBalancedScopes`, `AtomicRegistration`, `LoadedSoundLifetime`.

에셋 연결 후 확인할 항목: 모든 기본 태그 재생, 캐릭터 생성/파괴와 공유 등록 해제, 위치/부착 이동, Owner Concurrency, 옵션 즉시 반영, 차지 취소, 음악 전환/일시정지/덕킹/연속 전환, Experience 이동과 로딩 취소, 패키지 cook에서 음원 의존성 포함 여부.

## feat/sound/fixrefac 재구성 결과

2026-10-26, UE 5.8.3에서 develop `d3ef99b8`을 기준으로 재구성했다. 기존 `feat/sound/refac` 브랜치와 커밋은 보존했다.

- 공용 사운드·카탈로그·Notify·Experience 액션·보스 컴포넌트와 Crunch 음원/내려찍기 Notify만 선택해서 가져왔다. 기존 머지 결과나 플레이어 파일 전체를 가져오지 않았다.
- `Source/TerGame/Player`, `Character`, `Combat`, `Config`, Experience 에셋, `.uproject`는 기준 develop과 동일함을 확인했다. 플레이어 상태 구조체와 최신 전투 로직은 보존한다.
- Crunch BP는 develop 버전을 유지하고 `SoundCatalogComponent.Catalog`만 연결했다. 수정 전 백업은 `Saved/SoundFixRefacBackup/BP_BossCrunch.develop.uasset`에 있다.
- 전체 빌드: **Succeeded**, 종료 코드 0. UHT·게임 모듈·에디터·MCP 플러그인 컴파일과 링크를 통과했다. 이전 로그의 MCP 소스 누락 오류는 재현되지 않았다.
- 자동화: **Ter.Sound 3/3 Success**, 종료 코드 0. 로그는 `Saved/Logs/TerSoundFixRefacTests.log`.
- 별도 프로세스 재조회: Crunch 카탈로그의 저장된 할당, Impact 태그 → SC 연결, 점프 몽타주의 해당 태그 Notify, 공유 Boss CDO의 미할당, 플레이어 컴포넌트 미추가를 확인했다. 결과는 `Saved/CrunchSoundFixRefacVerification.json`, 로그는 `Saved/Logs/CrunchSoundFixRefacVerify.log`.
- `git diff --check` 통과. 실제 음원 청취와 패키징은 이번 재구성에서 실행하지 않았다.
- **남은 사용자 작업:** WaveformEditor 활성화. 현재 설정은 변경하지 않았다. 음원의 트림·페이드 import 경고는 활성화 후 재확인한다.
- 사운드 범위 밖의 기존 UI 머티리얼 경로 누락, ParagonCrunch 샘플 입력 경고와 플러그인 API 경고는 수정하지 않았다.

## 이전 브랜치의 검증 기록

2026-10-23, UE 5.8.3에서 실행했다.

- `TerGameEditor Win64 Development` 전체 빌드: **Succeeded**, 종료 코드 0. 새 UCLASS의 UHT와 변경된 C++ 컴파일·링크를 통과했다.
- `Ter.Sound` 헤드리스 자동화: **3/3 Success**, 종료 코드 0. 등록 원자성·정확 태그·공유 스코프 균형·GC 수명을 확인했다.
- `git diff --check`: 통과. 새 재생 코어에 동기 로드·상시 Tick·자체 최대 수 순회가 없는 것을 소스 검색으로 확인했다.
- 테스트 로그: `Saved/Logs/TerSoundTests.log` (Git 제외). 테스트 실행 시 NarshaMCP와 UE_MCP_Bridge를 실행 인자로 비활성화했다. MCP API는 호출하지 않았다.
- 액션의 실제 Experience 전환·취소 경합, 음원 청취·Owner Concurrency·UI pause·음악 교차 전환·패키지 cook은 아직 실행하지 않았다. 해당 코드는 컴파일과 정적 리뷰까지 검증했다.

별도 발견한 기존 문제는 수정하지 않았다. 빌드에는 NarshaMCP 의존성 선언 경고, TerPlayerController의 ProjectedPosition 초기화 경고, TerArmorGaugeTest의 이름 가림 경고가 있었다. 테스트 시작에는 TerInventoryPlayerWidget/TerTargetInfoWidget의 기존 UI 머티리얼 경로 누락 로그가 있었다. 새 사운드 테스트 결과는 모두 성공했다.

성능 수치는 측정하지 않았으며 최적화 효과를 ms로 주장하지 않는다.
