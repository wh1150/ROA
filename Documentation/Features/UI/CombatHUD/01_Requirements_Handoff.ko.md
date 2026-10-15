# 공격에 따른 HUD Opacity

공격이 실제로 시작되면 HUDOpacity가 0.2초 동안 1로 올라가고,
마지막 공격 후 5초가 지나면 0.2초 동안 0으로 내려간다.
연속 공격은 대기 시간을 갱신한다. 초기 값은 0이다.
사라지는 중 재공격은 현재 불투명도에서 방향을 바꾼다.

`/Game/Ter/UI/Hud/WBP_TerUIHUDScreen`에 Create Instance 방식으로
TerCombatHUDViewModel을 연결하고 `HUDOpacity → Overlay_1.RenderOpacity`를 MVVM 바인딩한다.
BP의 `Combat HUD > Combat HUD Hide Delay`는 초 단위 대기 시간이며 기본값 5초다.
Construct/Destruct에서 소유 플레이어 구독을 시작/해제한다.

기존 Attack Ability의 `Ter.Player.Message.AttackStarted`를 받으므로
공격 입력 자체가 아니라 실제 공격 시작 기준이다. Opacity 자체가 보간되므로 BP 애니메이션은 없다.
타겟 락온 UI와 인벤토리는 별도 위젯이며, 위젯 계층·배치·입력 모드는 변경하지 않는다.
