# 버스트 슬롯 강화 모듈

기준일: 2026-10-22. 확정한 기획, 현재 구현, 이후 검토할 내용을 구분한다.

## 목적

버스트별 슬롯에 모듈을 장착해 해당 버스트를 강화한다. 수치 강화뿐 아니라 검기 사출, 여러 비트의 협공 등 공격 방식의 확장도 목표로 한다. 슬롯 기반을 먼저 만들고 실제 강화 효과는 순차적으로 추가한다.

## 장착 규칙

- 버스트별로 독립된 슬롯이 있고, 슬롯당 모듈 한 개를 장착한다.
- 기존 모듈을 다른 모듈로 교체할 수 있다. 영구적인 일회성 강화가 아니다.
- 동일한 모듈 DataAsset을 여러 슬롯에서 참조할 수 있다. 인벤토리 수량 제한은 현재 없다.
- 전투 중에는 교체하지 않는 기획이지만, 현재 장착 함수에는 전투 상태 제한을 넣지 않는다.
- 슬롯은 기존 버스트의 `AttackTag`로 식별한다. 애니메이션 에셋 주소로 식별하지 않는다.
- 애니메이션의 0~4 구분값에 따른 모듈 호환 제한은 보류한다. 2~3을 함께 취급하더라도 슬롯을 공유한다는 의미는 아니다.

## 현재 구현

| 구성 | 역할 |
|---|---|
| `UTerBurstSlotUpgradeModuleData` | 모듈 이름, 설명, `NiagaraOverrides` 정의 |
| `FTerPlayerSpec` | 버스트 태그별 장착 모듈 보관 |
| `ATerPlayerState` | Blueprint에서 장착·교체·조회할 함수 제공 |
| `UTerGameplayAbility_Attack` | 버스트 실행 시 장착 모듈을 확정하고 공격 종료 시 참조 해제 |
| `UTerAnimNotify_BurstNiagara` | 기본 Niagara 또는 모듈의 교체 Niagara 재생 |

장착·조회 함수는 `TryEquipBurstSlotUpgradeModule`, `GetEquippedBurstSlotUpgradeModule`이다. 장착 대상은 현재 공격 프리셋에 설정된 `AttackType = Burst` 공격이어야 한다. 잘못된 대상이나 유효하지 않은 모듈은 실패 사유를 반환하며 기존 장착 상태를 유지한다.

장착 상태는 공유 공격 DataAsset과 분리되어 있고 공격 프리셋 재구성 후에도 유지된다. 저장·불러오기, 인벤토리 연동, 전용 UI, 해제 기능은 현재 범위에 포함하지 않는다.

## 이펙트 교체와 미리보기

몽타주는 이펙트의 타이밍·소켓·위치·회전·스케일을 유지한다. 커스텀 Notify는 실행 중인 버스트의 모듈에서 재생할 이펙트를 선택한다.

```text
버스트 실행 → 슬롯 모듈 확정 → 몽타주 Notify 실행
  ├─ 유효한 Niagara 교체 설정 있음 → 교체 이펙트 재생
  └─ 교체 설정 없음 → Notify의 기본 이펙트 재생
```

- `NiagaraOverrides`는 `기본 Niagara System → 교체 Niagara System` 매핑이다. 같은 기본 에셋을 사용하는 Notify는 같은 모듈에서 동일하게 교체된다.
- 현재는 이펙트 에셋만 교체한다. 모듈별 위치·회전·스케일 보정은 구현하지 않았다.
- `PreviewModule`은 애니메이션·몽타주 에디터 전용이다. 비워두면 기본 이펙트, 지정하면 해당 모듈의 교체 이펙트를 확인한다. 실제 슬롯 장착에는 영향을 주지 않는다.
- 게임 실행 중에는 `PreviewModule` 대신 실제 버스트 실행 시 확정한 모듈을 사용한다.
- 현재 Notify는 기본 `Play Niagara Particle Effect`에 대응하는 순간 재생형이며, 루프 이펙트와 구간형 NotifyState는 별도 대응이 필요하다.

`/Game/Ter/Player/TestAnims/Montages` 하위에서 30개 몽타주의 기본 Niagara Notify 54개를 교체·저장했다. 차지 전용 커스텀 Notify 4개는 유지했다. 교체 전후 이벤트 설정과 Niagara 설정을 비교했으며, 실제 재생 화면과 모듈별 연출은 별도 확인이 필요하다.

## 이후 강화 효과의 구현 방향

아래는 효과별 구현 방향이다. 검기 사출과 비트 협공은 모듈 장착 조건과 분리한 테스트 기반이 있으며, 나머지 효과는 아직 구현하지 않았다.

| 효과                   | 적용 방향                                          |
| -------------------- | ---------------------------------------------- |
| 특정 버스트의 공격력 강화       | 해당 공격의 대미지 배율에 모듈 배율을 반영. 플레이어 공통 공격력은 변경하지 않음 |
| 일정 시간 유지되는 버프·명중 디버프 | 대상과 적용 시점에 맞춰 GameplayEffect 사용                |
| 검기 사출                | 검기 모듈 아이템이 부여한 패시브 GA가 해당 버스트의 검기 Notify 요청만 처리. 새 모듈·아이템 에셋 연결과 런타임 검증 필요. [사용 가이드](../SwordWave/SwordWave.ko.md) |
| 이기어검 협공              | 논리적인 장치 하나가 여러 비트를 제어하고 플레이어의 공격 대상에 협공        |

예를 들어 2번 슬롯의 대미지 강화는 해당 버스트 태그로 장착 모듈을 조회해 `기존 공격 배율 × 모듈 배율`로 계산한다. 차지·후속타까지 같은 강화를 적용할지는 효과 구현 전에 확정한다.

비트 협공은 모듈과 분리한 테스트 기반을 작성했다. 현재는 플레이어 전방을 기준으로 실행한다. 설정과 확인 순서는 `Documentation/Features/Combat/CooperativeAttack/CooperativeAttack.ko.md`를 참고한다. 다음은 장기적인 구성 방향이다.

- 대기: 플레이어 주변에서 부유.
- 준비: 지정된 상대 위치에 여러 비트를 정렬.
- 공격: Level Sequence에서 여러 비트의 합동 안무 작성. 구·박스 판정은 연출과 별도로 지정.
- 복귀·전환: 실제 현재 위치에서 대기·다음 준비 자세로 보간.
- 이벤트: Sequencer Event Track과 Niagara 트랙으로 연출 타이밍 제어.

## 공격 취소 대응 — 추후 구현

공격에서 생성한 이펙트를 공격 실행 단위로 관리하고, 취소 시 선택적으로 종료하는 방향이다. 새 파티클 생성만 멈추는 자연 종료와 기존 파티클도 제거하는 즉시 종료를 구분한다.

이미 발생한 명중 효과와 지속 중인 공격 연출은 종료 정책을 따로 정한다. 컴포넌트 추적 정보는 공유 Notify 객체에 보관하지 않는다. 현재 취소 연동과 관련 옵션은 구현하지 않았다.

## 간단한 확인 순서

1. 모듈 DataAsset을 만들고 `NiagaraOverrides`에 기본·교체 이펙트를 지정한다.
2. 몽타주의 `Ter Burst Niagara`에서 `PreviewModule`을 지정해 타이밍과 배치를 확인한다.
3. PlayerState의 장착 함수에 버스트 태그와 모듈을 전달하고 조회 결과를 확인한다.
4. 게임에서 해당 버스트의 이펙트가 교체되고, 모듈이 없는 다른 슬롯은 기존 이펙트를 사용하는지 확인한다.

## 관련 코드

- `Source/TerGame/Player/Combat/Data/TerBurstSlotUpgradeModuleData.h`
- `Source/TerGame/Player/Combat/Data/TerPlayerSpec.h`, `.cpp`
- `Source/TerGame/Player/TerPlayerState.h`, `.cpp`
- `Source/TerGame/Player/Combat/Abilities/TerGameplayAbility_Attack.h`, `.cpp`
- `Source/TerGame/Player/Animation/TerAnimNotify_BurstNiagara.h`, `.cpp`
- `Source/TerEditor/Player/Animation/TerBurstNiagaraNotifyEditorLibrary.h`, `.cpp`
