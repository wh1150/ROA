# 공격 보조 시스템 — 협공

> 이전 구현 기록: Level Sequence와 큐브 기반의 협공 설명이다. 몽타주 기반 구조는 [협공 시스템](../CooperativeAttack.ko.md)을 참고한다. 본문은 당시 내용을 보존한다.

기준일: 2026-10-22. 버스트 모듈 연결 전, 모든 플레이어 공격에 반응하는 테스트용 기반이다.

## 구성 요약

논리적으로 하나인 협공 장치가 비트 세 개를 제어한다. 현재 비트는 큐브 메시이며, 평소에는 합쳐진 막대 형태로 플레이어 주변에 떠다닌다.

| 구성 | 역할 |
|---|---|
| 플레이어 `ATerCharacter` | `CooperativeAttackClass`로 지정한 협공 Blueprint를 생성하고 소유한다. |
| `BP_CooperativeAttack` | 비트 메시, 패턴 배열, 쿨타임, 대기 위치와 복귀 시간 등을 설정한다. |
| 기반 C++ `ATerCooperativeAttackActor` | 상태 전환, 공격 신호 수신, 패턴 순환, 시퀀스 연결, 범위 판정과 복귀를 처리한다. |
| 패턴 DataAsset `UTerCooperativeAttackPattern` | 준비 위치 세 개, 준비 시간, 공격 기준점, 사용할 시퀀스, 고정 대미지와 타격 목록을 보관한다. |
| Level Sequence | `Bit0`, `Bit1`, `Bit2` 태그로 연결된 실제 비트 세 개의 공격 궤적을 재생한다. |

```text
플레이어 공격 시작 신호
  → 다음 패턴 선택 및 준비 위치로 보간 (Preparing)
  → AttackTrace Notify의 공격 타이밍 신호
  → 플레이어 전방에 기준점을 고정하고 시퀀스 실행 (Attacking)
  → 패턴의 타격 시간에 구·박스 범위 판정
  → 시퀀스 종료 후 현재 플레이어 대기 위치로 보간 (Returning)
  → 막대 형태로 합체하고 부유 (Idle)
```

준비 완료 전에도 타이밍 신호가 오면 즉시 공격한다. 준비와 복귀는 C++ Transform 보간으로, 공격 궤적은 시퀀스로 처리한다. 타격 판정은 비트 메시의 실제 충돌과 별도로 공격 기준점에 배치한다.

현재 설정은 `TestPatterns`의 **교차 베기 → 삼중 찌르기 → 내려찍기 → 나선 베기** 순환이며, 출격 성공 시에만 다음 패턴으로 넘어간다. 쿨타임은 출격부터 **1초**이고, 공격 중 들어오는 요청은 무시한다. 쿨타임 무시 요청도 진행 중인 공격을 대체하지 않는다.

범위 안의 `Enemy` 대상 모두에게 약공격 분류와 패턴의 고정 대미지(기본 20)를 전달한다. 동일 타격에서 같은 적은 한 번만 맞는다. 출격 전 플레이어 공격이 취소되면 복귀하지만, 이미 출격한 협공은 끝까지 실행한다.

설정 에셋은 `/Game/Ter/Player/Combat/CooperativeAttack` 아래에 있다. 버스트 슬롯 강화 모듈 연결, 공격 타입·수치에 따른 패턴 선택, 협공 이펙트 Notify 제어와 시퀀스 간 크로스페이드는 아직 구현하지 않았다.

## 동작

큐브 세 개가 합쳐진 막대 형태로 부유한다. 플레이어 공격 시작 시 패턴별 준비 위치로 이동하고, 기존 `AttackTrace` Notify의 타이밍 신호에서 시퀀스를 실행한다. 준비가 끝나지 않았어도 시퀀스의 첫 자세로 바로 진입한다.

출격 순간 플레이어의 보이는 전방 방향과 패턴의 `OriginOffset`으로 기준점을 확정한다. 출격 후에는 플레이어의 이동·회전에 끌려가지 않는다. 시퀀스 종료 후 현재 위치에서 움직이는 플레이어의 대기 위치로 복귀해 다시 합체한다.

이미 출격한 협공은 플레이어의 공격 취소로 중단하지 않는다. 출격 전 플레이어 공격이 끝나면 준비 상태만 복귀시킨다. 협공 공격 중 요청은 무시하고 예약하지 않는다. 플레이어 제거 시 장치와 세 비트, 시퀀스 재생 Actor도 정리한다.

## 초기 설정

새 C++ 클래스가 에디터에 반영된 뒤 아래 에디터 함수를 한 번 호출한다. 이 함수는 C++ 빌드를 실행하지 않는다.

```python
import unreal

player = unreal.load_asset('/Game/Ter/Player/BP_PlayerCharacter')
result = unreal.TerCooperativeAttackEditorLibrary.create_cooperative_attack_test_assets(player)
print(result)  # 성공: 빈 문자열, 실패: None
```

Editor Utility Blueprint에서도 `Create Cooperative Attack Test Assets`를 호출할 수 있다. Blueprint 호출은 실패 이유를 `OutError`로 반환한다.

생성 경로는 `/Game/Ter/Player/Combat/CooperativeAttack`이다. 교차 베기, 삼중 찌르기, 내려찍기, 나선 베기의 패턴 DataAsset 네 개와 Level Sequence 네 개를 생성한다. 기존에 저장된 동일 경로의 패턴·시퀀스는 수정하지 않는다. `ATerCooperativeAttackActor` 기반의 `BP_CooperativeAttack`을 생성하거나 불러와 `TestPatterns`에 네 패턴을 순서대로 지정하고, `BitMesh`는 엔진 Cube, `Cooldown`은 1초로 설정한다. 플레이어 Blueprint에는 `CooperativeAttackClass`로 해당 Blueprint 클래스를 연결한다. 이 설정 함수를 다시 실행하면 협공 Blueprint의 위 설정을 다시 지정한다.

플레이어가 BeginPlay에서 지정된 Blueprint 클래스의 협공 장치를 생성한다. 이동·판정·순환 로직은 C++에 있고 Blueprint는 설정을 보관한다. `CooperativeAttackClass`를 비우면 협공 장치를 생성하지 않는다.

단일 패턴 설정에서 전환한 뒤에는 사용자가 컴파일하고 에디터를 다시 연 후 위 설정 함수를 실행해야 한다. 이전 `CooperativeAttackTestPattern`과 `CooperativeAttackMesh` 값은 새 구조로 자동 이전하지 않는다.

## 조절할 값

| 위치 | 설정 |
|---|---|
| 플레이어 Blueprint | 생성할 `CooperativeAttackClass` |
| `BP_CooperativeAttack` Class Defaults | `TestPatterns` 배열, `BitMesh`, `Cooldown`, `bTestIgnoreCooldown`, `bTestAllPlayerAttacks` |
| 패턴 DataAsset | 준비 Transform 세 개, 준비 시간, 시퀀스, 기준점 오프셋, 고정 대미지, 타격 목록 |
| Level Sequence | 세 비트의 위치·회전·스케일 키 |

기본값은 쿨타임 1초, 고정 대미지 20, 준비 시간 0.15초, 복귀 시간 0.25초다. 테스트 연결은 `TestPatterns` 배열 순서대로 협공을 실행하고 마지막 다음에는 첫 패턴으로 돌아간다. 실제 출격에 성공한 경우에만 다음 인덱스로 진행한다. 쿨타임·공격 중 거절 및 준비 취소는 순서를 소비하지 않는다. 배열이 비어 있으면 테스트 협공을 요청하지 않는다. 유효하지 않은 항목은 자동으로 건너뛰지 않으므로 유효한 패턴만 넣는다.

## 시퀀스 작성

- 바인딩 태그 `Bit0`, `Bit1`, `Bit2`를 유지한다. 이름과 별개인 바인딩 태그가 런타임 연결에 사용된다.
- Transform Track은 Absolute 기준이다. 런타임의 Transform Origin이 플레이어 전방으로 옮겨 준다.
- 첫 키를 패턴의 준비 자세와 맞춘다. 준비 중 발동하면 첫 키로 바로 이동하는 것은 현재 의도된 동작이다.
- 테스트 큐브 스케일은 `(0.4, 0.12, 0.12)`다. 준비 Transform의 스케일은 여기에 곱해진다.
- 공격 종료 상태를 유지한 뒤 복귀한다. 시퀀스 간 동시 크로스페이드는 구현하지 않았다.
- 큐브 템플릿은 편집 미리보기용이다. 게임에서는 실제 비트로 바인딩을 교체하고 템플릿 큐브는 생성하지 않는다.

## 판정과 요청

타격 목록의 `Time`은 시퀀스 재생 시작부터의 초 단위 시간이다. 각 타격의 구·박스 위치와 회전은 공격 기준점에 대한 상대값이다. `BoxSize`는 전체 크기다.

기존 `Enemy` Object Type에 속한 범위 내 적 모두에게 `FTerCombatHitDispatcher`로 약공격 분류와 고정 대미지를 전달한다. 공통 공격력 배율과 Poise 대미지는 추가하지 않았다. 최종 피해는 기존 방어·피해 수신 규칙을 따른다.

같은 타격에서 여러 콜리전이 겹친 적은 한 번만 처리한다. 다른 타격 항목은 같은 적을 다시 맞힐 수 있다. 프레임이 타격 시점을 건너뛰어도 한 번 실행한다.

```text
PrepareAttack(Pattern, bIgnoreCooldown) → 준비
RequestAttack(Pattern, bIgnoreCooldown) → 즉시 출격
GetCooldownRemaining()                → 남은 쿨타임 조회
```

쿨타임은 출격 시점부터 계산한다. 무시 요청은 현재 쿨타임 검사만 생략하고 출격 시 쿨타임을 다시 시작한다. 공격 중에는 무시 요청도 거절한다. 복귀 중에는 쿨타임 조건을 만족하면 새 요청을 받는다.

테스트 연결은 공격 시작에서 준비가 승인된 경우에만 그 공격의 첫 타이밍 신호를 소비한다. 다단 공격의 여러 Notify가 협공을 중복 발동시키지 않는다. `AttackTrace` Notify가 없는 애니메이션은 이 테스트 경로에서 출격하지 않는다.
