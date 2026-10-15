# 플레이어 체력 HUD 인수인계

플레이어 GAS의 Health/MaxHealth를 PlayerState가 메시지로 발행하고,
`UTerPlayerHealthViewModel`이 소유 플레이어의 메시지만 받아 FieldNotify로 HUD에 제공한다.

| ViewModel 값 | 용도 |
| --- | --- |
| HP | 현재 체력 |
| MaxHP | 최대 체력, 최소 1 |
| HPPercent | HP / MaxHP, 0~1 |
| GetHPText | 기존 HUD의 `현재 체력 / 최대 체력` 표시용 읽기 함수 |

`WBP_PlayerStateWidget`에 ViewModel을 Create Instance로 등록한다.
Construct에서 Get Owning Player를 Start Listening에 전달하고, Destruct에서 Stop Listening을 호출한다.
ProgressBar_367.Percent는 HPPercent에, CommonTextBlock_125.Text는 GetHPText에 연결한다.
폰트·머티리얼·배치·크기는 기존 Designer 값을 유지한다.

Start Listening은 현재 체력 요청도 라우터로 보내므로 HUD를 늦게 생성해도 실제 값이 들어온다.
메시지 태그는 `Ter.Player.UI.Health.Changed`, 초기 요청은 `Ter.Player.UI.Health.Request`다.
PlayerState가 발행 주체이므로 Pawn 재생성 중에도 동일 GAS 소유자의 값을 사용한다.
라우터 자체가 네트워크 전송을 하지는 않는다. 다른 플레이어의 메시지는 소유 PlayerState 비교로 제외한다.
