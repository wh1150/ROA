# 공격 VFX DA·스크래치 설정

기준일: 2026-11-09. 현재 C++ 기준이다. 공격·피격의 관리 위치와 장갑 오버라이드는 [공격·피격 VFX 프로필](../../VFX/HitProfiles.ko.md)을 참고한다.

## 구성과 설정 위치

- DA 클래스: `UTerAttackVFXProfile`.
- 무기 기본값: 무기 BP의 `AttackHitVFX → Attack VFX Profile` (`Profile`).
- 플레이어 예비값: `UTerPlayerAttackComponent.DefaultAttackVFXProfile`. 무기 Profile이 없을 때만 사용한다.
- 보스·Walker 기본값: 해당 캐릭터의 `AttackHitVFX.Profile`.
- 공격별 설정: 공격 Notify의 `Hit VFX.Mode`, `EffectTag`, `OverrideProfile`, `InlineEffect`.

DA의 `Default Effect`와 태그별 `Effects`는 `Attack Effect`와 `Scratch Effect` 설정을 가진다.

| 항목 | 내용 |
|---|---|
| Attack Effect | System, Offset(위치·회전·크기), 대상 컴포넌트 부착 여부 |
| Scratch Effect → System | 연속 접촉 스크래치를 재생할 Niagara |
| Scratch Effect → Attach to Target | 켜면 대상 컴포넌트/본을 따라감. 끄면 최초 접촉 지점의 월드 위치·회전에 생성 |
| Scratch Effect → Direction | 공격자 로컬 방향. `(0,0,0)`이면 최초 접촉 샘플의 검 이동 방향 |

피격 효과는 이 DA에 넣지 않는다. 대상 `DamageReceiverComponent.HitVFXProfile`에서 같은 EffectTag로 별도 선택한다. 구형 `Receive Effect`는 제거했다. `Role` 선택이나 `ReceivedHitVFX` 컴포넌트도 사용하지 않는다.

## 모드와 선택 순서

| Mode | 동작 |
|---|---|
| Weapon Default | 기본 DA의 정확히 일치하는 태그 항목 → 그 DA의 기본 효과 |
| Preset | 오버라이드 DA의 정확히 일치하는 태그 항목 → 오버라이드 기본 효과 → 기본 DA의 기본 효과 |
| Inline Override | Notify에 작성한 공격·스크래치 묶음을 그대로 사용 |

플레이어의 기본 DA는 무기 Profile이 우선이며, 없을 때만 예비 DA를 사용한다. 무기 DA를 선택한 뒤 그 내용이 비어 있다고 플레이어 예비 DA를 다시 찾지는 않는다. 공격 요청에 기본 DA가 없는 비플레이어 공격은 공격자 컴포넌트의 Profile을 사용할 수 있다.

Preset에서 Override Profile이 비어 있으면 기본 DA의 태그와 기본 효과를 선택한다. Override DA가 있으면 기본 DA의 태그 항목을 다시 검색하지 않는다. 부모 태그는 검색하지 않는다.

선택한 항목은 통째로 사용한다. 빈 개별 필드를 다른 DA에서 보충하지 않는다. 정확히 일치하는 항목이 있으면 모든 System이 비어 있어도 그 항목으로 종료한다. `Default Effect`의 Attack System과 Scratch System이 모두 비어 있으면 기본 설정이 없는 것으로 처리한다. 선택할 항목이 없으면 공격 측 효과를 생성하지 않는다.

Inline Override는 공격 DA 선택에 태그를 사용하지 않지만, **대상 피격 효과는 여전히 EffectTag로 선택**한다. 빈 Inline Override만으로 대상의 피격 효과까지 꺼지지는 않는다. `Ter.VFX.Hit.None`을 지정하면 인라인 설정이 있더라도 공격 측 효과·스크래치와 대상 피격 VFX를 끈다.

## 스크래치의 접촉 길이 전달

스크래치는 현재 플레이어 `WeaponTrace` 판정에서 처리한다. Box/Sphere나 AI 판정에 같은 처리가 자동 적용되지는 않는다.

1. 공격 결과가 유효한 접촉으로 확인되면 기존 검 Sweep 결과를 사용한다. VFX를 위한 추가 충돌 검사는 하지 않는다.
2. 충돌 컴포넌트별 검 샘플 하나를 선택하고, 같은 샘플의 연속 접촉을 누적한다.
3. 대상 컴포넌트/본의 로컬 접촉 위치 차이를 월드 길이로 환산한다. 대상과 함께 움직인 같은 접촉점은 길이에 더하지 않는다.
4. 길이가 생기면 시스템을 만들고, 최초 활성화 전에 길이와 접촉 상태를 전달한다. 이후 길이가 달라질 때만 갱신한다.
5. 접촉 이탈·공격 종료 시 접촉 상태를 false로 전달하고 다음 tick에 Deactivate한다. 남은 입자의 종료 방식은 Niagara 수명 설정에 따른다.

| 파라미터 | 타입 | 전달 값 |
|---|---|---|
| `User.ScratchLength` | Float | 누적 긁기 길이(cm) |
| `User.ContactActive` | Bool | 접촉 유지 true, 종료 false |

이 값은 C++의 스크래치 전용 생성 경로가 전달한다. 순간 Attack Effect나 모든 Niagara가 자동으로 사용하는 공통 파라미터는 아니다. 고정 길이의 순간 검선에는 이를 연결할 필요가 없다.

길이는 샘플 간 이동량의 근사치이며, 몬스터의 실제 두께나 곡면 길이를 측정하지 않는다. 단일 접촉으로 누적 길이가 없으면 스크래치는 생성되지 않는다. 접촉 시작 위치·방향으로 만드는 직선이며, 표면을 따라 휘는 Ribbon은 아니다.

## 에디터 연결 순서

1. 무기 또는 공격자 컴포넌트에 Attack VFX Profile을 지정한다.
2. DA의 `Effects` 또는 `Default Effect`에 Attack Effect와 필요한 Scratch Effect를 설정한다.
3. 공격 Notify에서 Mode와 EffectTag를 지정한다. 공격별 DA를 쓰려면 Preset, 직접 작성하려면 Inline Override를 선택한다.
4. 대상의 Damage Receiver에는 별도의 Hit VFX Profile을 지정한다.
5. 스크래치를 쓸 때는 해당 Niagara가 위 두 파라미터를 실제로 소비하도록 구성한다.

기존 에셋의 이름이나 경로는 이 문서 갱신에서 변경하지 않았다. 초기 구축용 스크립트를 현재 BP에 다시 실행하기보다 현재 사용 중인 무기·Notify·DA의 지정값을 직접 확인한다. 구형 클래스명과 예비 프로필명에는 Core Redirect가 남아 있지만, 제거된 레거시 효과 필드의 내용은 새 효과로 자동 이관되지 않는다.

## 확인 범위

태그·기본값·인라인 선택, Scratch Effect 디테일 그룹, 부착 분기와 길이 전달을 현재 C++에서 확인했다. 이번 문서 갱신에서는 코드·uasset을 수정하지 않았고 빌드·자동화 테스트·실제 공격 테스트를 실행하지 않았다. 스크래치별 모양과 페이드는 선택한 Niagara에서 확인해야 한다.
