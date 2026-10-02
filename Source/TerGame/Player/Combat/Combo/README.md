# 콤보 공격 프로토타입

## 에디터 설정

컴파일 후 다음 콘텐츠를 설정한다. 기존 공격 시트와 `DT_Attack`은 이번 실행 경로에서 사용하지 않는다.

1. `Content/Ter/Player/Data`에 공격별 `TerAttackMotionData` DA를 만든다.
   각 DA에 Attack Type, Name, Description, Damage Multiplier, Poise Damage, Montage를 지정한다.
   `TerAttackMotionPreset` DA의 `Attack Motions` Map에 공격 DA를 연결한다.
   새 프리셋에는 Weak01/Weak02, Strong01/Strong02와 Burst 8개의 키가 기본으로 들어 있으며 값은 None이다.
   공격 조회는 Map 키를 사용한다. 모션 DA의 Attack Type은 해당 모션의 지정용 정보다.
   기존 프리셋의 약공·강공 참조는 로드할 때 Map으로 옮기며, Burst Map과 이전 enum 이름도 리다이렉트로 연결한다.
   컴파일 후 에디터를 다시 열고 기존 프리셋을 확인·저장한다. 기존 모션 DA의 Attack Type은 직접 지정한다.
2. `PS_Character`의 Class Defaults에서 `Spec` 구조체를 펼쳐 `Default Attack Preset`에 프리셋을 지정한다.
   기존 Spec DA와 PlayerState의 `Legacy Player Spec` 참조는 데이터 보존용으로 남아 있으며 공격에는 사용하지 않는다.
   기존 Spec DA의 Default 프리셋을 새 Spec에 직접 지정한다. 기존 `Legacy Attack Data`도 보존된다.
3. `Content/Ter/Player/Abilities`에 `TerGameplayAbility_Attack`을 부모로 하는 약공·강공 Blueprint를 만든다.
   각각 `Attack Input`을 `Weak`와 `Strong`으로 설정한다. 공격 실행 그래프는 C++가 담당한다.
4. `DA_AbilitySet_PlayerDefault`의 `Granted Gameplay Abilities`에 두 Ability를 등록한다.
   각각 실제 입력에 연결된 태그를 지정한다. 동일한 입력 태그를 가진 기존 Ability가 있다면 교체한다.
   입력 설정과 IMC에서 약공·강공이 좌·우클릭에 연결되어 있는지도 확인한다.
5. 각 Montage에 일반 Notify 세 개를 순서대로 배치한다.
   `Ter Combo Input Window`는 입력 예약 상태, `Ter Combo Transition`은 다음 공격 전환 가능 상태,
   `Ter Can Move`는 공격을 끝내고 콤보를 초기화하는 이동 가능 상태로 변경한다.
   예약 시작 시점은 Input Window Notify 위치로 지정하며, 40% 자동 기준은 사용하지 않는다.
   이전에 배치한 `Ter Combo Input Window` NotifyState는 제거한다. 기존 에셋의 로드를 위해
   클래스는 남겨 두었지만 예약 구간을 제어하지 않는다.
   이동 가능 상태로 돌아갈 위치에는 `Ter Can Move` Notify를 배치한다.
   마지막 타격과 Combo Transition보다 뒤에 배치하면, 다음 공격으로 연결하지 않았을 때
   남은 후딜을 끝까지 재생하지 않고 공격을 종료한다.
6. 기존 `Ter Attack Trace` NotifyState와 캐릭터의 AttackTraceComponent를 사용한다.
   무기 컴포넌트는 기존 `SetWeaponMesh`로 지정하며, `OnTraceHit`으로 타격을 확인한다.
   캐릭터에는 C++에서 ComboComponent가 추가되므로 같은 컴포넌트를 Blueprint에 중복 추가하지 않는다.

## 동작 규칙

PlayerState는 `FTerPlayerSpec` 구조체를 직접 소유하고 초기화할 때 Current 프리셋을 만든다.
Default Attack Preset은 원본 참조를 유지하며, Current Attack Preset은 프리셋과 각 공격 DA를 복제한다.
Montage 에셋 자체는 복제하지 않는다. Current의 Montage 참조와 수치를 수정해도 Default에는 반영되지 않는다.

런타임 Blueprint에서는 PlayerState의 `Get Attack Data`로 Current의 공격 DA를 가져와 값을 변경한다.
기존 Spec 객체를 대상으로 호출하던 노드는 PlayerState의 함수로 교체한다.
무기 장착 시 PlayerState의 `Set Current Attack Preset`에 무기의 프리셋을 전달하면 독립적인 Current 복사본으로 교체한다.
`Reset Current Attack Preset`은 Default에서 Current를 새로 복제한다. Default나 무기의 원본 DA를 직접 수정하지 않는다.
이번 변경에는 무기 장착 시스템 자체를 추가하지 않는다.

| 1타 입력 | 2타 입력 | 3타 입력 | Burst |
|---|---|---|---|
| 약 | 약 | 약 | Burst_WWW |
| 약 | 약 | 강 | Burst_WWS |
| 약 | 강 | 약 | Burst_WSW |
| 약 | 강 | 강 | Burst_WSS |
| 강 | 약 | 약 | Burst_SWW |
| 강 | 약 | 강 | Burst_SWS |
| 강 | 강 | 약 | Burst_SSW |
| 강 | 강 | 강 | Burst_SSS |

- 상태는 Attacking → InputBuffer → ComboTransition → CanMove로 진행한다.
  `Get Combo State`로 현재 상태를 확인할 수 있다.
- Attacking 상태에서는 입력을 무시한다. Input Window Notify 이후에는 마지막 입력을 예약한다.
- `Ter Combo Transition` 시점에 예약이 있으면 현재 공격을 정상 종료하고 다음 공격으로 연결한다.
  예약이 없으면 현재 공격을 계속하며, 이후 들어오는 입력은 즉시 연결한다.
- 전환 Notify 없이 Montage가 끝나면 예약과 콤보를 초기화한다.
- 조기 전환도 콤보 기록을 정상 진행한다. 이전 Trace를 종료한 뒤 다음 공격을 시작한다.
- `Ter Can Move`에 도달하면 이동 입력 유무와 관계없이 공격 Ability를 종료한다.
  콤보 기록·예약·타이머·Trace를 즉시 정리하며, Montage는 설정된 Blend Out으로 종료한다.
  이 Notify는 이동 입력 잠금 기능을 추가하지 않는다.
- 3타가 완료되면 기록을 초기화한다. Burst 중 예약한 입력은 새 콤보의 1타가 된다.
- 다음 공격으로 연결하지 않고 Montage가 정상 종료되면 즉시 CanMove 상태로 돌아가며 콤보를 초기화한다.
- 공격 취소·Montage 중단 시 콤보 기록과 예약을 초기화하고 Trace를 종료한다.
- 데이터 누락이나 Commit 실패로 시작하지 못한 공격은 기록을 진행시키지 않는다.
- `ResetCombo`는 기록·예약을 지운다. 진행 중인 공격의 종료 결과도 기록하지 않는다.
  Montage 자체를 중단하려면 공격 Ability도 취소해야 한다.

## 확인 항목

- 두 캐릭터의 Current 수치를 서로 다르게 수정해도 Default와 다른 캐릭터는 유지되는지 확인한다.
- 무기 프리셋으로 Current를 교체해도 원본 무기 DA와 Default가 변경되지 않는지 확인한다.
- `Reset Current Attack Preset`으로 기본 데이터가 복원되는지 확인한다.
- 자동화 테스트 `Ter.Combat.AttackMotionPresetIsolation`은 12개 공격 데이터의 복제와 원본 보존을 검사한다.
- `Ter.Combat.ComboStateTransitions`와 `Ter.Combat.ComboBurstPaths`는 상태별 입력 처리와 Burst 8개 경로를 검사한다.
- 8개 입력 조합이 각각 해당 Burst Montage를 실행하는지 확인한다.
- 같은 약공 Ability를 연속 예약하는 경우와 약공·강공을 교차 예약하는 경우를 확인한다.
- Input Window 이전 입력이 무시되고, 이후 약→강과 강→약 입력은 마지막 입력으로 예약되는지 확인한다.
- 예약이 있을 때 전환 Notify에서 연결되고, 예약이 없으면 현재 공격을 계속하는지 확인한다.
- 전환 Notify 이후 입력이 즉시 다음 공격으로 연결되는지 확인한다.
- 전환할 때 기존 Trace가 종료되고, 콤보 단계가 유지되는지 확인한다.
- 다음 공격으로 연결하지 않았을 때 Can Move에서 후딜이 종료되고, 다음 입력이 1타인지 확인한다.
- Can Move 이후 이전 예약이 실행되지 않고 Trace도 종료되는지 확인한다.
- 공격 취소 후 예약이 실행되지 않는지, 다음 입력이 1타부터 시작하는지 확인한다.
- 다음 공격으로 연결하지 않고 Montage가 종료되면 다음 입력이 1타부터 시작하는지 확인한다.
- Burst 이후 예약 입력이 새 콤보를 시작하는지 확인한다.

이번 Ability는 로컬 프로토타입용 `LocalOnly`다. 피해·강인도 수치는 데이터에 저장하지만
실제 Attribute 계산과 GameplayEffect 적용, 외부 Reset 메시지, 네트워크 동기화는 구현하지 않았다.
전환 Notify는 마지막 타격 이후, 자연스럽게 다음 공격으로 이어질 위치에 배치한다.
각 Montage의 Blend In / Blend Out으로 연결 느낌을 조절하며, Montage section 전환은 사용하지 않는다.
