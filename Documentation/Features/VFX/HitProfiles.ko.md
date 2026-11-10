# 공격·피격 VFX 프로필

기준일: 2026-11-09. 현재 C++와 에디터에서 확인한 설정을 기준으로 작성했다. 이번 문서 갱신에서는 코드·uasset을 변경하거나 빌드·PIE 테스트를 실행하지 않았다.

## 관리 위치

| 용도 | DA 클래스 | 설정 위치 |
|---|---|---|
| 플레이어 공격 효과·스크래치 | `UTerAttackVFXProfile` | 무기 `AttackHitVFX`의 `Attack VFX Profile` (`Profile`), 공격 Notify의 `OverrideProfile` |
| 무기 프로필이 없을 때의 예비 설정 | `UTerAttackVFXProfile` | 플레이어 공격 컴포넌트 `DefaultAttackVFXProfile` |
| 보스·Walker의 공격 효과 | `UTerAttackVFXProfile` | 해당 캐릭터의 `AttackHitVFX.Profile` |
| 플레이어·몬스터의 피격 효과 | `UTerHitEffectProfile` | `DamageReceiverComponent.HitVFXProfile` |
| 장갑 공통 피격 효과 | `UTerHitEffectProfile` | Armor 컴포넌트의 `ArmorHitVFXProfile` |
| 장갑 개별 피격 효과 | `UTerHitEffectProfile` | `ArmorEntries` 각 항목의 `HitVFXOverrideProfile` |

`UTerHitEffectProfile`은 에디터에서 **Hit VFX Profile**로 표시된다. `UTerHitVFXComponent`는 공격 프로필을 사용하는 컴포넌트이며, `Role` 선택 없이 동작한다. 구형 `ReceivedHitVFX` 컴포넌트 생성은 플레이어·보스·Walker에서 제거했다. 피격 DA는 이 컴포넌트가 아니라 Damage Receiver에 지정한다.

공격 DA의 모드와 선택 순서, 스크래치 설정은 [공격 VFX DA·스크래치 설정](../Combat/Attack/HitVFXProfiles.ko.md)을 참고한다.

## 같은 EffectTag로 공격·피격 선택

공격 요청의 `HitVFX.EffectTag`를 양쪽에서 사용한다. 플레이어는 `Ter Player Attack`, 보스 근접 공격은 AI Attack Trace Notify에서 요청 설정을 전달한다.

```text
공격 요청 EffectTag: Ter.VFX.Hit.Slash.Light
  공격 프로필의 Effects[같은 태그] → Attack Effect·Scratch Effect
  대상 피격 프로필의 Effects[같은 태그] → 대상의 Hit VFX
```

대상의 피격 프로필은 공격 DA에서 선택하지 않는다. 공격 DA의 Inline Override가 비어 있어도 대상 Hit Profile의 효과를 끄는 뜻은 아니다. 양쪽 접촉 효과를 명시적으로 끄려면 `Ter.VFX.Hit.None`을 사용한다.

`Ter.Attack.Crunch.Punch` 등의 AttackTag는 별도의 공격 식별 태그다. VFX 레거시 매핑을 제거해도 몽타주·실드 연출 등의 사용처는 유지하며, EffectTag로 자동 치환하지 않는다.

## 피격 DA 작성과 선택

Hit VFX Profile DA에는 다음 설정을 작성한다.

- `Effects`: EffectTag별 System, Offset(위치·회전·크기), `Attach to Hit Component`.
- `Default Received Effect`: 정확히 일치하는 태그 항목이 없을 때 사용할 효과.

선택 순서는 다음과 같다.

1. `Ter.VFX.Hit.None`이면 효과를 생성하지 않는다.
2. `Effects`에 정확히 일치하는 항목이 있으면 사용한다. System이 비어 있어도 해당 항목으로 종료한다.
3. 태그 항목이 없고 기본 효과에 System이 있으면 기본 효과를 사용한다.
4. 둘 다 없으면 피격 효과를 생성하지 않는다.

부모 태그는 검색하지 않는다. 피격 효과의 크기는 선택한 설정의 `Offset.Scale`과 Niagara 내부에서 관리한다. 구형 `ByAttackTag`, Weak/Strong/Burst 효과·배율, 공격 DA의 `ReceiveEffect`, 구형 피격 재생 경로는 제거했다. 이전 필드만 지정된 DA를 자동 이관하지 않으므로, 필요한 System은 사용자가 새 `Effects / Default Received Effect`에 연결한다.

재생 위치는 충돌 지점이며 공격 방향을 기준으로 회전한다. 플레이어 가드 시에는 기존 가드 효과 위치 보정을 먼저 적용한다. 그 후 Offset과 부착 옵션을 적용한다. 회피 결과에서는 접촉 VFX를 생성하지 않는다.

## 장갑 피격 오버라이드와 재생 횟수

프로필 선택은 **맞은 장갑 항목의 오버라이드 → 장갑 공통 프로필 → 대상 Damage Receiver의 기본 Hit Profile** 순서다. 부위 장갑과 Global 장갑이 함께 적용되면 유효한 부위 장갑 항목을 먼저 보고, 다음으로 유효한 Global 항목들의 오버라이드를 배열 순서로 확인한다.

피해 적용 전 장갑 상태로 선택하므로 장갑을 깨뜨리는 마지막 타격에도 장갑 프로필을 사용한다. 소진됐거나 적용 대상이 아닌 장갑은 선택에 참여하지 않는다. 프로필이 선택되면 그 DA 안에서만 태그와 기본 효과를 찾으며, 지정한 오버라이드 DA가 비어 있어도 다른 DA의 효과를 보충하지 않는다.

플레이어 공격 판정 구간 하나를 기준으로:

- 일반 Attack VFX와 최초 Hit VFX는 대상 Actor마다 한 번 요청한다.
- 추가 접촉한 유효한 장갑 부위는 Hit VFX를 한 번씩 요청한다. 여러 HurtBox가 같은 장갑 엔트리를 가리켜도 엔트리 중복 처리를 사용한다.
- 추가 장갑 접촉에서는 Attack VFX·HP 피해·Poise 피해를 다시 발생시키지 않는다. 장갑 파괴 반응은 기존 규칙을 따른다.
- Scratch Effect는 별도의 연속 접촉 처리이며, 순간 Hit VFX와 재생 횟수 기준이 다르다.

## 미사일의 효과 태그

`BossMissileActor`의 `Missile | VFX → Explosion Effect Tag`로 폭발 피해 대상의 피격 효과를 선택한다. C++ 기본값은 `Ter.VFX.Hit.None`이며 BP에서 덮어쓸 수 있다. 이는 미사일 자체의 착탄 폭발·비행 연기·화면 효과까지 끄지는 않는다. `ExplosionAttackTag`는 공격 식별 용도로 따로 유지한다.

## 검선 방향과 빌보드

플레이어 `WeaponTrace`는 칼날 중앙의 직전·현재 위치 차이를 공격 요청에 담고, Attack Effect의 로컬 X축을 그 방향으로 회전시킨다. Box/Sphere 판정에는 현재 이 검 궤적 방향 계산이 연결돼 있지 않다. AI 공격도 별도로 검 이동 방향을 공급하지 않으면 기존 공격 방향을 사용한다.

`User.SlashRotationDegrees`(Float)를 노출한 시스템은 C++에서 생성 회전의 X축을 첫 로컬 플레이어 카메라 기준으로 투영해 각도를 계산하고, 활성화 전에 값을 전달받는다. 카메라 정면 이동처럼 투영 방향이 거의 없거나 카메라를 찾지 못하면 90도를 사용한다.

대응 Niagara의 검선·잔광은 `Facing Mode = FaceCamera`, `Alignment = Unaligned`로 구성하고 Sprite Rotation Angle에 이 파라미터를 연결한다. 텍스처의 긴 축이 Sprite V인 현재 테스트 구성에서는 90도가 가로 방향이다. 에디터 프리뷰에서는 시스템에 저장된 기본값이나 직접 지정한 값을 사용한다.

화면 각도는 **생성 순간에 한 번 계산**한다. 이후 카메라가 움직여도 매 프레임 검 방향을 다시 투영하지는 않는다. 카메라를 바라보는 처리는 렌더러가 담당한다. 기울기로 인한 길이 축소를 피하는 방식이며, 원근에 관계없이 픽셀 길이를 고정하는 기능은 아니다.

## 에셋 연결과 확인 범위

새 DA를 만드는 것만으로 캐릭터의 기존 참조가 교체되지는 않는다. BP 기본값과 맵에 배치된 인스턴스의 오버라이드를 확인해 위 관리 위치에 연결한다. DA 이름만 보고 현재 연결 상태를 판단하지 않는다.

2026-11-09 소스에서 태그 선택·가드 위치 보정·장갑별 호출·구형 역할 제거를 확인했다. 기존 선택 테스트는 새 프로필 경로에 맞춰 수정했지만 빌드·실행하지 않았다. 검선 테스트 Niagara는 정렬·각도 파라미터 데이터와 스크립트 오류를 확인했으며, 최종 플레이 화면의 방향·가림·밝기는 별도 확인이 필요하다.
