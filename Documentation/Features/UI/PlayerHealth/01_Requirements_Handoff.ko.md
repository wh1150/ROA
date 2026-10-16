# 플레이어 체력 HUD 인수인계

플레이어 GAS의 Health/MaxHealth를 PlayerState가 메시지로 발행하고,
`UTerPlayerHealthViewModel`이 소유 플레이어의 메시지만 받아 FieldNotify로 HUD에 제공한다.

| ViewModel 값 | 용도 |
| --- | --- |
| HP | 현재 체력 |
| MaxHP | 최대 체력, 최소 1 |
| HPPercent | HP / MaxHP, 0~1 |
| GetHPText | 기존 HUD의 `현재 체력 / 최대 체력` 표시용 읽기 함수 |
| RegenerativeArmor | 현재 재생 쉴드 |
| MaxRegenerativeArmor | 최대 재생 쉴드, 최소 0 |
| RegenerativeArmorPercent | 현재 / 최대 재생 쉴드, 0~1. 최대값 0이면 0 |

`WBP_PlayerStateWidget`에 ViewModel을 Create Instance로 등록한다.
Construct에서 Get Owning Player를 Start Listening에 전달하고, Destruct에서 Stop Listening을 호출한다.
ProgressBar_367.Percent는 HPPercent에, CommonTextBlock_125.Text는 GetHPText에 연결한다.
폰트·머티리얼·배치·크기는 기존 Designer 값을 유지한다.

Start Listening은 현재 체력 요청도 라우터로 보내므로 HUD를 늦게 생성해도 실제 값이 들어온다.
메시지 태그는 `Ter.Player.UI.Health.Changed`, 초기 요청은 `Ter.Player.UI.Health.Request`다.
PlayerState가 발행 주체이므로 Pawn 재생성 중에도 동일 GAS 소유자의 값을 사용한다.
라우터 자체가 네트워크 전송을 하지는 않는다. 다른 플레이어의 메시지는 소유 PlayerState 비교로 제외한다.

## 재생 쉴드 머티리얼 연결 (BP에서 작성)

`WBP_PlayerStateWidget`의 기존 TerPlayerHealthViewModel을 그대로 사용한다.
`Image_76`의 Brush에는 MI_PlayerState_Gauge를 지정하고 Is Variable을 켠다.

1. 위젯 BP 함수 `ApplyRegenerativeArmorPercent`를 만들고 float 입력 `Value`를 추가한다.
2. 함수 그래프에서 Image_76 → Get Dynamic Material → Set Scalar Parameter Value를 연결한다.
3. Parameter Name은 `Percent`, Value는 함수 입력 Value로 지정한다.
4. View Bindings에서 Source = TerPlayerHealthViewModel.RegenerativeArmorPercent,
   Destination = Self.ApplyRegenerativeArmorPercent(Value), One Way To Destination으로 연결한다.

Get Dynamic Material은 Image의 브러시에 MID를 만들어 적용하고 이후에는 같은 MID를 돌려준다.
따라서 MI 에셋을 직접 수정하거나 Tick으로 매 프레임 값을 읽을 필요가 없다.
위 함수와 바인딩은 사용자가 BP에서 작성한다. 이번 C++ 변경에서 위젯·머티리얼은 수정하지 않는다.
재생 쉴드 변경만으로 HUD Opacity를 켜는 기능은 이번 범위에 포함하지 않는다.

## 재생 쉴드 표시 보간 (2026-10-16)

`WBP_PlayerStateWidget`의 Class Defaults → Player HUD → Regenerative Shield →
`Shield Blend Duration`으로 변경당 보간 시간(초)을 조절한다. 기본값은 0.2초이며,
0이면 다음 Tick에서 즉시 적용한다. 피해·회복 모두 같은 시간을 사용한다.

기존 MVVM `RegenerativeArmorPercent → ApplyShieldPercent(Value)` 연결을 유지한다.
ApplyShieldPercent는 목표값만 설정하고, Event Tick → UpdateShieldGauge가 표시 비율을
보간해 Image_76의 MID `Percent`에 전달한다. 실제 GAS·ViewModel 값은 즉시 갱신된다.
같은 목표값은 재시작하지 않으며, 도중 변경은 현재 표시값에서 다시 시작한다.
위젯 계층·레이아웃은 변경하지 않았다.
