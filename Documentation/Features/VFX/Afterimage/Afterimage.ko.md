# 플레이어 잔상 시스템 사용 안내

기준일: 2026-11-10

플레이어의 현재 포즈를 복사해 잔상을 남긴다. 잔상은 두 종류다.

- **Mesh**: 포즈를 복사한 메시에 잔상 머티리얼을 입힌다.
- **Niagara**: 포즈를 복사한 메시 표면에서 파티클을 뿌린다.

잔상은 애니메이션 노티파이 구간, 또는 코드 요청으로 재생한다.

## 1. 구성 요소

| 구성 요소 | 위치 | 역할 |
| --- | --- | --- |
| `UTerPlayerAfterimageComponent` | `Source/TerGame/VFX/TerPlayerAfterimageComponent.*` | 잔상 생성·풀 관리. 캐릭터 BP의 `AfterimageComponent` |
| `Ter Player Afterimage` 노티파이 | `Source/TerGame/Player/Combat/Combo/Notify/State/TerAnimNotifyState_Afterimage.*` | 몽타주 구간 동안 잔상 생성 |
| `UTerAfterimageSamplingData` | `Source/TerGame/VFX/TerAfterimageSamplingData.*` | Niagara 본체 잔상용 표면 샘플 사전 베이크 |

## 2. 에셋 위치

| 에셋 | 경로 |
| --- | --- |
| 메시 잔상 머티리얼 (기본) | `/Game/Ter/Player/VFX/AfterImage/M_AfterImage_DitherFresnel`, `MI_AfterImage_DitherFresnel_Inst` |
| 기타 메시 잔상 머티리얼 | 같은 폴더의 `M_AfterImage_Fresnel`, `_Fresnel_Upper`, `_Lerp` |
| Niagara 잔상 (본체) | `/Game/Ter/Player/VFX/AfterImage/NiagaraTest/SurfaceSampling/NS_PoseParticles_BakedBody` |
| Niagara 잔상 (추가 부위 / 무기) | `/Game/Ter/Player/VFX/AfterImage/NiagaraTest/NS_PoseParticles_AdditionalSkeletal`, `NS_PoseParticles_WeaponStatic` |
| Niagara 파티클 머티리얼 | `/Game/Ter/Player/VFX/AfterImage/NiagaraTest/Materials/M_AfterImage_Particle` |
| 본체 표면 샘플 데이터 | `/Game/Ter/Player/VFX/AfterImage/NiagaraTest/SurfaceSampling/DA_SKComplete_SurfaceSamples` |
| 컴포넌트 설정 | `/Game/Ter/Player/BP_PlayerCharacter_SchoolGirl` → `AfterimageComponent` |

## 3. 컴포넌트 설정

캐릭터 BP의 `AfterimageComponent`에서 설정한다.

| 항목 | 설명 |
| --- | --- |
| `Afterimage Mesh` | 본체 잔상에 쓸 스켈레탈 메시. 현재 `SK_Complete` |
| `Default Preset` | 캐릭터 기본 잔상 설정(`UTerAfterimagePreset`). 4장의 우선순위 참고 |
| `Additional Skeletal Meshes` | 머리카락·옷 등 본체에 없는 부위 컴포넌트를 고른다. `SK_Complete`에 이미 있는 부위는 넣지 않는다 |
| `Include Weapons` | 손에 든 무기도 잔상에 포함한다. 수납·이동 중 무기는 제외된다 |
| `Afterimage Material` | 메시 잔상 기본 머티리얼. 모든 부위에 같이 적용된다 |
| `Afterimage Niagara System` | Niagara 본체 잔상 시스템 |
| `Additional Skeletal Niagara System` / `Weapon Static Niagara System` | 추가 부위 / 무기용 Niagara |
| `Body Sampling Data` | Niagara 본체용 표면 샘플. `Afterimage Mesh`와 LOD 0이 일치해야 한다 |
| `Scatter Duration` / `Scatter Strength` | Niagara: 포즈 유지 후 흩어지는 시간과 속도 |
| `Fade Start / End Height` | Niagara: 발(0)~머리(1) 기준으로 아래쪽 입자 밀도를 줄인다 |
| `Pool Size` | 동시에 보일 수 있는 잔상 수. 아래 7장 참고 |

**코드·BP 호출**

- `PlayAfterimages(Duration, SpawnInterval, Lifetime, bUseRealTime, Type)`: 정해진 시간 동안 재생.
- `PlayAfterimagesWithSettings(Duration, bUseRealTime, Settings)`: 프리셋 설정 전체로 재생. 저스트 회피가 이것을 쓴다(실시간 모드). 설정은 이동 프로필(`UTerCharacterMovementProfile`)의 `Dash|Afterimage`이다.
- `CaptureCurrentAfterimage(Requester, Settings)`: 현재 평가된 포즈와 보이는 Action 무기를 한 번 캡처한다. 퍼가 모션 교체 직전에 사용하며 수명은 실제 시간 기준이다. 풀이 가득 차면 false를 반환하고 기존 요청과 잔상은 유지한다.
- `StopAfterimages()`: 위 요청만 멈춘다. 이미 생긴 잔상은 수명대로 사라진다.
- `BeginAfterimageWindow` / `EndAfterimageWindow`: 요청자별 구간. 노티파이가 내부적으로 쓴다.
- `RefreshAfterimageSources()`: 재생 도중 추가 부위 컴포넌트 자체를 교체했을 때 호출한다.

## 4. 잔상 설정과 프리셋

잔상의 모양은 같은 항목(`FTerAfterimageSettings`)으로 설정한다. 노티파이와 이동 프로필(대쉬·저스트 회피) 모두 **`Preset`(`UTerAfterimagePreset` 데이터 에셋)을 지정하면 프리셋 값을 쓰고, 비우면 그 자리에 직접 넣은 값을 쓴다.** 프리셋을 지정하면 직접 입력 칸은 비활성화된다.

| 항목 | 설명 |
| --- | --- |
| `Type` | `Mesh` 또는 `Niagara` |
| `Spawn Interval` | 생성 간격(초). 작을수록 촘촘하다 |
| `Lifetime` | 잔상 하나의 수명(초) |
| `Material Override` | Mesh 전용. 비우면 컴포넌트의 `Afterimage Material` |
| `Niagara Override` | Niagara 전용. 비우면 컴포넌트의 본체 Niagara. 추가 부위·무기는 컴포넌트 설정을 그대로 쓴다 |
| `Dissolve Niagara` | Mesh 전용. 각 잔상의 본체가 이 Niagara로 흩어지며 사라진다(유지 시간 0, Scatter 설정 공유). 비우면 재생하지 않는다. 예: `NS_PoseParticles_BakedBody_Dissolve` |
| `Dissolve Start Time` | 잔상 생성 후 Dissolve Niagara가 시작되는 시간(초). `Lifetime`보다 크면 `Lifetime`에 시작한다. 메시는 수명까지 계속 페이드된다 |

**값을 고르는 순서**

1. 요청 쪽 `Preset` (노티파이, 이동 프로필, 플레이어 디버그)
2. 요청 쪽 직접 입력 값 (노티파이, 이동 프로필)
3. 요청에 설정이 없으면(예: 프리셋 없는 디버그) 잔상 컴포넌트의 `Default Preset`
4. `Material Override`, `Niagara Override`, `Dissolve Niagara`가 비어 있으면 `Default Preset`의 같은 항목으로 채운다. 거기도 비어 있으면 컴포넌트의 `Afterimage Material` / `Afterimage Niagara System`을 쓰고, Dissolve는 재생하지 않는다.

- `Default Preset`에 `Dissolve Niagara`를 넣으면 자기 Dissolve가 없는 모든 Mesh 요청에 적용된다. 특정 요청만 쓰려면 `Default Preset`은 비워 두고 그 요청에만 넣는다.
- 언제·얼마나 재생할지는 요청 쪽에 남는다: 노티파이 구간 길이, 이동 프로필의 `Just Dodge Afterimage Duration`.
- Dissolve Niagara는 시작 직후(2프레임) 잔상 슬롯에서 분리되어 혼자 끝까지 재생된다. 슬롯은 메시 수명만 기준으로 반납되므로 `Pool Size`는 메시 기준(수명 ÷ 간격 + 1)으로 잡는다.
  - 조건: Dissolve Niagara는 생성 순간에만 포즈 메시를 샘플링해야 한다. 업데이트 단계에서 메시를 읽으면 분리 후 모양이 깨진다.

## 5. 노티파이 (`Ter Player Afterimage`)

몽타주에 NotifyState로 넣으면 그 구간 동안 잔상이 생긴다. 애니메이션 에디터에서도 미리보기가 된다. 설정 항목은 4장과 같다.

- 구간이 겹치면 가장 최근에 시작한 구간 하나만 잔상을 만든다.
- 동시에 보이는 수는 대략 `Lifetime ÷ Spawn Interval`이다. Niagara는 `Scatter Duration`이 더해진다.

## 6. 머티리얼 조건

### 메시 잔상 머티리얼

새 잔상 머티리얼을 만들 때는 아래를 지킨다.

- **Blend Mode**: Masked. 기본 머티리얼은 디더로 투명도를 표현한다.
- **Usage**: `Used with Skeletal Mesh`, **`Used with Clothing`**.
- **CPD(Custom Primitive Data) 규칙**: 코드가 잔상마다 아래 값을 넣는다.

| CPD 인덱스 | 값 |
| --- | --- |
| 0 | 생성 시각 (게임 시간, 초) |
| 1 | 수명 (초) |
| 2~4 | 발 위치 (월드) |
| 6~8 | 발→머리 투영 축 |

- **수명이 지나면 완전히 클립되어야 한다**: `Time - CPD0`가 `CPD1`보다 크면 투명해야 한다. 성능을 위해 잔상 구간 동안 메시를 숨기지 않고, 수명이 끝난 잔상은 CPD0을 아주 과거 값으로 바꿔 머티리얼이 숨기게 한다.

### Cloth(클로스)가 있는 부위

머리카락(`SK_Hair_Long`), 치마, 상의처럼 클로스 에셋이 붙은 메시는 클로스 전용 렌더 경로로 그려진다. 잔상 머티리얼에 **`Used with Clothing`**이 꺼져 있으면 그 부위만 기본 머티리얼(회색)로 보인다.

- 잔상은 본 포즈만 복사한다. 클로스 시뮬레이션, 머티리얼 WPO, 모프 타깃은 복사하지 않는다.

### Niagara 파티클 머티리얼

- 저스트 회피 월드 스캔에서 원래 색을 유지하려면 `M_AfterImage_Particle`의 **`Allow Custom Depth Writes`**를 켠다. 반투명이라 이 옵션이 꺼져 있으면 스텐실이 써지지 않는다.

## 7. 성능 설정

- **Pool Size**: 동시에 필요한 잔상 수 + 1로 잡는다. 예: 최대 6개면 7.
  - Mesh·Niagara 모두 슬롯이 전부 사용 중이면 새 잔상 생성을 건너뛴다. 기존 잔상을 강제로 교체하거나 재생 중 풀을 늘리지 않는다. 연속 생성 요청은 다음 생성 간격에 다시 시도하고, 퍼가의 단발 잔상은 해당 요청만 생략한다.
- **Niagara Pool Prime Size**: 각 Niagara 시스템 속성에서 `Pool Size`와 같은 값으로 설정하면 첫 생성 때 프레임이 튀지 않는다.
  - 추가 부위·무기용은 `Pool Size × 부위 수`로 잡는다.
  - `Max Pool Size`보다 크면 무시된다.
- **미리 생성**: 추가 부위 메시는 풀 초기화 때, 무기 메시는 장착·뽑기·수납 때 미리 만든다.
  - 비동기 로드 전에 장착된 무기는 첫 뽑기 때 준비된다.

## 8. 다른 연출과의 관계

- C++ 단발 캡처 API `CaptureCurrentAfterimage`와 `CaptureMontageAfterimage`는 선택적인 월드 좌표 `WorldOffset`을 받는다. 몸·추가 부위·무기 및 페이드·소멸 기준점에 함께 적용하며 기본값은 0이다. 가드는 DA_Guard의 로컬 원 중심 Offset과 수평 반경으로 이 값을 계산한다.

- **저스트 회피 월드 스캔**: 잔상은 캡처 시점의 원본 메시 Custom Depth/Stencil 설정을 복사한다. 그래서 플레이어와 같이 월드 스캔 색에서 자동으로 제외된다.
- **`M_PP_JustDodge`**: 이 머티리얼의 화면 전체 채도 감소는 잔상에도 적용된다. 제외하려면 머티리얼에 스텐실 마스크가 필요하다.

## 9. 확인 방법

- PIE에서 플레이어 디버그 컴포넌트(`BPC_PlayerDebug`, `UTerPlayerDebugComponent`) → `Debug|Afterimage` → `Always On`을 켠다. `Preset`에 프리셋을 넣으면 그 설정으로, 비우면 기본값(Mesh, 0.05초, 0.3초)으로 계속 생성한다. 노티파이·저스트 회피 잔상이 나오는 동안은 그쪽이 우선한다.
- 콘솔에서 `slomo 0.1`로 느리게 보면 개수, 끊김, 남은 잔상을 확인하기 쉽다.
- 몽타주에서 노티파이 구간을 재생하면 애니메이션 에디터에서도 확인된다.
