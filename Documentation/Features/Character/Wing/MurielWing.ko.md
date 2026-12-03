# 뮤리엘 날개 (현재 구조)

기준일: 2026-12-02 · `develop`

이 문서는 뮤리엘 날개의 **현재** 구조를 한곳에 정리한다. 설계 과정과 날짜별 변경 기록은 [날개 태그 기반 상태 머신](WingTagStateMachine.ko.md)에 있다. [뮤리엘 날개 상태 제어](WingStateControl.ko.md)와 [날개 Actor 전환](WingActorMigration.ko.md)은 이전 구조 기록이다.

상태 표기:
- **커밋됨**: `3df49f7ce`까지 커밋된 내용.
- **커밋 전**: 9장의 규칙 유지 시간, 10장의 Timing 값 제거. 빌드·PIE 검증 대기 중이며 되돌릴 수 있다.

## 1. 한눈에 보기

```text
플레이어 ASC 태그 변화
  → ATerWingActor: 규칙 판정(DA Rules) → 목표(PoseState) · 규칙 몽타주 · 규칙 VFX
  → ABP_Ellie_WingMuriel: 상태 머신(Fold/Half/Full/Sprint/Opening/Closing 루프) + DefaultSlot(규칙 몽타주)
  → UTerWingMurielAnimInstance: 목표를 ABP에 전달, 날개 좌석 무기 페이드
  → Ter Wing VFX 노티파이: 몽타주·클립 타이밍의 VFX
```

| 역할 | 담당 |
|---|---|
| 상태 판정(어떤 목표·몽타주·VFX) | `ATerWingActor` + `UTerWingMotionData`(DA) |
| 자세 | ABP 상태 머신(루프·전환 클립) + 규칙 몽타주(DefaultSlot) |
| VFX 효과 선택 | DA `Vfx` 표(태그 → 나이아가라) |
| VFX 타이밍 | 규칙의 `Vfx` 칸(태그 기간), `Ter Wing VFX` 노티파이(클립 시점) |
| 무기 페이드 | `UTerWingMurielAnimInstance` |

## 2. 파일과 에셋

### C++ (`Source/TerGame`)

| 파일 | 내용 |
|---|---|
| `Character/BodyPart/TerWingActor.h/.cpp` | 태그 구독, 규칙 판정, 규칙 몽타주, VFX 생성·끄기, 디버그 값. 에디터 도우미 `AttachBlueprintComponentToBone`, `SetWingTransitionCondition` |
| `Character/BodyPart/TerWingMotionData.h/.cpp` | DA 클래스 `UTerWingMotionData`, 규칙 `FTerWingTagRule`, VFX 행 `FTerWingVfx`, 네이티브 VFX 태그 |
| `Character/BodyPart/TerWingMurielAnimInstance.h/.cpp` | ABP 부모. 목표(`PoseTarget`) 전달, 상태 머신 상태(`WingState`) 읽기, 무기 페이드 |
| `Character/BodyPart/TerWingVfxNotify.h/.cpp` | `Ter Wing VFX` 노티파이와 Persona 미리보기 |
| `Character/BodyPart/TerWingTypes.h` | `ETerWingPoseTarget`, `ETerWingVfxTarget`, `ETerWingWeaponStowMode`, VFX 태그 선언 |
| `Character/BodyPart/TerWingFxPointComponent.h` | 블레이드 VFX 위치(`위쪽 블레이드` 여부) |
| `Character/BodyPart/TerWingMountComponent.*`, `Player/Component/TerWeaponPresentationComponent.*` | 날개 칼 거치 방식(`WeaponStowMode`) |
| `Player/Combat/Combo/TerComboComponent.*`, `Player/Combat/Abilities/TerGameplayAbility_Attack.cpp`, `Items/TerItemTags.*` | 공격 태그·추가타 태그를 플레이어 세부 태그로 붙임(4장) |
| `Player/Component/TerPlayerDebugComponent.cpp` | 디버그 날개 줄(11장) |
| `VFX/TerNiagaraEditorLibrary.h/.cpp` | 에디터 전용 나이아가라 편집 도우미(12장) |

### 에셋 (`/Game/Ter/Ellie/Wing/`)

| 에셋 | 내용 |
|---|---|
| `Blueprint/BP_EllieWing_Muriel` | 날개 액터 BP. Fx Point: A(좌·우) = 위쪽 블레이드, B·C·D = 아래쪽 블레이드. `WeaponStowMode` = 숨김 |
| `Blueprint/ABP_Ellie_WingMuriel` | 상태 머신 `Wing State Machine` + Slot `DefaultSlot` |
| `Blueprint/DA_Ellie_WingMurielMotion` | 규칙·VFX 표·무기 페이드 설정 |
| `Anim/A_Ellie_WingMuriel_*` | 루프(Fold, Half, Full, Sprint)와 전환(Unfold, Transform, DoFold 등) 클립 |
| `Anim/AM_Ellie_WingMuriel_*` | 규칙 몽타주(7장) |
| `VFX/loop/`, `VFX/once/` | 날개 나이아가라(8장) |

## 3. 규칙 판정

DA `Rules`의 각 규칙은 태그 목록, 목표(Target), 몽타주, VFX 태그, Priority, 몽타주 차단을 가진다.

1. **태그 구독**: 날개 액터가 규칙에 쓰인 태그만 플레이어 ASC에 구독한다. 태그가 바뀐 다음 프레임에 다시 판정한다.
2. **가장 하위 태그만**: 플레이어 태그 중 자식 태그가 함께 붙어 있는 태그는 없는 것으로 본다. 예: 강공 중 `Attack` + `Attack.Strong` → `Attack.Strong`만 남는다.
3. **정확 일치**: 남은 태그와 규칙 태그가 정확히 같아야 걸린다(상위 태그로 하위를 잡지 않는다).
4. **승자**: Priority가 큰 규칙 → 같으면 가장 최근에 걸린 규칙 → 같은 순간이면 배열 앞쪽. 걸린 규칙이 없으면 DA `Default`.
5. **몽타주 차단**: 이긴 규칙이 `몽타주 차단`이면 재생 중인 몽타주를 Blend Out으로 멈추고 Loop VFX를 끈다.

규칙 행 제목은 `태그 → 몽타주 → 목표 [Priority]` 형태로 자동 표시된다. DA의 `Reset Rules To Default`는 기본 규칙으로 되돌린다.

### 현재 DA 규칙 (2026-12-02 기준)

| 태그 | 목표 | Priority | 차단 | 몽타주 | VFX |
|---|---|---|---|---|---|
| Guard, Reacting, Staggered, Execution, Grabbed, Rest, Interact, UseItem, Ride, Dead | Fold | 100 | 켬 | - | - |
| `Player.State.Action.Dash` | Full | 0 | | Half_Dash | - |
| `Player.State.Locomotion.Sprint` | Half | 50 | 켬 | - | Trail.Thick, Trail.Faint |
| `Player.State.Locomotion.Run` | Fold | 0 | | - | - |
| `Player.State.Action.Charge` | Half | 0 | | Open | - |
| `Player.State.Action.Charge.Complete` | Half | 0 | | - | Glow |
| `Player.State.Movement.InAir` | Half | 0 | | - | - |
| `GreatSword.Burst1` | Half | 100 | | Half_Flap | - |
| `GreatSword.Burst2` | Half | 100 | | Open | Aura |
| `GreatSword.Burst2.FollowUp` | Half | 100 | | Small_Flap | - |
| `GreatSword.Burst3` | Half | 150 | | - | Burst |
| `GreatSword.Burst4` | Half | 100 | | Big_Flap | Burst |
| `Katana.SprintAttack` | Half | 150 | | Half_Flap | Burst |
| `Player.State.Action.Attack.Strong` | Half | 50 | | - | Aura |
| `Combat.State.HeavyGuard` (가드 넉백) | Half | 150 | | Half_Guard | Aura |

참고:
- 첫 행(접힘 고정 그룹)은 다른 규칙과 함께 걸려도 날개를 접고 연출을 막는다. 지우면 공중 가드·공격 중 피격 등에서 날개가 펴진 채 남을 수 있다.
- 가드 넉백 중에는 Guard 태그도 남아 있어 접힘 고정 그룹이 함께 걸린다. 그래서 HeavyGuard 규칙은 Priority를 100보다 크게 둔다.
- `Ter.Combat.Reaction.Falldown.GuardKnockback`은 공격 히트 데이터의 반응 단계 값이라 플레이어 태그로 붙지 않는다. 규칙에는 `Ter.Combat.State.HeavyGuard`를 쓴다.

## 4. 공격 태그를 규칙에 쓰기

- 공격 상태인 동안 콤보 컴포넌트가 지금 공격의 태그(`Ter.Item.Equipment.*`, 예: `GreatSword.Burst1`, `Katana.SprintAttack`)를 플레이어 세부 태그로 붙인다(`UTerComboComponent::SetCurrentAttackTag`, 공격 어빌리티의 `SetActiveAttack`에서 설정).
- 버스트 추가타 동안에는 `<공격 태그>.FollowUp`도 붙는다. 그 태그가 정의된 경우만 붙으며, 지금은 `GreatSword.Burst2.FollowUp`뿐이다(`TerItemTags`).
- 가장 하위 태그 판정 때문에 추가타 동안에는 `Burst2` 규칙이 꺼지고 `Burst2.FollowUp` 규칙이 이긴다. 추가타가 있는 버스트는 FollowUp 규칙도 함께 둔다.

## 5. ABP 상태 머신

- 상태: `Fold`, `Half`, `Full`, `Sprint`(루프), `Opening`, `Closing`(전환). `Closing`은 `A_Ellie_WingMuriel_DoFold`(Unfold를 역방향으로 구운 클립)를 재생한다. Closing 중 목표가 Half가 되면 바로 Half로 간다.
- 전환 조건은 ABP 변수 `WingPose`로 판정하고, EventGraph가 AnimInstance의 `PoseTarget`을 `WingPose`로 옮긴다. 전환 세부 조건은 ABP에서 확인한다.
- play rate를 -1로 쓰는 역재생은 상태 전환이 틀어져서 쓰지 않는다. 역방향이 필요하면 클립을 구워 둔다.
- 상태 머신 뒤의 Slot `DefaultSlot`이 규칙 몽타주를 재생한다.
- 에디터 도우미 `ATerWingActor::SetWingTransitionCondition`으로 전환 조건을 Python에서 만들 수 있다.

## 6. 규칙 몽타주

- 규칙이 새로 이길 때 그 규칙의 몽타주를 한 번 재생한다(반복 몽타주는 쓰지 않는다). 끝나면 상태 머신 루프로 블렌드된다.
- 규칙의 태그가 플레이어에게서 모두 떨어지면 몽타주를 Blend Out으로 멈춘다. 이때는 하위 태그도 포함해서 본다(Charge.Complete가 Charge 몽타주를 유지).
- 몽타주 차단 규칙이 이기면 멈춘다.
- DA에서 몽타주를 바꾸면 날개를 다시 장착해야 적용된다(장착 때 불러옴).

## 7. 날개 몽타주 목록

| 몽타주 | 클립 | 길이 / 속도 | 노티파이 VFX | 설명 |
|---|---|---|---|---|
| `AM_Ellie_WingMuriel_Open` | Transform | 2.47초 / 3.0 | Once.Burst, Loop.Aura | 펼침 |
| `AM_Ellie_WingMuriel_Big_Flap` | Dash | 1.7초 / 1.0 | Loop.Trail.Faint, Once.Burst, Loop.Glow | Full 기준 큰 펄럭임 |
| `AM_Ellie_WingMuriel_Small_Flap` | Small_Flap | 1.7초 / 1.3 | Loop.Trail.Faint, Once.Burst | Big_Flap 진폭 50%, 1.3배 빠름 |
| `AM_Ellie_WingMuriel_Half_Flap` | Half_Flap | 1.7초 / 1.0 | Loop.Aura | Half 기준 펄럭임 |
| `AM_Ellie_WingMuriel_Half_Guard` | Half_Flap | 1.7초 / 1.0 | Once.Burst | 가드 넉백용 |
| `AM_Ellie_WingMuriel_Half_Dash` | Half_Dash | 1.7초 / 1.0 | Loop.Aura | 대쉬용. 몸 기울기를 상쇄해 날개 수평 유지 |

파생 클립 제작 방식(에디터 Python으로 구움):
- `A_Ellie_WingMuriel_Small_Flap`: Dash 클립의 매 프레임 뼈 회전·위치를 첫 프레임(Full 포즈) 쪽으로 50% 당김.
- `A_Ellie_WingMuriel_Half_Flap`: Dash 클립이 Full 포즈에서 벗어나는 변화(델타)를 Half 첫 포즈 위에 얹음(UE 로컬 additive 방식). 진폭은 Big_Flap 대비 0.49, 날개 팔 뼈(`wing_main`, `wing_ext`)는 0.25로 Half 윤곽을 유지.
  - 진폭 1.0이면 `wing_blade_track`이 날개 뿌리보다 15cm 몸 쪽(엉덩이 옆)까지 들어간다. 0.7 이하에서 뿌리 선을 넘지 않는다.
  - 몸 쪽 침범 검사는 메시 공간 +Y(뿌리 Y=10) 기준이다. 블레이드 메시와 캐릭터 몸의 실제 접촉은 Persona·PIE에서 확인한다.
- `A_Ellie_WingMuriel_Half_Dash`: Half_Flap을 복제하고 `wing_root` 회전만 바꿈. 대쉬 중 몸(모션 매칭)이 옆으로 기울어 `spine_03`에 붙은 날개가 같이 기우는 것을 상쇄한다.
  - 2026-12-04 PIE 정면 대쉬 2회 측정값(몽타주 시간 기준)을 그대로 반대로 넣음. 0.2초부터 왼쪽이 내려가기 시작해 0.42초에 -41°(왼쪽 낮음), 0.65초 0°, 0.87초 +17°, 1.3초 이후 0.
  - 회전축은 월드 수평 전방축이다. 몸이 앞으로 크게 숙여지므로(날개 전방축 최대 -67°) 프레임마다 측정한 숙임으로 메시 공간 축 (0, cos p, sin p)를 만들어 쓴다.
  - 정면 대쉬만 측정했다. 몸 기울기는 모션 매칭 결과라서 대쉬마다 ±5° 정도 다르고, 이동 중 대쉬나 측면 대쉬는 다를 수 있다.
  - 오른쪽 블레이드가 앞으로 오지만 메시 공간 Y 최대 +1(뿌리 선 Y=10 안쪽으로 들어가지 않음).

## 8. VFX

### 태그

| 태그 | 종류 | 의미 |
|---|---|---|
| `Ter.BodyParts.Wing.VFX.Loop.*` | Loop | 꺼 줄 때까지 유지 |
| `Ter.BodyParts.Wing.VFX.Once.*` | Once | 한 번 나오고 스스로 끝남(끊지 않음) |
| `Ter.BodyParts.Wing.VFX.Off` | 끄기 | 노티파이(또는 `PlayVfx`)로 쓰면 날개 VFX를 Loop·Once 모두 파티클까지 즉시 없앰 |

상위 태그(VFX, VFX.Loop, VFX.Once, VFX.Off)는 C++ 네이티브 태그다. 하위 태그는 `Config/DefaultGameplayTags.ini`에 있고, 새로 추가하면 에디터를 재시작해야 생긴다.

| 하위 태그 | 이전 이름(리다이렉트) |
|---|---|
| Loop.Absorb | Charge.Loop |
| Loop.Glow | Charge.Done |
| Loop.Aura | Dash |
| Loop.WeakAura | - (weak_aura, 아래쪽 블레이드용 약한 오라) |
| Loop.Trail.Thick | Trail |
| Loop.Trail.Faint | - |
| Once.Flare | Charge.Up |
| Once.WeakFlare | - (weak_flare, 아래쪽 블레이드용 약한 일회성 섬광) |
| Once.Burst | Fire |

`Loop.Trail`은 Thick·Faint의 상위라서 규칙에 쓰지 않는다. 태그 선택창은 하위 태그를 고르면 상위 태그를 해제하기 때문에, 함께 쓸 태그는 형제로 둔다.

### VFX 표 (DA `Vfx`)

태그 행마다 붙일 곳별 나이아가라를 둔다(`전체`, `위쪽 블레이드`, `아래쪽 블레이드`, 키 중복 불가). 각 Fx Point는 자기 위치(위쪽·아래쪽)의 효과가 있으면 그것을, 없으면 `전체` 효과를 쓴다.

| 태그 | 위쪽 블레이드(A) | 아래쪽 블레이드(B·C·D) | 전체 |
|---|---|---|---|
| Once.Flare | | | NS_Muriel_WingBlade_ChargeUp |
| Loop.Absorb | | | NS_Muriel_WingBlade_Charged |
| Loop.Glow | NS_FortuneReverse_Charged_Wing | NS_FortuneReverse_Charged_WingSmall | |
| Once.Burst | NS_Muriel_WingBlade_Fire | NS_Muriel_WingBlade_Fire_Small | |
| Loop.Aura | NS_Muriel_TravelMode_Wing | NS_Muriel_TravelMode_Wing_Small | |
| Loop.Trail.Thick | NS_Muriel_Ultimate_WingTrails | | |
| Loop.Trail.Faint | | NS_Muriel_Ultimate_WingTrails_Faint | |

VFX 표를 바꾸면 날개를 다시 장착해야 적용된다.

`Loop.WeakAura`는 2026-12-03 추가한 `weak_aura`용 태그다. 아래쪽 블레이드(B·C·D)에만 쓰려면 DA `Vfx`에 이 태그의 행을 만들고 `아래쪽 블레이드` 효과만 지정한다. `전체`와 `위쪽 블레이드`는 비워 둔다. 현재는 태그만 추가했으며 Niagara 제작·DA 효과 연결·규칙/노티파이 적용은 아직 하지 않았다. 태그 자체가 부착 위치를 제한하지는 않는다.

`Once.WeakFlare`도 같은 아래쪽 블레이드용 약한 일회성 섬광 태그로 추가했다. 부착 위치 설정 방식은 WeakAura와 같으며 현재는 태그만 추가했다.

### 켜고 끄는 시점

| 출처 | Loop | Once |
|---|---|---|
| 규칙 `Vfx` 칸 | 규칙 태그가 정확히 붙어 있는 동안(더 하위 태그가 붙으면 끝). 몽타주 차단 규칙이 이기면 끔 | 규칙이 걸릴 때 한 번 |
| `Ter Wing VFX` 노티파이 | 노티파이 때 걸려 있던 규칙의 태그가 정확히 붙어 있는 동안. `몽타주 끝나면 끄기`(기본 켬)면 몽타주가 끝나거나 끊길 때도 끔(걸린 규칙이 없으면 항상 몽타주와 함께). 몽타주 차단 규칙이면 끔 | 한 번 |

- 일반 끄기는 Deactivate라서 스폰만 멈추고 이미 나온 파티클은 수명만큼 남는다.
- `VFX.Off`는 Fx Point에 붙은 나이아가라를 모두 찾아 DeactivateImmediate로 바로 없앤다. 이미 꺼져 사그라드는 효과도 포함된다. 상태 머신 클립(예: DoFold)에도 달 수 있다. 출력 로그에 `VFX.Off cleared N wing effects`가 찍힌다.
- `PlayVfx`(BP 호출 가능)는 Once와 Off만 받는다. Loop 태그는 꺼 줄 곳이 없어 경고 후 무시한다.
- DA `Enable Vfx`를 끄면 규칙·노티파이 VFX를 모두 만들지 않는다.

### 노티파이 `Ter Wing VFX`

- 칸: `Vfx Tag`(VFX 태그), `몽타주 끝나면 끄기`(Loop만).
- Persona 미리보기: 날개 액터가 없으므로 DA `Preview Wing Actor`(날개 BP)의 Fx Point(붙은 뼈·오프셋·위쪽/아래쪽)를 읽어 미리보기 메시에 직접 효과를 만든다. 미리보기 Loop는 애니메이션 끝에서 끄고, Off는 미리보기 메시의 나이아가라를 모두 없앤다.

### 나이아가라 조절값 (유저 파라미터)

| 에셋 | 유저 파라미터 |
|---|---|
| `NS_Muriel_Ultimate_WingTrails` | `TrailWidthScale` 0.6, `TrailBrightness` (0.3, 0.3, 0.3) |
| `NS_Muriel_Ultimate_WingTrails_Faint` | `TrailWidthScale` 0.06, `TrailBrightness` (0.06, 0.06, 0.06) |
| loop: Charged_Wing, Charged_WingSmall, TravelMode_Wing, TravelMode_Wing_Small, WingBlade_Charged / once: WingBlade_ChargeUp, WingBlade_Fire, WingBlade_Fire_Small | `SizeScale` 1 |

- `SizeScale`은 메시 이미터의 `Mesh Scale`, 스파크 `Sprite Size`(RandomRangeVector2D 최소·최대), Light 이미터의 `Sprite Size`(빛 반경 포함)에 곱해진다. 스파크가 퍼지는 범위와 속도에는 곱하지 않는다.
- Absorb(`WingBlade_Charged`)와 Aura(`TravelMode_Wing*`)의 WingSurround 이미터는 꺼진 뒤 남는 시간을 줄이려고 파티클 수명 0.48~0.55초, 스폰 주기 0.4초로 바꿨다(원래 0.95~1.1초, 0.8초).

## 9. 규칙 유지 시간 (커밋 전, 시험용)

DA `Half Hold Time`(기본 0.25), `Full Hold Time`(기본 0.4, 현재 DA 0.35). Fold·Sprint는 0.

- 이기던 규칙의 태그가 떨어지면 그 규칙을 목표의 유지 시간만큼 남겨 둔다.
- 남은 규칙은 새 승자의 Priority가 같거나 낮고, 새 목표의 유지 시간이 더 짧을 때(접는 방향)만 이긴다. 펼치는 방향과 Priority가 더 높은 규칙(가드 등)은 바로 넘어간다.
- 유지 중에는 그 규칙의 몽타주·Loop VFX·노티파이 Loop가 이어지고, 디버그 Rule 줄에 `(유지)`가 붙는다.
- 시간이 끝나면 다시 판정한다(`ATerWingActor::HeldRule`, `HeldUntil`).
- 용도: 대시 → 대시 공격처럼 태그가 잠깐 끊기는 구간의 Fold 깜빡임 방지.

## 10. 날개 좌석 무기

- `WeaponStowMode`(날개 BP): `날개 거치`(날개 좌석), `숨김`, `부유`. Action 상태(손에 든 무기)에는 영향이 없다. 뮤리엘 BP는 `숨김`.
- 무기 페이드(DA `Fade Weapons`, `Weapon Fade Time`): 목표가 펼침이거나, ABP 상태 머신이 `Fold` 상태가 아니거나, 몽타주가 재생되는 동안 날개 좌석 무기를 디졸브로 숨긴다. 상태 머신을 찾지 못하면 목표만 본다.
- (커밋 전) 이전에 쓰던 DA `Timing` 값 6개와 C++ 열림 추정(BaseState 등)은 자세에 쓰이지 않고 무기 페이드 시점에만 쓰여서 없앴다. 지금은 상태 머신의 실제 상태를 따른다.

## 11. 디버그

플레이어 디버그 컴포넌트의 날개 표시:

| 줄 | 내용 |
|---|---|
| Actor | 목표(`PoseState`), 외부 요청 여부 |
| Rule | 이긴 규칙 제목(없으면 Default), `(유지)`, `BlockMontage` |
| Montage | 규칙 몽타주, 살아 있는 VFX 수(Once 포함) |
| Anim | ABP 상태 머신 상태 이름(커밋 전) |
| Data | 쓰는 DA |
| Weapon | 날개 좌석 무기 보임 정도 |

AnimInstance의 `Debug Force State`로 목표를 고정할 수 있다.

## 12. 에디터 도구

### `UTerNiagaraEditorLibrary` (에디터 전용)

에디터 Python에서 나이아가라를 조절할 때 쓴다. 게임 빌드에는 들어가지 않는다(`#if WITH_EDITOR`, `NiagaraEditor` 의존은 에디터 타깃만). 나이아가라 에디터 내부 API를 써서 엔진을 올릴 때 컴파일 에러가 날 수 있다.

| 함수 | 용도 |
|---|---|
| `DescribeNiagaraSystem` | 이미터·단계별 모듈, 입력 연결, 로컬 값, 유저 파라미터 출력 |
| `SetNiagaraUserFloat`, `SetNiagaraUserVector` | 유저 파라미터 만들기·값 바꾸기 |
| `AddNiagaraModule` | 단계 끝에 모듈 추가 |
| `LinkNiagaraModuleInput` | 모듈(또는 다이내믹 입력) 입력을 파라미터에 연결 |
| `SetNiagaraLocalFloat` | 로컬 float 값 바꾸기 |
| `MultiplyNiagaraModuleInput` | 로컬 상수 입력(float·vector·vector2D)을 "지금 값 × 파라미터"로 감쌈 |

### 에디터 Python 주의

- PIE가 켜져 있으면 에셋 저장이 막히고 `load_asset`이 None을 돌려줄 수 있다. 수정·저장은 PIE를 끄고 한다.
- 구조체 배열을 다시 쓸 때, 불러오지 않은 소프트 참조(몽타주·나이아가라)는 None으로 읽혀 지워진다. 관련 폴더 에셋을 먼저 불러 둔다.
- 구조체 배열 요소는 수정 뒤 `arr[i] = r`로 되돌려 넣는다.
