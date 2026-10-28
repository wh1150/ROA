# 플레이어 쉴드·대쉬 이미지 게이지

대상은 `/Game/Ter/UI/Hud/MainHUD/WBP_PlayerStateWidget`이다.

- `Image_shield`: 기존 TerPlayerHealthViewModel의 재생 쉴드 비율을 보간하여 MID Percent에 적용한다.
  최대 재생 쉴드 / 10을 내림한 값이 SegmentCount다.
- `Image_dash`: 같은 ViewModel의 DashPercent → ApplyDashPercent,
  MaxDashCharges → ApplyDashMaximum을 View Binding으로 연결한다.
  최대 횟수는 SegmentCount, 현재/최대 비율은 Percent로 전달한다.
- Designer에 지정한 각 MI를 GetDynamicMaterial로 사용하며 원본 MI 값을 수정하지 않는다.
- Construct의 InitializeResourceGauges에서 Percent를 0으로 초기화한 뒤 스냅샷을 요청한다.
  자원이 처음부터 0이어도 MI 프리뷰 수치가 화면에 남지 않는다.

대쉬 최대 횟수는 이동 프로필 DashMaxCharges와 GAS DashMaxChargesBonus에서 결정한다.
기본 프로필/전투 수치는 이번 연결에서 변경하지 않는다.
BP의 View Binding 패널과 ApplyDashPercent/ApplyDashMaximum 함수에서 목적지를 수정할 수 있다.

`WBP_PlayerStateWidget` Class Defaults의 `Dash Blend Duration`은 기본 0.08초로,
소모·회복 모두 현재 표시량에서 목표량까지 보간한다. 기존 ShieldBlendDuration은 유지한다.
`Dash Color Blend Duration`은 기본 0.12초이며 실제 대쉬 시전이 불가능할 때
Image_dash MID의 Desaturation을 0.5로, 가능할 때 0으로 보간한다.
잔여 횟수뿐 아니라 공중·피격·콤보 제한·대쉬 중·사망 등의 실제 어빌리티 판정을 사용한다.

`Dash Unavailable Brightness`는 기본 0.7(70%)이다. 불가 시 채도 전환과 같은 진행도로
밝기가 1 → 이 값으로 내려가며 가능 시 1로 복귀한다. 색상 전환 시간은
`Dash Color Blend Duration`을 함께 사용한다. 밝기는 RGB 배율이며 알파는 변경하지 않는다.
