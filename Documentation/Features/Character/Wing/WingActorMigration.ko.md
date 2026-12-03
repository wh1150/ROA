# 날개 Actor 전환

기준일: 2026-12-01 · 브랜치: `develop`

상태: 최소 전환 소스 반영, 빌드·PIE 검증 대기. 사용자가 문서화 이후 구현 진행을 승인했다. 아래 검증표는 사용자 빌드 이후 확인할 항목이며, 동작 검증 완료를 의미하지 않는다.

후속 상태 제어는 [뮤리엘 날개 상태 제어](WingStateControl.ko.md)를 따른다. 아래는 Actor 전환 범위와 구조이며, 이후 추가한 자동 상태 판단·외부 요청 인터페이스는 별도 문서에 정리했다.

## 1. 목적과 범위

날개 메시의 소유 주체를 캐릭터에서 별도 Actor로 바꾼다. 기존 장착 시스템과 애니메이션을 유지하면서, 날개만 독립 객체로 관리할 수 있는 최소 단계를 만든다.

- 대상: `/Game/Ter/Ellie/Wing`의 기본형·메카닉·뮤리엘 날개.
- 날개 Actor는 `USkeletalMeshComponent`를 소유한다.
- `UTerBodyPartComponent`가 날개 Actor의 생성·부착·교체·제거를 관리한다.
- `EllieWingMount`와 무기 표현 컴포넌트는 캐릭터에 유지한다.
- 펼침 조건, 애니메이션 타이밍, 검 위치, VFX 연출은 의도적으로 변경하지 않는다.
- 꼬리 등 다른 파츠의 Actor 전환과 공통 파츠 Actor 계층은 포함하지 않는다. 뮤리엘의 후속 상태 제어는 별도 문서에서 다룬다.

## 2. 확인한 현재 구조

| 대상 | 현재 역할 |
|---|---|
| `BP_PlayerCharacter_Ellie.EllieWingMount` | `UTerWingMountComponent`. `Back` 슬롯의 메시를 찾아 검 거치 앵커 생성 |
| `UTerBodyPartComponent` | 정의와 메시·AnimClass를 비동기로 로드하고 캐릭터 소유 메시 컴포넌트 생성·제거 |
| `UTerBodyPartDefinition` | 메시, AnimClass, 부착 뼈, 날개별 `WingSeats` 보관 |
| `UTerWingAnimInstance` | 기본형의 좌우 무기 인출에 따른 열고 닫기, 차지·해제·대시 몸 클립, 관성 흔들림 |
| `UTerWingMechAnimInstance` | 이동 상태와 회전·옆 이동에 따른 자세. `TerWingAnimInstance.h/.cpp` 안에 선언·구현 |
| `UTerWingMurielAnimInstance` | 이동·공격·차지 자세, Cascade VFX와 트레일, 거치 무기 페이드 |
| `UTerWeaponPresentationComponent` | 무기 인출 상태 제공, 거치 대상 연결, 디졸브 적용 |

세 날개 DA는 모두 `Back` 슬롯과 `spine_03` 부착 뼈를 사용한다. 각각 같은 이름의 `SKM_Ellie_Wing*`, `ABP_Ellie_Wing*`를 참조한다. 세 ABP의 부모는 해당 C++ AnimInstance이며 별도 상태 머신은 없다. 뮤리엘 DA만 `WingSeats`를 지정해 캐릭터의 거치 기본값을 덮어쓴다.

위 에셋 연결과 EllieWingMount 설정은 사전 조사 때 현재 체크아웃에 연결된 에디터에서 읽었다. 이번 문서 작성에서는 관련 C++의 소유자 조회와 장착·제거 경로를 다시 확인했다. 전체 BP 참조 검색이나 PIE 검증은 수행하지 않았다.

## 3. 최소 전환안

### 날개 Actor와 장착 수명

`ATerWingActor`를 추가했다. 기본 컴포넌트 `WingMesh`가 날개 메시를 소유하고, Actor의 `Owner`는 장착 캐릭터로 지정한다. 정의 적용과 부착은 기존 BodyPartComponent에서 수행한다. 별도 공통 파츠 프레임워크는 추가하지 않았다.

Actor Tick은 플레이어의 `CustomTimeDilation`과 Actor 숨김 상태를 따라가며, 뮤리엘 날개는 후속 상태 제어도 수행한다. 엔진의 컴포넌트 틱은 소유 Actor의 시간 배율을 곱하므로 메시 소유자가 바뀐 뒤에도 같은 배율을 받기 위한 처리다. 순서는 몸 메시 → 날개 Actor → 날개 메시이며, 매 프레임 월드 검색이나 에셋 로드는 하지 않는다. 초기값은 생성 직후에도 적용한다. 실제 슬로모션·표시 전환은 PIE 확인이 필요하다.

날개는 기존과 같은 몸 메시와 부착 뼈를 따라간다. 레퍼런스 포즈 역변환, 상대 변환, 몸 메시 이후의 애니메이션 업데이트 순서, 충돌 비활성화와 LOD 설정을 유지한다. 단순히 캐릭터 Actor 루트에 부착해 위치와 자세 기준을 바꾸지 않는다.

`Back`은 범용 장착 포인트이므로 슬롯 이름만으로 날개를 판별하지 않는다. 로드된 `AnimClass`가 `UTerWingAnimInstance`의 하위 클래스일 때만 Actor를 생성한다. 세 날개 ABP 모두 이 조건에 해당한다. 기존 설정만으로 구분할 수 있어 사전 계획의 DA 설정 추가는 생략했다. Definition, DA, ABP의 변경이나 새 BP 생성은 필요하지 않다. 향후 다른 부모의 날개 AnimInstance를 도입한다면 이 판별 기준도 재검토해야 한다.

후속 요청으로 `/Game/Ter/Ellie/Wing/Blueprint/BP_EllieWing`을 생성하고 장착 경로에 연결했다. `UTerBodyPartComponent::WingActorClass`의 기본값은 이 BP이며, 날개 생성 시 해당 클래스를 사용한다. 기본 클래스 참조는 CDO 생성 시 `ConstructorHelpers::FClassFinder`로 설정한다. 이 BP와 뮤리엘 메시·ABP가 로딩 의존성으로 유지되는 대신 장착 중 클래스 동기 로드는 추가하지 않는다. 클래스가 비어 있으면 날개 생성을 생략한다. (2026-12-01 변경: 컴포넌트의 `WingActorClass`와 `ConstructorHelpers` 경로를 지우고, 날개 DA(`UTerBodyPartDefinition::WingActorClass`)가 날개별 자식 BP를 지정한다. 메시·ABP는 그 BP의 WingMesh에 두고 DA의 Mesh·AnimClass는 비운다.) 이후 공통 부모는 `BP_Base_Wing`, 날개별 자식은 `BP_EllieWing_Default`·`BP_EllieWing_Mech`·`BP_EllieWing_Muriel`로 이름을 정리했다.

BP의 `WingMesh` 기본값은 `SKM_Ellie_WingMuriel`과 `ABP_Ellie_WingMuriel_C`로 설정·저장했다. 장착 시에는 기존 DA의 메시·AnimClass를 적용하므로 뮤리엘 장비는 뮤리엘로, 다른 날개 장비는 해당 DA의 외형으로 표시된다. BP 기본값을 바꾸는 것으로 기존 장비 DA나 저장된 장비 선택을 변경하지 않는다.

비동기 로드가 끝났을 때 해당 정의가 여전히 요청된 상태인지 확인하는 기존 조건을 유지한다. 장비 교체, 해제, 캐릭터 EndPlay에서 생성한 날개 Actor를 제거하고 참조도 정리한다. Actor의 Owner 지정만으로 제거가 자동 처리된다고 가정하지 않는다.

### 메시 조회 호환성

기존 `Spawned` 맵에 날개 Actor 내부의 메시를 저장해 `GetPartComponent(Slot)`의 반환 계약을 유지했다. WingMount는 기존 호출로 메시를 얻으며 무기 표현의 앵커 조회 경로도 유지된다. WingMount와 WeaponPresentation 소스는 수정하지 않았다.

날개 Actor의 수명은 BodyPartComponent에서 관리하고, 메시 조회용 참조와 실제 생성 정의가 같은 장착 대상을 가리키게 한다. 날개 메시만 파괴하고 Actor를 남기는 기존 `Unequip` 경로가 생기지 않도록 생성·제거를 함께 변경한다.

### 플레이어 상태 참조

현재 Wing AnimInstance는 메시의 `GetOwner()`를 플레이어로 취급한다. 전환 후 메시 소유자는 날개 Actor가 되므로 이 가정을 제거한다.

Spawn 파라미터의 `Owner`로 장착 캐릭터를 전달하므로 메시·AnimInstance 설정 전에 참조가 준비된다. `UTerWingAnimInstance::GetWingCharacter()`는 메시 소유자가 날개 Actor이면 그 Owner를, 기존 캐릭터 소유 메시이면 기존 소유자를 반환한다. 기본형·메카닉·뮤리엘의 상태 조회를 이 함수로 연결했다.

- 기본형: ASC의 Charge·Dash 태그, WeaponPresentation의 좌우 인출 상태.
- 메카닉: CharacterMovement의 대시·공중·걸음·질주, 캐릭터 속도와 회전.
- 뮤리엘: 위 이동·태그 상태, Combo의 약공·강공 구분, ChargeCombo의 충전 완료, WeaponPresentation의 페이드 적용.

메시의 월드 변환을 사용하는 흔들림·VFX 계산은 날개 메시 기준을 유지한다. 소유자 조회를 무조건 전부 치환하지 않고 각 사용처가 플레이어 상태를 요구하는지 확인한다. 뮤리엘 해제 시 VFX 정리와 무기 표시 복원도 유효한 플레이어 참조가 있는 동안 수행되게 한다.

### 복제와 시간 흐름

현재는 장착 정보 `Parts`를 복제하고 각 클라이언트에서 외형을 생성한다. 전용 서버는 장착 배열만 유지한다. 1차 전환에서도 이 방식을 유지하며 날개 Actor 자체의 복제나 이동 복제를 추가하지 않는다. 복제 Actor와 로컬 생성 Actor가 중복되지 않아야 한다.

Actor 분리 후에도 일시정지·시간 배율·히트스톱의 적용 대상이 같아야 한다. 현재 `TerTimeControlSubsystem::ApplyHitStop`은 `Character->GetMesh()`와 이동 컴포넌트만 멈추며 날개 메시를 별도로 멈추지 않는다. 이 적용 범위는 변경하지 않았다. 시간 배율은 날개 Actor Tick에서 장착 캐릭터를 따라가며 전역 일시정지는 기존 기본 틱 설정을 유지한다. 시간 제어의 실제 동작 보존은 사용자 빌드 후 확인해야 한다.

## 4. 변경 대상

| 파일·에셋 | 반영 내용 |
|---|---|
| `Source/TerGame/Character/BodyPart/TerWingActor.h/.cpp` (신규) | 날개 메시 소유, Owner의 시간 배율·숨김 상태 연동 |
| `TerBodyPartComponent.h/.cpp` | Actor 생성·수명 관리, 기존 메시 조회 계약 유지 |
| `TerWingAnimInstance.h/.cpp` | 기본형·메카닉의 플레이어 상태 조회 연결 |
| `TerWingMurielAnimInstance.cpp` | 공격·충전·페이드 대상 참조 연결 |
| `/Game/Ter/Ellie/Wing/Blueprint/BP_Base_Wing` (현재 이름, 자식 BP 3개의 부모) | Actor 클래스 연결, 뮤리엘 메시·ABP 기본값 설정 |

위 소스 파일명은 별도 표기가 없으면 `Source/TerGame/Character/BodyPart` 기준이다. 날개 DA·ABP·BP는 `/Game/Ter/Ellie/Wing/Blueprint`, 시퀀스는 `Wing/Anim`, 메시·스켈레톤은 `Wing/Mesh`에 있다(2026-12-01 폴더 정리).

`TerWingMountComponent`, `TerWeaponPresentationComponent`, 시간 제어 및 외형 장착 호출부는 기존 코드를 유지했다. 기존 애니메이션 시퀀스·스켈레톤·ABP와 캐릭터의 EllieWingMount 설정을 재사용한다. `WingActorClass`가 추가된 C++를 사용자 빌드·재시작한 뒤 캐릭터의 EllieBodyParts에서 이 BP가 지정되는지 확인한다.

## 5. 구현 및 검증 순서

1. 현재 코드와 BP 참조를 확인하고 날개 판별 설정, 메시 조회, 시간 제어 영향을 확정한다.
2. 날개 Actor와 BodyPart 생성·제거 연결을 구현한다.
3. AnimInstance의 플레이어 참조를 연결한다. 세 날개 DA·ABP는 기존 설정을 재사용한다.
4. 변경 diff와 호출·참조를 점검하고 사용자 빌드 후 에디터에서 아래 동작을 확인한다.

| 확인 항목 | 완료 기준 |
|---|---|
| 장착·교체·해제 | 날개 Actor가 중복 생성되거나 잔류하지 않으며 몸 부착 위치가 기존과 같음 |
| 비동기 로딩 중 교체·해제 | 이전 요청의 날개가 뒤늦게 나타나지 않음 |
| 기본형 | 좌우 무기 인출·수납, 차지 완료·취소·해제, 대시 전환 유지 |
| 메카닉 | 달리기·질주·공중·대시, 직진·회전·옆 이동 자세와 흔들림 유지 |
| 뮤리엘 | 일반 이동·질주, 약공·강공, 충전 단계, VFX·트레일·검 페이드 유지 |
| 검 거치 | 캐릭터 기본 Seats와 날개 DA의 WingSeats 우선순위 및 무기 연결 유지 |
| 제거 중 정리 | 펼침·차지·VFX·페이드 중 교체하거나 캐릭터를 제거해도 잔여 효과·숨은 무기가 남지 않음 |
| 시간 제어·비가시 상태 | 일시정지·시간 배율·히트스톱 및 화면 밖에서 돌아온 자세가 기존 동작과 같음 |
| 다른 파츠·네트워크 | 다른 파츠 경로 유지, 클라이언트 외형 중복 없음, 전용 서버의 외형 생성 생략 유지 |

Codex는 프로젝트를 컴파일하거나 빌드하지 않는다. 빌드와 실제 플레이 테스트는 사용자가 수행하며, 정적 확인과 에디터에서 관찰한 결과를 구분해 기록한다. 현재 위 검증 항목은 모두 전환 후 확인할 항목이다.

소스 반영 후 현재 프로젝트에 연결된 에디터에서 세 ABP의 부모를 다시 읽어 Actor 생성 조건에 해당함을 확인했다. C++ 상태 조회, 메시 조회, 교체·해제·EndPlay 제거 경로와 diff를 정적으로 점검했다. 에디터에는 새 C++가 아직 빌드되지 않았으므로 전환된 Actor의 생성이나 애니메이션 동작을 검증한 것은 아니다. 새 UCLASS가 추가되어 사용자 에디터 타깃 빌드 및 에디터 재시작 후 확인이 필요하다.

## 6. 범위와 후속 작업

최소 전환 소스를 반영했으며 사용자 빌드·플레이 테스트는 남아 있다. 결과에 따라 추가 결합이 확인되면 변경 범위를 다시 설명하고 진행 여부를 확인한다.

검 거치 컴포넌트 이동, 날개 전용 상태 제어 API, VFX 책임 분리 등은 최소 전환 검증 이후 필요할 때 별도로 결정한다. 이번 단계에서는 Actor화만으로 성능 개선이나 제어 구조 전체 분리가 완료된다고 주장하지 않는다.

## 7. 칼 좌석 컴포넌트 (2026-12-01, 빌드·검증 대기)

칼 좌석을 날개 BP 안의 `UTerWingSeatComponent`로 두고 뷰포트에서 편집한다.

- 좌석 컴포넌트는 WingMesh의 뼈를 Parent Socket으로 지정해 붙이고(Default: `wing_lower_l/r`, Mech·Muriel: `wing_seat_l/r`), 뼈 기준으로 위치·회전·크기를 잡는다. 크기가 꽂힌 칼의 크기다. BP 뷰포트에서 날개 애니메이션을 따라 움직인다.
- `Anchor Name`(Stowed_Weapon1 = 카타나, Stowed_Weapon2 = 대검)으로 무기와 짝을 짓는다. 칼 위치는 `Seat_*`를 옮겨 바꾼다. 아래 `Preview_*`(에디터 전용, 게임에서 숨김)는 상대 위치 0을 유지한다.
- 첫 배치는 에디터 전용 함수(현재 `ATerWingActor::AttachBlueprintComponentToBone`)으로 날개 메시 공간 값을 뼈 기준 값으로 바꾸며 Parent Socket을 지정했다.
- `UTerWingMountComponent`는 날개 액터의 좌석 컴포넌트를 그대로 칼 앵커로 쓴다(앵커를 만들지 않음). 좌석이 없는 날개면 경고를 남기고 칼은 떠 있는 상태로 둔다.
- 기존 값은 옛 계산식(캐릭터 `Seats` + DA `WingSeats` 오프셋)으로 구한 위치를 그대로 옮겼다.
- 옮긴 뒤 옛 경로(`Seats`, `SetSeat`, 오프셋 계산, DA `WingSeats`, `FTerWingSeat`)를 제거했다(2026-12-01). 칼 위치는 날개 BP의 좌석 컴포넌트에서만 정한다.

## 8. 블레이드 VFX 위치 컴포넌트 (2026-12-01, 빌드·검증 대기)

VFX를 켜고 끄는 로직은 뮤리엘 AnimInstance에 두고, 위치만 날개 BP로 옮겼다(B안).

- `UTerWingFxPointComponent`를 블레이드 뼈(Parent Socket)에 붙이고 뷰포트에서 위치·회전·크기를 잡는다. `Large Blade`가 켜져 있으면 큰 블레이드 효과, 꺼져 있으면 작은 블레이드 효과를 재생한다.
- 차지·충전 완료·발사·강공·대시 오라는 이 위치에 크기까지 맞춰 붙는다. 궤적(AnimTrail)은 메시 소켓 `<블레이드>_start/_tip`을 그대로 쓴다.
- DA의 `Fx Socket Suffix`·`Fx On Blade Line`·`Blade Fx Along`을 제거했다. 첫 배치는 블레이드 선(시작·끝 소켓) 위 0.5 지점, 블레이드 방향(+Z), 원본 `_Socket` 크기로 옮긴다.
- BP 컴포넌트의 뼈 소켓 지정은 에디터 전용 `ATerWingActor::AttachBlueprintComponentToBone`으로 한다(칼 좌석용 함수를 일반화).

## 9. 뮤리엘 VFX Niagara 포팅 (2026-12-01, 빌드·검증 대기)

- 파라곤 Cascade 이펙트 8종을 엔진 변환기(CascadeToNiagaraConverter)로 변환해 `/Game/Ter/Ellie/Wing/VFX`에 `NS_` 이름으로 두었다: ChargeUp, Charged(흡입), FortuneReverse_Charged_Wing(Small), Fire(_Small), TravelMode_Wing(_Small).
- 변환기가 지원하지 않는 모듈은 빠졌다: `VectorFieldLocal`(GPU 불꽃의 벡터 필드), `AccelerationDragScaleOverLife`. 각 시스템의 변환 메시지는 Niagara 에디터에서 확인한다.
- 궤적 `NS_Muriel_Ultimate_WingTrails`: Cascade AnimTrail(소켓 두 개 사이를 쓸어 그리는 면)은 Niagara 대응이 없어, 같은 재질·수명·색·크기 설정으로 블레이드 Fx Point를 따라가는 리본(화면 방향, 초당 60개)으로 바꿨다. 원본처럼 블레이드 길이만큼의 면이 아니라 폭을 가진 띠라서 모양이 다르다.
- 코드: `UNiagaraFunctionLibrary::SpawnSystemAttached`로 Fx Point에 붙여 재생한다. DA의 궤적 전용 항목(블레이드 이름, 시작·끝 소켓 접미사, 폭)을 제거했다.
