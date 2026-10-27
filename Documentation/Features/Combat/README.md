# 플레이어 전투 시스템 요약

## 문서 목록

- 공격: [데이터·실행 상태 구조](Attack/AttackStructRefactor.ko.md), [콤보·차지 안내](Attack/Combo_And_Charge_Guide.ko.md)
- [공격 속도 테스트](Attack/AttackSpeedTest.ko.md)
- 차지: [기획](Attack/Charge_Attack_Design_Draft.ko.md), [구현·테스트](Attack/Charge_Attack_Implementation_Design.ko.md), [홀드 입력 검토](Attack/Charge_Attack_Hold_Input_Notes.ko.md)
- [가드](Guard/Guard.ko.md)
- 버스트: [슬롯 강화 모듈](BurstUpgradeModule/BurstSlotUpgradeModule.ko.md), [강화·협공 요구사항 기록](BurstUpgradeModule/CombatUpgradeRequirements.ko.md)
- 협공: [시스템](CooperativeAttack/CooperativeAttack.ko.md), [애니메이션 제작](CooperativeAttack/CooperativeAttackAnimation.ko.md), [비트 모델](CooperativeAttack/CoopBitsModel.ko.md)
- [검기](SwordWave/SwordWave.ko.md)

아래는 기존 문서의 기준일 당시 시스템 요약이다. 상세 문서 역시 각 기준일과 기획·구현 구분을 확인한다.

2026-10-21 · `refact/sword-decal` 소스 기준. 플레이어의 공격·콤보·가드와 데이터 구성만 정리한다.

## 공격과 콤보

- 약공격은 최대 4타까지 이어진다. 각 타의 모션과 재생 속도 배율은 공격 프리셋에서 지정한다.
- 강공격 키는 버스트 입력이다. 직전 약공격 타수에 따라 프리셋의 버스트를 선택한다.
- 콤보 없이 강공격을 누르면 기본 강공격 슬롯 `StrongAttack`을 사용한다. 기획상 이것도 버스트로 취급한다.
- 버스트 이후 또는 약공격 4타 다음 약공격은 1타부터 시작한다. 실제 연결 시점은 입력·전환 구간을 따른다.
- 입력 대기 시간이 끝나거나 공격이 취소되면 콤보가 초기화된다.

| 입력 | 선택 데이터 |
|---|---|
| 약 → 약 → 약 → 약 | `WeakAttack1~4` |
| 약 → 강 | `BurstAttack1` |
| 약약 → 강 | `BurstAttack2` |
| 약약약 → 강 | `BurstAttack3` |
| 약약약약 → 강 | `BurstAttack4` |
| 강 단독 | `StrongAttack` |

다음 입력의 예약은 `PreInput`, 다음 공격 연결은 `Transition`, 이동 허용은 `CanMove` 애니메이션 구간으로 제어한다. 콤보 유지 유예는 Combo Component의 `ComboGraceTime`으로 조절한다.

## 버스트 진행 방식

| BurstType | 동작 |
|---|---|
| `Normal` | 지정한 공격 모션을 실행한다. 기본값이다. |
| `FollowUp` | 강공격 추가 입력으로 `FollowUpList`의 공격을 순서대로 실행한다. |
| `Charge` | 키를 누르는 동안 차지하고, 놓을 때 공격한다. 현재는 기본 강공격 슬롯에서 사용한다. |

- FollowUp은 루트 공격의 목록만 사용한다. 연결된 공격 내부의 FollowUp 목록을 다시 따라가지 않는다.
- 차지를 일찍 놓으면 루트 공격을 실행한다. 완충 후 놓으면 `ChargeAttack`을 실행한다.
- 완충만으로 자동 공격하지 않는다. 차지 시작·유지 모션은 별도 차지 모션 DA에서 관리한다.
- 연결된 완충 공격의 차지·FollowUp 설정은 추가 실행하지 않는다.

## 무기와 가드

- 버스트 사용 무기는 모션 DA의 `AttackTag`에서 `Katana` 또는 `GreatSword` 상위 태그로 결정한다.
- 무기 부착 소켓은 모션 데이터의 `ActionSocketName`으로 지정한다. 차지 중에는 차지 모션 DA의 `SocketName`을 사용한다.
- 장착 소켓은 `PresentationMesh` 태그가 붙은 표시용 메시를 우선 조회하므로 Live Retarget 캐릭터를 지원한다. 해당 소켓이 없으면 기본 캐릭터 메시를 확인한다.
- 가드는 마지막 공격 무기와 관계없이 카타나만 사용한다. 카타나 또는 유효한 가드 데이터가 없으면 가드할 수 없다.
- 가드 시작·종료, 일반 피격·퍼펙트 가드 모션과 판정 시간은 `TerGuardMotionData`에서 관리한다.
- 가드 충격에 따른 밀림 거리·최소/최대 시간·이동 커브·반응 모션 속도를 조절할 수 있다.

## 시트와 DA

시트가 원본 데이터이며, 각 로더가 DA와 결과 DataTable을 생성·갱신한다. `RowName`으로 데이터를 연결한다.

| 시트 | DA | 주요 데이터 |
|---|---|---|
| Root | `TerAttackMotionData` | 이름·설명, 몽타주, 공격/버스트 타입, 무기 태그, 소켓, 피해·자세 배율, 피격 반응 단계 |
| Charge | `TerAttackChargeData` | `ChargeDuration`, `ChargeMotion`, `ChargeAttack` |
| Charge Motion | `TerChargeMotionData` | `SocketName`, `StartMotion`, `LoopMotion` |
| FollowUp | `TerAttackFollowUpData` | 순서대로 실행할 `FollowUpList` |

- Charge·FollowUp 시트의 `RowName`은 설정을 연결할 Root 공격 ID와 동일하게 사용한다.
- FollowUp 목록은 `공격ID, 공격ID`처럼 쉼표로 구분한다.
- 최초 가져오기는 Root → Charge Motion → Charge 순서다. FollowUp은 Root 이후에 실행한다. 각 로더는 독립 실행한다.
- `ReactionStage`는 `None`, `Light`, `Middle`/`Medium`, `Heavy`를 지원한다. 빈칸은 `Light`이며, `None`은 명시적으로 반응 없음을 뜻한다.
- 모션 분류 태그는 `Ter.Item.Equipment.Katana.Attack`, `Ter.Item.Equipment.Katana.Burst`, `Ter.Item.Equipment.GreatSword.Burst`를 사용한다.
- 콤보 순서는 프리셋에서 지정한다. 코드 내부의 숫자 슬롯 태그는 유지되지만, 시트의 모션 분류 태그에는 순서를 넣지 않는다.
