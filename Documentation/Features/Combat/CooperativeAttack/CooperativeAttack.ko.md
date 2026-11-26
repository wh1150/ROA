# 공격 보조 시스템 — 협공

기준일: 2026-11-19. 협공 모듈 하나에 1~4버스트별 협공 설정을 통합한다.
요구사항 원문은 `Documentation/Features/Combat/BurstUpgradeModule/CombatUpgradeRequirements.ko.md`를 따른다.

## 공용 버스트 모듈 전환

`UTerCooperativeAttackModuleData.BurstPatterns[0..3]`은 각각 1~4버스트의 설정이다. 각 항목의 `MainPattern`과 `FollowUpPatterns`에 본타·후속타 협공을 지정한다. 협공 GA는 이벤트의 `EventMagnitude`(버스트 번호)와 후속타 단계로 패턴을 선택하고, 프리로드는 네 항목 전체를 수집한다.

기존 `DA_CoopModule_ThrustTogether`와 `DA_BurstModule_1_Coop_ThrustTogether`를 통합 모듈·아이템으로 재사용한다. 에셋 경로는 유지한다. 기존 설정은 `scripts/CooperativeAttackModulesBeforeMerge.json`에 보존했다.

| 버스트 | 본타 협공 | 첫 후속타 협공 |
|---|---|---|
| 1 | ThrustTogether | 없음 |
| 2 | BodyOrbit | DownwardStrike |
| 3 | FlurrySlash | 없음 |
| 4 | PinRainDense | 없음 |

C++ 빌드 후 에디터를 다시 열고 PIE를 종료한 상태에서 아래를 Unreal Python으로 실행한다. `dry_run=True`는 대상 확인만 수행한다. 실제 변환은 원본 파일을 `Saved/CooperativeAttackModuleMerge`에 백업한 뒤 모듈, 아이템의 `Equipped` 번들, 공통 테이블의 해당 아이템 이름·설명을 저장한다. 나머지 세 모듈·아이템 에셋은 삭제하지 않는다.

```python
import runpy, unreal
path = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Documentation/Features/Combat/CooperativeAttack/scripts/MigrateCooperativeAttackModules.py"
migration = runpy.run_path(path)
migration["migrate"](dry_run=False)
```

변환 후 `Test-CoopAttack`은 `BurstModule[0]`에 통합 아이템 하나를 장착한다. 다른 칸의 협공 모듈은 해제하며, 다른 종류의 모듈은 유지한다. 1~4버스트의 본타와 2버스트 후속타를 각각 확인한다. 빌드와 에셋 변환 전에는 기존 에셋에 새 `BurstPatterns`가 저장되지 않은 상태다.

2026-11-19 에셋 변환을 적용했다. 통합 모듈의 네 설정과 2버스트 후속타가 원본 스냅샷과 일치함을 에디터에서 확인했다. 아이템 표시명은 `버스트 협공 모듈`이며, 저장된 아이템의 `Equipped` 번들에는 본타 네 개와 후속타의 몽타주 총 다섯 개가 포함돼 있다. 원본 세 파일은 `Saved/CooperativeAttackModuleMerge/20261119_103511_172374`에 백업했다. 게임 내 발동·판정 확인은 별도로 필요하다.

## 장착 시 등장

등장은 기존 협공 공격과 동일하게 FK Control Rig LevelSequence에서 편집하고 AnimSequence로 베이크한다. C++의 등장 위치·시간차·스케일 계산은 제거했다.

- 편집 원본: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/Sequences/LS_CoopRig_Entrance`
- 런타임 애니메이션: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/Animations/A_Coop_Entrance`
- 재작성·베이크 스크립트: `scripts/CreateCooperativeEntrance.py`. 실행하면 등장 시퀀스의 키를 재작성하므로 수동 편집 후에는 Sequencer에서 링크된 애니메이션을 베이크한다.

60 FPS·1초 구성이다. `bit_a`는 0f에 시작해 33f에, `bit_b`는 8f에 시작해 39f에, `bit_c`는 20f에 시작해 55f에 합류한다. 조립 순서는 아래(a) → 중간(b) → 위(c)다. 서로 다른 시작 위치와 곡선 경로를 사용하고, 스케일 0→1은 zero tangent cubic 키로 제어한다. b와 c는 결합 직전 짧은 거리를 정렬 후 밀어 넣는다. b가 접촉하면 먼저 자리 잡은 a가 최대 3cm 밀리고 2도 기울었다가 45f에 복원된다. c의 마지막 접촉에는 받는 쪽 a/b도 약 2cm 밀리고 전체가 1.5cm 반동 후 60f에 안정된다. 마지막에는 현재 BP의 `IdleBitSpacing=25`에 맞춘 대기 자세를 유지한다. 대기 간격을 바꾸면 시퀀스 마지막 자세도 맞춰야 한다.

C++ 빌드 후 에디터를 다시 열고 `BP_CooperativeAttack`의 Class Defaults → `Cooperative Attack | Entrance` → `Entrance Animation`에 `A_Coop_Entrance`를 지정한다. 비우면 등장 연출을 생략한다. 시퀀스 좌표는 대기 기준점(`GetIdleRoot`)의 로컬 공간이며, 플레이어가 움직여도 기준점을 따라간다. 등장 중 칼날·트레일은 꺼져 있고, 준비·공격 요청이 오면 대기 배치를 완료하고 요청 동작으로 전환한다.

베이크된 애니메이션의 시작 스케일 0, 비트별 합류 시점, 마지막 스케일 1과 위치(-25/0/25cm), 공격 노티파이 없음과 원본 시퀀스 링크를 확인했다. 새 속성이 로드된 에디터에서 `BP_CooperativeAttack.EntranceAnimation`에 `A_Coop_Entrance`를 연결하고 저장했다. 저장된 BP 파일의 애니메이션 참조도 확인했다. Codex는 빌드와 게임 내 재생 검증을 수행하지 않았다. 연결 전 BP는 `Saved/CooperativeEntranceApply/20261119_204040`에 백업했다.

## 비트 공통 타격 VFX

`BP_CoopBit`의 Class Defaults → `Cooperative Attack | Hit VFX`에서 모든 협공 공격에 사용할 `HitVFX`를 지정한다. `EffectTag`는 공격 측 효과 선택과 대상 측 피격 효과 선택에 함께 전달한다. 판정 한 번당 대미지는 `BP_CooperativeAttack`의 `BaseDamage`(기본 20) × 패턴 DA의 `DamageMultiplier`(기본 1)다.

- `Weapon Default`: 비트의 `AttackHitVFX` 컴포넌트에서 `Attack VFX Profile`을 지정한다.
- `Preset`: `HitVFX.OverrideProfile`을 지정한다. 기존 프로필 선택 규칙에 따라 비트 기본 프로필도 참조한다.
- `Inline Override`: `HitVFX.InlineEffect.AttackEffect`에 Niagara·배치·부착 여부를 직접 지정한다.
- `EffectTag = Ter.VFX.Hit.None`: 기존 규칙대로 접촉 VFX를 끈다.

현재 판정 콜백은 타격 비트를 구분하지 않으므로 첫 비트 인스턴스를 공통 설정과 VFX 컴포넌트의 대표로 사용한다. a/b/c별 설정 분기는 지원하지 않는다. `ScratchSystem` 등 궤적 스크래치는 연결하지 않으며, 순간 타격 효과만 사용한다. 프로필과 Niagara가 비어 있으면 공격 측 순간 효과를 생성하지 않는다.

C++ 빌드 후 에디터를 다시 열어 비트 BP에 원하는 효과를 지정한다. 기존 몽타주의 `Ter Attack Area`는 그대로 사용한다. 새 설정의 게임 내 재생은 아직 검증하지 않았다.

## 협공 트레일 샘플링

기존 `Ter Coop Trail`의 a/b/c 선택과 구간을 그대로 사용한다. `BP_CoopBit`의 기존 Niagara 템플릿과 `SM_CoopBit_Blade`의 `Blade_Base`, `Blade_Tip` 소켓을 사용하며, WeaponTrail 컴포넌트로 교체하지 않는다.

- 공격 중에는 협공 리그의 세 본을 `TrailSampleRate`(기본 240 Hz, 애니메이션 시간 기준)로 한 번에 평가한다. 시작 블렌딩과 비트 메시 스케일을 반영하고, 프레임 사이 기준점 이동·위치 보정은 보간한다.
- 노티파이 시작·끝도 샘플에 포함하므로 한 프레임 사이에 구간 전체가 지나가도 처리한다. 겹친 구간은 비트별로 합쳐 켜고, 분리된 구간은 별도 리본을 사용한다.
- 준비 동작은 기존 `bShowTrailWhilePreparing`을 따르며, 최종 표시된 칼날 위치를 프레임당 한 번 전달한다. 복귀 중 트레일을 새로 켜는 동작은 추가하지 않는다.
- Niagara에는 `User.BladeBaseSamples`·`BladeTipSamples`(Position 배열), `BladeSampleAges`(Float 배열), 선택적으로 `BladeSideSamples`(Vector 배열)를 전달한다. 현재 `NS_WeaponTrail_StellarThin`은 네 배열을 모두 제공한다. 배열을 지원하지 않는 기존 이펙트는 기존 부착 방식으로 재생한다.
- Niagara는 협공 액터의 위치·샘플 갱신 뒤에 실행한다. 이전 프레임 배열은 비워 정지 중 중복 생성을 막는다. 구간 마지막 배열을 소비한 다음 프레임에 이펙트를 비활성화하고, 기존 꼬리는 수명에 따라 소멸시킨다.
- 역방향 재생 위치 변경, 기존 `IdleFollowSettings.TeleportDistance` 기준의 순간이동, 프레임당 64개 정규 샘플을 초과하는 지연에서는 리본을 끊고 다음 샘플부터 다시 시작한다. 샘플링은 현재의 단일 슬롯·비가산 몽타주와 일반 비가산 애니메이션을 지원한다.

정적 확인 및 에디터 읽기 검사: 현재 다섯 협공 몽타주의 단일 슬롯 구성, a/b/c 트레일 구간, 비트 메시 소켓, Niagara 배열 이름·타입을 확인했다. C++ 빌드와 새 코드의 게임 내 검증은 실행하지 않았다. 빌드 후 `Test-CoopAttack`으로 1~4버스트와 2버스트 후속타를 재생해 30/60 FPS에서 빠른 회전·칼끝 정렬, 준비→공격 전환, 공격 중 장착 해제 시 꼬리 정리를 확인한다. 실제 CPU 비용은 측정하지 않았다.

## 1. 구성 요약

논리적으로 하나인 협공 장치가 비트 세 개를 제어한다. 평소에는 합쳐진 막대 형태로 플레이어 주변에 떠다닌다.

| 구성 | 역할 |
|---|---|
| 플레이어 `ATerCharacter` | `CooperativeAttackClass`로 지정한 협공 Blueprint를 생성하고 소유한다. |
| `BP_CooperativeAttack` | 비트 액터 클래스(`BitClass`), 비트 리그 메시, 테스트 패턴 배열, 쿨타임, 대기 위치, 추종·합체 속도를 설정한다. |
| C++ `ATerCooperativeAttackActor` | 상태 전환, 공격 신호 수신, 패턴 순환, 애니메이션 재생, 판정 대미지, 복귀를 처리한다. |
| `BitRig` (숨겨진 SkeletalMeshComponent) | 공격 몽타주를 재생한다. 공격 중 보이는 비트 3개가 `bit_a/b/c` 본을 따라간다. |
| `AttackArea` (UTerAttackAreaComponent) | 몽타주의 `Ter Attack Area` 노티파이 판정을 받아 패턴의 고정 대미지를 보낸다. |
| 패턴 DataAsset `UTerCooperativeAttackPattern` | 공격 몽타주, 재생 속도, 준비 자세, 공격 기준점, 복귀 시간·커브, 고정 대미지를 보관한다. |
| `UTerCooperativeAttackDebugComponent` | 상태, 패턴, 쿨타임, 준비 유지 잔여 시간, 비트별 상태를 표시한다. |

```text
플레이어 공격 시작 신호
  → 다음 패턴 선택, 준비 자세로 보간 (Preparing → Ready)
  → AttackTrace Notify의 공격 타이밍 신호
  → 플레이어 전방에 기준점을 고정하고 몽타주 재생 (Attacking)
  → 몽타주의 AttackArea 노티파이 구간에서 판정
  → 몽타주가 끝나면 세 비트가 동시에 준비 자세로 ease in-out 복귀
  → 준비 자세 유지 (Ready)
  → 마지막 플레이어 공격 시작부터 유지 시간이 지나면 막대로 합체 (Returning → Idle)
```

- 출격 순간의 플레이어 전방 방향과 `OriginOffset`으로 공격 기준점을 확정한다. 비트 리그의 root가 이 기준점이다.
- 기본은 출격 지점을 유지한다. 몽타주의 `Ter Coop Follow Player` 노티파이 구간 동안만 플레이어를 따라간다(BodyOrbit은 전체 구간).
- 준비 유지 시간(`PreparationHoldDuration`, 기본 2초)은 협공 모션(복귀 블렌드 포함)이 끝난 순간과 마지막 플레이어 공격 시작 중 더 늦은 쪽부터 센다.
- **패턴 선택:** 협공 모듈(`UTerCooperativeAttackModuleData`, `UTerBurstSlotUpgradeModuleData` 상속)을 아이템의 `BurstSlotUpgradeModule.Module`에 지정한다. 공용 `Ter.Item.Equipment.Slot.BurstModule` 칸 하나에 장착하며, `BurstPatterns[버스트 번호 - 1]`의 `MainPattern`은 본타에, `FollowUpPatterns[i]`는 i번째 후속타에 나간다. 모듈이 없거나 평타면 출격하지 않는다.
- **장비 액터와 프리로드:** 모듈 `EquipmentActors`와 장비 액터 레지스트리의 키는 `Ter.Item.Equipment.Actor.CooperativeAttack`으로 지정한다. 저장된 `Ter.Equipment.Actor.CooperativeAttack`은 redirect로 읽고 에셋을 다시 저장한다. `MainPattern`·`FollowUpPatterns`의 애니메이션은 데이터 에셋 `GetPreloadAssets`를 통해 아이템 `Equipped` 번들과 GA에 같은 목록으로 전달한다. 아이템도 다시 저장해 번들을 갱신한다.
- 패턴 DA의 애니메이션 경로를 바꾸면 그 협공 모듈을 참조하는 아이템도 다시 저장해야 `Equipped` 번들이 갱신되고, 번들 경로가 로드되지 않으면 장착과 세이브 복원이 실패한다.
- **한 모션 안 여러 번 출격:** 플레이어 공격 모션이 이어지는 동안 그 모션의 패턴을 기억하고, `AttackTrace` 노티파이(발동 신호)가 올 때마다 협공이 공격 가능한 상태(협공 애니 중이 아니고 쿨타임 끝)면 출격한다. 기억은 플레이어가 공격 상태를 벗어나거나 다음 공격 모션이 시작될 때 지운다. 테스트 모드는 출격할 때마다 다음 테스트 패턴으로 넘어간다.
- 공격 애니메이션 중 요청은 무시하고 예약하지 않는다. 쿨타임(기본 1초)은 **협공 애니메이션이 끝난 순간**부터 센다. 준비 자세로 돌아오는 블렌드 중에도 쿨타임이 끝났으면 블렌드를 끊고 다음 협공을 준비·출격한다.
- 출격 전에 플레이어 공격이 취소되면 그 공격의 협공 트리거만 해제하고 준비 자세는 유지한다.

## 2. 상태별 의도한 느낌

사용자가 정한 연출 기준이다. 수정할 때 이 기준을 우선한다.

| 상태 | 느낌 |
|---|---|
| 대기 | 유저를 따라온다. |
| 준비 | 준비 자세로 유저를 따라온다. |
| 공격 | 비트 하나하나가 개별 오브젝트처럼 움직인다. 각 움직임에 개성이 있어야 한다. |
| 돌아오기 | 준비 자세로 부드럽게 돌아온다. 촐삭거리지 않는다. |

## 3. 복귀 방식 — ease in-out + 커브

### 이전 문제

공격 후 돌아올 때 공격 시점 위치를 스냅샷처럼 저장해 돌아오는 느낌이었다. 원인은 두 가지였다.
- 시퀀스 안에 구워진 복귀 키
- 이전 바이너리

비트마다 복귀 시작 시간(`StartTime`)이 달라 제각각 돌아왔고, 공격 직후 딜레이 없이 바로 돌아와 어색했다.

### 현재 방식

- 동작 데이터에는 복귀 키가 없다. 끝은 마지막 공격 키에서 12프레임 뒤이며, 그 사이가 공격 후 정지 구간이다.
- 애니메이션이 끝나면 **세 비트가 동시에** 복귀를 시작한다.
- 복귀는 `ReturnDuration`(기본 0.45초) 동안 진행한다.
  - 위치는 `ReturnAlphaCurve`로 정한다. 기본값은 ease in-out이다.
  - 경로는 `CurveOffset × ReturnArcCurve`만큼 휜다.
- 도착 지점(준비 자세)은 복귀 중에도 현재 플레이어 위치를 계속 따라간다.
- 복귀 거리가 300cm보다 짧으면 휘어짐을 거리 비율만큼 줄인다(`CurveScale = 거리/300`, 최대 1).

```text
Time  = Clamp(경과 / ReturnDuration, 0, 1)
Alpha = ReturnAlphaCurve(Time)
Arc   = ReturnArcCurve(Time) × CurveScale
Pose  = Blend(복귀 시작, 준비 자리, Alpha) + 준비 기준 프레임 회전 × CurveOffset × Arc
```

- 커브는 DA에서 직접 편집한다. 기본값은 다음과 같다.
  - Alpha: (0,0)→(1,1), 양 끝 접선 0인 cubic
  - Arc: (0,0)→(0.5,1)→(1,0)
- 커브 키가 없으면 SmoothStep / sin(πt)로 대체한다.
- 준비 자세에서 막대로 합체할 때도 `ReturnToIdleDuration`(기본 0.45초) 동안 SmoothStep ease in-out으로 움직인다.

삭제한 옵션: `bUseIndividualReturns`, `ReturnSpeedScale`, `MinReturnDuration`, `MaxReturnDuration`, `BitReturns[].StartTime`.
기존 DA에 남은 `StartTime` 값은 쓰이지 않으며, 다시 저장하면 사라진다.

## 4. 에셋 구조와 편집 방법

### 폴더

`/Game/Ter/Player/Combat/CooperativeAttack/`
- `BP_CooperativeAttack`, `DA_Coop_*` (패턴)

`/Game/Ter/Player/Combat/CooperativeAttack/Rig/`

| 에셋 | 역할 |
|---|---|
| `SKEL_CoopBits`, `SK_CoopBits` | 비트 리그. 본 `root`, `bit_a`(-40,0,0), `bit_b`(0,0,0), `bit_c`(40,0,0). 에디터 안에서 GeometryScript로 생성 |
| `Sequences/LS_CoopRig_*` | **편집 원본.** FK Control Rig 키, 미리보기 메시는 `Model/SK_CoopBits_Blade`, PreviewPlayer(에디터 전용 마네킹) |
| `Animations/A_Coop_*` | 편집 원본을 구운 AnimSequence. 시퀀스와 링크돼 자동으로 다시 구워진다. |
| `Sequences/LS_CoopRig_Prep` / `Animations/A_CoopRig_Prep` | 공통 준비 자세. 첫 프레임만 쓴다. 칼끝 정면, 칼을 세운 자세(a·b는 바깥으로 10° 벌리고 위쪽이 바깥으로 25° 기울임, c는 똑바로) |
| `Model/SM_CoopBit_Blade` | 게임에서 보이는 비트 메시(`BP_CoopBit`의 Mesh). 원점이 손잡이, 칼끝이 +X |
| `BP_CoopBit` (`ATerCooperativeBitActor`) | 보이는 비트 하나. 메시·머티리얼·트레일(Niagara) 컴포넌트와 위치를 여기서 정한다. 루트는 위치·회전만 받고, 애니메이션 스케일은 Mesh의 BP 스케일에 곱해진다. 트레일 컴포넌트 자체의 스케일은 유지하고, 칼날 샘플 좌표에는 메시 스케일을 반영한다. `OnBitInitialized(Index)`로 비트별 머티리얼, `OnTrailChanged`로 트레일 외 연출을 맞춘다 |
| `Old/` (각 폴더 아래) | 보관용. 이전 버전 패턴(SlashLeftToRight 원본·B·C·D)과 교체 전 몽타주. 테스트 목록에서 빠져 있음 |
| `AM_Coop_*` (Rig 바로 아래) | 런타임에 쓰는 몽타주. **판정 노티파이는 여기에 둔다.** 블렌드 인/아웃 0 |

### 패턴 목록

| 패턴 | 길이 | 판정 노티파이 |
|---|---:|---|
| CrossSlash | 0.917초 | 비트별로 타격 직전에 조준: 뒤로 당기며 젖힘(회전은 a 0f·b 6f·c 12f부터 미리 시작해 분산) → 원호 스윙. 타격 시작 a 12f, b 20f, c 28f(내려치기). 스윙은 기존 궤적의 1.2배 거리로 원호를 그리며, 첫 프레임이 가장 빠르고(약 110cm/프레임) 이후 지수 감속해 애니 끝에 거의 0(멈칫 없음). 날(+Y)이 진행 방향을 향함. 판정: 비트별 본 추종 구(a·b r45, c r50) 13–20 / 21–28 / 29–36f |
| SlashLeftToRight **(보관, Old 폴더 · 테스트 목록 제외)** | 0.767초 | CrossSlash 파생. 세 비트가 같은 장전 위치(왼쪽 뒤)에서 같은 궤적으로 연속 베기. 0–11f 1번 조준, 2·3번은 장전 위치 위로 30cm 간격 대기 자리로 모임 → 1번 11f 사출, 2번 11–15f 장전 후 16f 사출, 3번 한 칸씩 내려와 21f 사출. 마무리는 1번 위·2번 아래·3번 가운데 앞으로 비켜 정지. 판정: 비트별 본 추종 구 r45 12–19 / 17–24 / 22–29f |
| SlashLeftToRight_B **(보관, Old 폴더 · 테스트 목록 제외)** | 0.817초 | SlashLeftToRight 비교용 변형. 발사 순서 왼쪽(a) → 가운데(c) → 오른쪽(b), 모두 같은 장전 위치·각도에서 출발. a는 나머지가 정렬되기 전 10f에 먼저 사출. c는 장전 위치 위 대기 자리를 거쳐 16f 사출, b는 앞을 돌아 c가 비운 대기 자리를 거쳐 22f 사출. 베는 도중 궤적이 갈라져 c는 30cm 위, b는 30cm 아래에서 멈춤. 판정: 비트별 본 추종 구 r45 a 11–18 / c 17–24 / b 23–30f |
| SlashLeftToRight_C **(보관, Old 폴더 · 테스트 목록 제외)** | 0.817초 | 사용자 그림 기준 변형. 발사대=준비 자세 왼쪽 자리(살짝 테이크백), 대기석=위 가운데 자리. 첫 비트가 앞으로 치고 나가며 정면을 거의 수평으로 가로질러 오른쪽으로 벰(약 85°). 그동안 위 비트가 왼쪽 아래 발사대로 내려오고, 오른쪽 비트가 위로 원호를 그리며 대기석으로 올라갔다 다시 발사대로 내려옴. 대기석에서는 세로로 서고(앞→세로 약 90°), 발사대로 내려오며 사선 조준 자세로 회전(약 116°). 회전은 이동 구간 전체에 나눠 도착 순간 자세가 맞음. 사출 a 10f, c 16f, b 22f. 오른쪽 앞에 아래부터 a·c·b 순서로 25cm 간격 정지. 판정: 비트별 본 추종 구 r45 a 11–18 / c 17–24 / b 23–30f |
| SlashLeftToRight_D **(보관, Old 폴더 · 테스트 목록 제외)** | 0.9초 | C 기반. 베기 뒤 멈추지 않고 그 힘으로 크게 원을 그리며 한 바퀴(360°) 돌아 각자 준비 자세 자리로 귀환, 54f에 준비 자세와 정확히 일치(복귀 블렌드가 거의 없음). 루프: a는 머리 위로 크게, c는 그보다 낮게, b는 오른쪽 바깥 낮게. 판정은 C와 같음 |
| SlashLeftToRight_E | 0.667초 | C 기반. 베기를 10프레임으로 느리게(최대 이동 66cm/프레임, 돌진을 여러 프레임에 분산), 사출 a 10f, c 18f, b 26f. 먼저 벤 비트는 마지막 비트(b) 베기가 끝나는 36f까지 같은 원 궤적을 일정한 속도(약 6cm/프레임)로 계속 돌고, 36→40f에 함께 감속. 먼저 벤 비트일수록 더 돌아 최종 위치가 서로 다름(약 46cm 간격). 40f에 애니 종료, 이후 복귀는 코드 블렌드(플레이어 추종)에 맡김. 판정: 비트별 본 추종 구 r45 a 12–20 / c 20–28 / b 28–36f |
| SlashRightToLeft | 0.667초 | E의 템포를 그대로 쓰되 미러가 아닌 변형. 오른쪽(b) → 중앙(c) → 왼쪽(a) 순 사출(10/18/26f), 사출 위치가 오른쪽 위(-165,112,80)라 오른쪽 위에서 왼쪽 아래로 내려 베는 대각선. 끝난 뒤 앞·왼쪽·약간 아래로 흘러감. 대기 비트는 c 자리 위쪽을 경유. 판정: b 12–20 / c 20–28 / a 28–36f |
| TripleThrust | 0.667초 | **준비:** 0f부터 함께 각자 줄의 출발 자리(x -95, a y-45, b y+45, c y0, z 30)로 부드럽게 모이며 칼끝을 정면으로(최고 약 15cm/프레임). 사출 직전 4프레임 20cm 뒤로 당겨 정지. 먼저 준비된 비트부터 사출(a 12f, b 20f, c 28f). **공격:** 6프레임 폭발적 직선 찌르기(최고 약 66cm/프레임)로 x 160 도착, 6cm 더 밀린 뒤 정지. 준비 자세의 세운 칼 유지, 회전 없음. 판정: 비트별 본 추종 구 r45, 오프셋 X20, 13–19 / 21–27 / 29–35f |
| DownwardStrike | 0.667초 | 세 비트가 a→b→c 순서(8프레임 간격)로 위에서 앞아래로 내려찍기(Align To Ground 켬). 비트마다 6프레임에 빠르게 들어 올리고(날 30°) → 3프레임 뒤로 젖혀 힘을 모으고(날 50°, 8cm 뒤로) → 4프레임 가속 내려찍기(칼끝 최고 약 140~160cm/프레임, 날 +Y가 진행 방향) → 칼끝이 기준점 앞 130cm·바닥 위 32cm에서 멈추며 3cm 튀었다 가라앉음. 내려찍기 a 9f, b 17f, c 25f. 판정: 내려찍기 시작+1f부터 6프레임 구 r50/50/55(오프셋 X15), 트레일 비트별 12프레임. 원본은 `Old/*_DownwardStrike_Prev`. 생성 스크립트 `Saved/CoopGen/downward.py` |
| ForwardFan | 0.55초 | 세 방향(a 왼쪽 앞, c 정면, b 오른쪽 앞)으로 곧게 날아가 그 자리에 머묾. 회전 없음, 애니메이션 안에서 돌아오지 않음(복귀는 코드의 Return 블렌드). 비트마다 목표 쪽으로 칼끝을 돌리며 15cm 당기고 → 8프레임 만에 날아감(최고 약 110cm/프레임, 칼끝 a·b 기준점 앞 285·좌우 ±233, c 앞 330) → 4cm 더 밀리며 감속 정지 후 머묾(마지막 b 기준 15프레임). 출발 a 4f, c 7f, b 10f. 판정: 날아가기 시작부터 11프레임 구 r55(반복 판정 유지), 트레일 같은 구간. 생성 `Saved/CoopGen/forwardfan.py`, 이전 버전 `*_ForwardFan_Prev` |
| BodyOrbit | 0.7초 | 플레이어 `AM_Burst_SwingSmash`(위에서 봐서 반시계로 회전)에 맞춘 한 바퀴 베기. 첫 휘두르기(0.44초)에 출격해 2타가 끝날 무렵(약 1.15초) 함께 끝남. 공격 기준점은 플레이어(OriginOffset 0). 0–8f 준비 위치에서 궤도(반지름 180)로 진입, 6f 가속 → 약 10.6°/프레임 → 마지막 10f 감속, 정확히 360°. 선두 a(0°, z35) 뒤로 c(+25°, z15), b(+50°, z50)가 줄지어 따라감. 자전 없음 — 칼끝은 바깥, 날(+Y)은 진행 방향. 판정: 비트별 본 추종(연속 피격 없음) 6–36f, Follow Player·Trail(all) 전체 구간 |
| RhythmStrike | 0.667초 | 다른 패턴과 같은 템포. a→b→c 순서로 뒤로 당겼다가 찌름(사출 10/18/26f, 6프레임 찌르기, 도착 16/24/32f). 찌르는 거리는 기존의 1.2배. 끝 높이를 a 위·b 중간·c 아래로 나눠 칼날이 겹치지 않게 함. 판정: 구 r100, 오프셋 (40,0,30), 13–17 / 21–25 / 29–33f |
| FlurryStrike | 1.117초 | 플레이어 `AM_Burst_BladeFlurry`(0.445초부터 약 0.111초 간격 8연속 베기)에 맞춘 8연속 찌르기. 첫 베기에 출격, 사출 4/11/17/24/31/37/44/51f(a→b→c 반복, a·b 3번, c 2번). 각 비트는 자기 줄(a y-38 z60, b y+38 z45, c y0 z25)에서 x -110까지 당겼다가 4프레임 찌르기(x 80, 최고 약 67cm/프레임, 매번 끝점을 좌우로 조금씩 다르게) → 8프레임 복귀 → 다음 차례까지 살짝 더 당김. 찌르기 중 회전 없음. 판정: 찌르기마다 비트 본 추종 구 r45(오프셋 X20) 8개, 트레일도 찌르기마다 |
| FlurrySlash | 1.183초 | `AM_Burst_BladeFlurry`에 맞춘 8연속 베기. 사출 4/11/17/24/31/37/44/51f(a→b→c 반복). 8번 모두 궤적이 다름: ① a 좌상→우하 대각(-14°) ② b 우상→좌하 대각(-14°) ③ c 위→앞아래 세로 ④ a 가파른 대각(-37°, 높게) ⑤ b 가슴 높이 수평 ⑥ c 비스듬히 기운 내려베기 ⑦ a 우하→좌상 올려베기(+18°) ⑧ b 가파른 대각 내려베기(-40°, 마무리). 각 베기 6프레임+감속 2프레임(날 +Y 진행 방향), 좌우 폭 1.4배, 8프레임 동안 뒤쪽 위로 돌아 다음 베기 준비. 마지막 후 지수 감속 정지. 판정: 베기마다 구 r45(오프셋 X20) 6프레임 8개, 트레일도 베기마다. 생성 `Saved/CoopGen/flurryslash.py`(VAR에 베기별 기울기·중심·반경·각도·방향), 이전 버전 `*_FlurrySlash_Prev` |
| FlurryMix | 1.217초 | `AM_Burst_BladeFlurry`에 맞춘 찌르기·베기 혼합. 찌르고(a) → 찌르고(b) → 베기(c) 리듬을 두 번 반복한 뒤 a가 한 번 더 찌르고, 마지막에 b(51f)·c(53f)가 동시에 넓은 X자 베기로 끝냄(c는 30cm 더 앞에서 2프레임 늦게 들어가 서로 부딪히지 않음). 찌르기 a 4/24/44f, b 11/31f(FlurryStrike 줄·회전 사용), c 세로 베기 17/37f. 판정: 찌르기 5프레임·베기 6프레임 구 r45 9개, 트레일도 동작마다 |
| TriplePin | 1.133초 | `AM_Burst_JumpSmash` 전용(내려찍기 1.286초에 출격). 세 비트가 내려찍은 지점 주변 삼각형(c 앞 x70, a·b 뒤쪽 좌우 x-35 y±61, 반경 70cm) 바깥 위로 솟았다가(0~16f), 15cm 당겨 멈추고(16~22f), 4프레임 만에 동시에 중심 쪽으로 28° 기울여 사선으로 땅에 꽂힘(26f, 12cm 박힘, 1프레임 반동). 20프레임 박힌 채 유지 후 뽑혀 나와(46~56f) 감속 정지. 판정: 비트마다 구 r60(오프셋 X30) 24~30f, 트레일 19~30f 전체 |
| PinRain | 1.417초 | `AM_Burst_JumpSmash` 연결 패턴(현재 지정, Align To Ground 켬). 비처럼 7번 꽂힘(아래 프레임은 작성 기준, 실제 키는 ×1/0.85로 늘려 PlayRate 1에서 최종 템포): 14/20/26/32/38/44/50f(6프레임 간격, a→b→c 반복, a 3번·b·c 2번). 꽂히는 자리는 기준점 앞뒤 x 70~220, 좌우 y -110~120에 흩어지고 연속한 두 번은 서로 멀리 떨어짐. 매번 뒤쪽 위에서 38° 사선(수직 기준)으로, 꽂히는 곳보다 3.2m 위·2.5m 뒤(칼끝 기준)에서 4프레임 만에 꽂혀 칼끝 약 15cm가 박히고(2프레임) → 1프레임에 사라짐(스케일 1→0) → 스케일 0 상태로 다음 생성 위치로 이동 → 0.6→1.12→1.0 3프레임 보잉하며 나타나 대기 후 다음 낙하. 마지막 낙하 후에는 준비 자세보다 바깥쪽(대형 중심 기준 22→45cm)에서 보잉하며 나타나 살짝 퍼진 뒤 12프레임 동안 제자리(준비 자세)로 모임. 판정: 꽂힐 때마다 구 r55(오프셋 X30) 4프레임 7개, 트레일도 낙하마다. 스케일은 Control Rig Scale 키 → `ATerCooperativeBitActor::ApplyBitTransform`이 메시 스케일에 반영. 생성 스크립트 `Saved/CoopGen/pinrain.py`(TS=1/0.85로 키 시간·노티파이 시간 확대) |
| PinRainDense | 1.733초 | PinRain의 14타 버전(Align To Ground 켬, TestPatterns 전용, 마무리 방식 동일). 14/18/22/…/66f(4프레임 간격, a→b→c 반복, a·b 5번, c 4번). 비트 한 개의 주기 12프레임: 낙하 4f → 박힘 2f → 사라짐 1f → 이동 1f → 보잉 3f → 바로 다음 낙하. 꽂히는 자리 x 70~230, y -130~130 무작위, 낙하 높이·각도는 PinRain과 같음(seed 11, 직전 두 자리와 95cm 이상, 첫 a는 왼쪽·첫 b는 오른쪽). 판정: 꽂힐 때마다 구 r55 3프레임 14개, 트레일 낙하마다. 생성: `pinrain.py`의 IMP/BIT/PINS/YAW/END/SEQ/ANIM을 바꿔 `gen()` |
| ThrustTogether (구 RigSample) | 0.8초 | 세 비트가 각자 뒤로 당기며 칼끝을 찌를 방향에 정확히 조준(a 0–6f, b 0–10f, c 0–14f, 준비 자세의 세운 칼 유지) → 회전 없이 직선으로 찌르기(a·b는 서로 반대편으로 교차, c는 위에서 아래 앞으로). 판정: 비트별 본 추종 구(a·b r45, c r60) 8–16 / 12–20 / 16–24f |

기존 판정은 "공격 기준점에 고정된 범위 1회"를 그대로 옮긴 것이다(소켓 없음, 1프레임). 비트를 따라가는 판정으로 바꿀지는 패턴별로 다듬으면서 정한다. SpiralSweep은 삭제했다.

### 편집 흐름

> 동작을 만드는 기준·방법·검증은 [CooperativeAttackAnimation.ko.md](CooperativeAttackAnimation.ko.md)에 정리되어 있다.

```text
LS_CoopRig_* 에서 Control Rig 키 수정
  → A_Coop_* 자동 재굽기 (수동: Bake Animation Sequence에서 기존 에셋 선택)
  → AM_Coop_* 에서 판정 노티파이 구간·범위 조정 (판정 범위가 화면에 보임)
  → (애니 길이가 바뀌면) AM_Coop_* 재생성 후 DA_Coop_*.Animation 연결
```

- 판정과 동작이 다른 에셋에 있어서, 다시 구워도 판정은 건드려지지 않는다.
- 노티파이는 시간 기준이다. 동작 타이밍을 바꾸면 노티파이 구간도 옮긴다.
- 새 패턴: `LS_CoopRig_ThrustTogether` 등 기존 시퀀스를 복제 → 키잉 → 새 AnimSequence로 굽기 → 몽타주 생성(블렌드 0) → 노티파이 배치 → DA 생성 후 Animation 지정 → TestPatterns 추가.
  - 시퀀스를 복제하면 기존 애니 링크가 따라온다. 복제 직후 링크를 끊고(`SequencerTools.clear_linked_anim_sequences`) 새 애니로 구워야 원본 애니를 덮어쓰지 않는다.

### Ter Attack Area 노티파이 옵션

| 옵션 | 의미 |
|---|---|
| `SocketName` | 비우면 비트 리그 root(공격 기준점) 기준. `bit_a/b/c`면 해당 비트 기준 |
| `bFollowSocket` | 켜면 구간 동안 소켓을 따라가며 이전→현재 위치를 스윕한다. 끄면 시작 위치 고정 |
| `bRepeatHits`, `RehitInterval` | 켜면 구간 동안 같은 적을 `RehitInterval`(기본 0.25초)마다 다시 맞힐 수 있다. 노티파이마다 따로 센다. 끄면 구간당 한 번 |
| `CollisionProfile` | 협공은 `PlayerAttack`(Enemy Overlap, Player·Pawn Ignore). 비우면 `CollisionChannel` 사용 |
| `Shape`, `Radius`, `BoxSize`, `LocalOffset`, `LocalRotation` | 판정 모양·크기·위치 |

- 판정은 노티파이별로 따로 관리돼 구간이 겹쳐도 동시에 동작한다. 같은 노티파이 안에서만 같은 적 중복을 막는다.
### Ter Coop Follow Player 노티파이 옵션

구간 동안 공격 기준점이 플레이어를 따라간다. 시작 순간의 거리·방향을 유지하므로 튀지 않고, 구간이 끝나면 그 자리에 고정된다. 복귀는 이 노티파이와 상관없이 항상 플레이어를 따라온다.

| 옵션 | 의미 |
|---|---|
| `bFollowLocation` (기본 켬) | 플레이어 위치를 따라간다. |
| `bFollowRotation` (기본 끔) | 플레이어가 보는 방향도 따라 돈다. 끄면 구간 시작 순간 방향 유지 |
| `FollowSpeed` (기본 0) | 0이면 바로 붙어 따라가고, 값이 있으면 그 속도로 부드럽게 따라간다. |

- 협공 대미지: 맞은 적에게 `FTerCombatHitDispatcher`로 약공격 + `BaseDamage`(협공 BP, 기본 20) × 패턴 `DamageMultiplier`(기본 1). 플레이어 자신은 제외.

## 5. 조절할 값

모든 옵션에 한국어 툴팁이 있다.

| 위치 | 설정 | 의미 |
|---|---|---|
| `BP_CooperativeAttack` | `BitClass` | 비트 세 개로 생성할 액터 클래스(`BP_CoopBit`). 없으면 장치를 만들지 않는다. |
| | `BitRigMesh` | 비트 리그 메시(SK_CoopBits). 없으면 출격하지 않는다. |
| | `Cooldown`, `PreparationHoldDuration` | 쿨타임, 준비 자세 유지 시간 |
| | `PreparationFollowSpeed` | 장치 전체가 플레이어를 따라가는 속도 |
| | `ReturnToIdleDuration` | 준비 자세에서 막대로 합체하는 시간 |
| | `IdleOffset`, `HoverAmplitude` | 막대 대기 위치, 부유 폭 |
| | `bTestAllPlayerAttacks`, `bTestIgnoreCooldown`, `TestPatterns` | 테스트용. `bTestAllPlayerAttacks`가 켜져 있으면 장착된 협공 모듈 대신 테스트 패턴을 쓴다 |
| 협공 모듈 DA (`UTerCooperativeAttackModuleData`) | `BurstPatterns[0..3]`의 `MainPattern`, `FollowUpPatterns` | 1~4버스트의 본타·후속타별 협공 패턴(비우면 없음). 버스트 슬롯 강화 모듈이라 `NiagaraOverrides`도 함께 쓸 수 있음 |
| `BP_CoopBit` | `Mesh`, `Trail` 컴포넌트 | 메시·머티리얼·스케일, 트레일 이펙트·위치. `Trail`은 원본이라 직접 켜지지 않고, 트레일 구간마다 같은 에셋·배치의 사본을 Niagara 엔진 풀(AutoRelease)에서 꺼내 붙임. 구간이 끝나면 사본을 떼어 그 자리에서 꼬리가 사라지게 하고, 다 사라지면 풀로 돌아감(순간 이동해도 꼬리가 따라가지 않음). 사용자 파라미터 덮어쓰기는 사본에 복사되지 않으니 이펙트 에셋에서 설정 |
| `BP_CooperativeAttack` | `bShowTrailWhilePreparing` | 대기→준비로 모이는 동안(Preparing) 트레일을 켤지(기본 켬) |
| `AM_Coop_*` | `Ter Coop Trail` 노티파이 | 공격 중 트레일 구간. 대상 비트 bit_a/b/c 선택. 협공 액터가 매 프레임 '현재 재생 중인 몽타주의 현재 위치'가 구간 안인지로 판단해서(시작/끝 이벤트 미사용) 애니 전환·중단 때 이전 몽타주 구간이 섞이지 않는다. 노티파이가 없는 패턴은 공격 중 트레일 없음. 그 외 상태(준비 유지, 복귀, 합체 대기)는 꺼짐 |
| 패턴 DA | `Animation`, `PlayRate` | 공격 몽타주와 재생 속도(판정 시간도 같이 빨라진다) |
| | `OriginOffset` | 공격 기준점 |
| | `PreparationTransforms`, `PreparationDuration` | 준비 자세 3개, 준비 진입 시간 |
| | `ReturnDuration`, `ReturnAlphaCurve`, `ReturnArcCurve`, `BitReturns[].CurveOffset` | 복귀 |
| | `DamageMultiplier` | 협공 BP `BaseDamage`에 곱하는 배율(판정 한 번당) |

## 6. 결정 기록

| 결정 | 이유 / 비고 |
|---|---|
| 복귀는 스냅샷 대신 준비 자세로 보간 | 사용자 요청. 공격 위치 스냅샷 복귀가 어색했다. |
| 곡선 복귀는 B안 "곡선 섞기" | 직선 보간에 휘어짐 오프셋을 더하는 방식 |
| 모든 비트가 동시에 복귀 | 타이밍이 제각각이라 어색했다. 개별 StartTime을 없앴다. |
| 공격 후 딜레이는 애니메이션(시퀀스 끝 자세 유지 구간)으로 처리 | 코드 타이머 대신 연출 데이터로 조절 |
| 복귀는 ease in-out, 커브는 DA에서 편집 | 촐삭거리는 느낌 제거, 사용자가 직접 조절 |
| 모든 옵션에 한국어 툴팁 | 무엇을 조절하는지 알 수 있도록 |
| BodyOrbit은 플레이어 위치 추종 | 몸 주변 회전은 따라오는 게 자연스럽다. |
| 편집 방식은 시퀀스 + Control Rig로 만들고 애니메이션으로 굽는 하이브리드 | 판정·이펙트를 보면서 편집하고 기존 Notify를 쓰기 위해. 외부 툴 지식 없이 품질을 확보한다. |
| 기존 시퀀스는 스크립트로 Control Rig 시퀀스로 옮긴 뒤 삭제 | 처음엔 옮기지 않기로 했다가, 시퀀스 경로를 없애기 위해 변환하기로 변경. 편집 원본은 `LS_CoopRig_*`로 유지한다. |
| SpiralSweep 패턴 삭제 | 고쳐 쓰기 어려울 만큼 동작이 별로라 DA·시퀀스 모두 삭제(2026-10-22). |
| 판정·동작 분리를 위해 몽타주로 관리 | 노티파이는 몽타주에, 동작은 AnimSequence에 둔다. |
| 비트용 스켈레탈 메시는 에디터 안에서 생성 | Blender 없이 가능함을 확인했다. 본 이름은 `Bit0`이 자동 접미사로 바뀌는 문제 때문에 `bit_a/b/c`로 정했다. |
| 인게임 미리보기 후 이 방향으로 진행하기로 함 | PIE에서 플레이어에 샘플을 붙여 확인했다(임시 액터는 지웠다). |
| 런타임은 프록시 추종 구조 유지, 애니메이션 본만 프록시로 사용 | 변경 최소화. 몽타주 블렌드 아웃 / 준비 루프 애니는 쓰지 않는다. |
| AttackArea·AttackTrace 공통화는 보류, AttackArea만 먼저 개선 | 겹치는 부분(노티파이 전달, 활성 노티파이 관리, 중복 제거)이 작다. 협공 동작 확인 후 공용 헬퍼(AI Trace 포함) 검토. |
| 협공 판정은 콜리전 프리셋 `PlayerAttack` 사용 | 채널 하나로는 플레이어까지 걸린다. Notify에 프리셋 옵션을 추가했다(비우면 기존 동작). |
| 몽타주는 AnimBP 없이 단일 노드로 재생 | 엔진 단일 노드 인스턴스가 몽타주 재생·노티파이를 지원한다. 블렌드 인/아웃은 0으로 둔다(블렌드 아웃 중 기본 자세로 끌려가지 않도록). |
| 시퀀스 런타임 경로와 DA `Sequence`·`Hits` 제거 | 모든 패턴을 몽타주로 변환. 기존 판정은 같은 시간·위치·크기의 AttackArea 노티파이(1프레임)로 옮겼다. |
| 공격 중 플레이어 추종은 `Ter Coop Follow Player` 노티파이로 처리, DA `bFollowPlayerLocation` 제거 | 애니 구간별로 따라갈지 정할 수 있게. 추종 설정을 몽타주 한 곳에 모은다. |
| 준비 자세 벽 보정은 비트별 스프링암 방식 | 애니 자세는 유지하고 벽 쪽 비트만 당긴다. 공격 중에는 끈다. |
| 준비 자세를 공격 애니 첫 프레임과 분리 | ForwardFan·BodyOrbit처럼 시작 자세가 다른 패턴도 공격 후 공통 준비 자세로 돌아오게. 편집 원본 `LS_CoopRig_Prep`. |
| 준비 위치를 공격 기준점과 분리 | BodyOrbit처럼 공격 기준점이 플레이어 중심인 패턴 뒤에 준비 자세가 몸 뒤로 가던 문제. 준비는 BP `PreparationOriginOffset`, 공격은 DA `OriginOffset`. |
| 쿨타임은 협공 애니 종료 기준, 준비 유지 시간은 복귀 블렌드 종료 기준 | 출격 기준이면 모션이 쿨타임을 대부분 먹었다. 복귀 블렌드 끝 기준은 다음 협공이 늦게 느껴져 애니 끝으로 당겼고, 복귀 중 요청은 블렌드를 끊고 받는다. |
| 협공은 버스트 슬롯 강화 모듈 | 모션 DA의 `CooperativePattern`을 없애고, 버스트 슬롯 하나에 장착되는 협공 모듈이 패턴을 들게 했다. 모션은 협공을 모르고, 메시지에 모듈·후속타 순번만 실어 보내면 협공 액터가 고른다. |
| 귀환 동작은 애니에 넣지 않고 코드 블렌드에 맡김 (E) | 애니 안에서 돌아오면 그동안 플레이어 위치를 따라가지 못한다. 애니는 베기 궤적을 이어가다 끝나고, 블렌드가 플레이어 쪽 준비 자세로 돌려보낸다. |
| 회전형 판정은 비트에 붙인 노티파이 + 재피격 간격 옵션 | 큰 원 판정 대신 실제 비트 위치로 맞힌다. 별도 노티파이 클래스 대신 `bRepeatHits` 옵션으로 처리하고, 쿨타임은 노티파이별로 센다(그룹 공유는 넣지 않음). |
| 테스트 에셋 생성 도구 `TerCooperativeAttackEditorLibrary` 삭제 | 옛 시퀀스를 만들던 1회성 도구. 필요하면 git 이력에서 복구한다. |

## 6-1. 실험 중: 블렌드 기반 상태 전환 (2026-10-22)

자세는 블렌드, 위치는 루트 lerp로 처리하는 구조를 시험 중이다. 느낌이 별로면 이전 구조로 되돌린다(이전 소스 백업: `Saved/Backup_CoopBlend/CooperativeAttack`).

| 상태 | 자세 (비트 리그 본) | 리그 루트 |
|---|---|---|
| 합체 대기 | SK_CoopBits 기본 자세(막대) | `IdleFollow`→`IdleFloating` (무기 부유 기믹, 플레이어 소켓 추종) |
| 준비 | 공통 준비 자세 `A_CoopRig_Prep` 첫 프레임 (BP `PreparationPoseAnimation`, DA `PreparationPoseOverride`로 패턴별 교체 가능) | 준비 기준점 BP `PreparationOriginOffset`(기본 180,0,20), 플레이어 추종 (`PreparationFollowSpeed`) |
| 공격 | 공격 몽타주 | 출격 지점 고정 (Follow Player 노티파이 구간만 추종) |

- 합체↔준비: 비트마다 출발 월드 위치에서 목표 대형의 자기 자리로 직선 lerp(회전 포함), `PreparationDuration` / `ReturnToIdleDuration` 동안 SmoothStep. 목표는 매 프레임 플레이어를 따라 갱신된다. 기준점을 옮기며 섞으면 대형이 캐릭터 중심을 지나가서 바꿨다.
- 공격→준비: 끝 자세에서 첫 프레임 자세로, 출격 지점에서 현재 준비 위치로 `ReturnDuration` 동안 `ReturnAlphaCurve`로 함께 진행
- 출격: `AttackBlendInDuration`(BP 기본 0.1초, DA `bOverrideAttackBlendIn`으로 패턴별 지정) 동안 현재 자세에서 공격 애니로 섞임. 공격 후에는 항상 준비 자세로 돌아온다.
- 블렌드는 3개 본의 트랜스폼을 C++에서 섞는다(AnimBP 블렌드와 같은 계산). 비트별 휘어짐 복귀(`BitReturns`, `ReturnArcCurve`)와 `PreparationTransforms`, `IdleOffset`, `HoverAmplitude`는 제거했다.
- 합체 대기 설정: `IdleTargetSocketName`(플레이어 소켓, 없으면 루트), `IdleTargetTransform`, `IdleBitSpacing`(이웃 비트 간격, 기본 40cm=기준 자세), `IdleFollowSettings`, `IdleFloatingSettings`, `IdleAvoidanceRadius`(기본 65, 막대 끝까지 감쌈). 회피는 합체 대기 상태에서만 켠다.

### 준비 자세 벽 보정

- `bAvoidWalls`(기본 켬): 준비, 준비→합체 블렌드, 공격 후 복귀 블렌드 동안 비트마다 플레이어 몸 중심→비트 위치를 구(`WallProbeRadius` 15)로 스윕해, 벽이 있으면 벽 앞(`WallMargin` 5)으로 당긴다. 공격 애니 재생 중에는 적용하지 않는다(애니 그대로).
- 당길 때는 즉시, 벽에서 벗어나면 `WallRecoverSpeed`로 부드럽게 원래 자리로 돌아간다.
- 대상은 `WallObjectTypes`(기본 WorldStatic). 비용은 프레임당 스윕 3회.
- 합체 대기(막대)는 `IdleFollow`의 회피(`IdleAvoidanceRadius`)가 따로 담당한다.

## 7. 남은 작업

1. ~~빌드, 옛 시퀀스 삭제, DA 재저장~~ — 완료. 새 빌드에서 PIE 출격 확인
2. 사용자가 패턴별로 동작·판정 다듬기
3. Niagara 이펙트 노티파이 (사용할 이펙트 결정 필요)
4. `LS_CoopRig_*`의 PreviewPlayer 빈 애니메이션 트랙 정리
5. 버스트 슬롯 강화 모듈 연결, 공격 타입별 패턴 선택
6. (별도) AttackArea·AttackTrace·AI Trace 공용 헬퍼

## 8. 확인 항목

1. 각 패턴이 예전 시퀀스와 같은 궤적으로 움직이는지 (키 변환은 원본과 오차 0으로 확인함)
2. 판정 시점에 적이 맞고 플레이어는 맞지 않는지
3. 공격 후 약 0.2초 정지 후 세 비트가 동시에 부드럽게 복귀하는지
4. BodyOrbit 중 이동하면 위치는 따라오고 방향은 고정되는지
5. 준비 유지 2초 후 막대로 합체하는지, 쿨타임·출격 전 취소 동작

## 부록: 에디터 Python 메모

- Control Rig FK 컨트롤은 EulerTransform이다. `set_local_control_rig_euler_transform`을 쓴다.
- FK 컨트롤 값은 본 기준 위치에 더해진다. 본 위치 = 기준 위치(bit_a -40, bit_c +40) + 컨트롤 값.
- 채널 `add_key` / `get_time`의 기본 단위는 Display Rate 프레임이다. 서브프레임 키는 `MovieSceneTimeUnit.TICK_RESOLUTION`으로 옮긴다.
- 복제한 Control Rig 시퀀스는 Sequencer로 연 뒤에야 컨트롤 채널이 보인다.
- 스포너블 바인딩 굽기는 Sequencer를 연 상태에서 `ControlRigSequencerLibrary.export_anim_sequence_from_sequencer`. 연 직후 같은 호출에서는 실패할 수 있다.
- Python으로 BP CDO 값을 바꾸면 BP를 컴파일해야 PIE에 반영된다.
- Python 변수가 에셋을 잡고 있으면 삭제가 실패한다(에디터가 "in use" 경고).
