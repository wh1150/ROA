# 공격·체력 변경에 따른 HUD Opacity

공격이 실제로 시작되거나 플레이어 HP가 바뀌면 HUDOpacity가 0.2초 동안 1로 올라가고,
마지막 공격·HP 변경 후 5초가 지나면 0.2초 동안 0으로 내려간다.
연속 공격·피해·회복은 같은 대기 시간을 갱신한다. 초기 값은 0이다.
사라지는 중 새 이벤트는 현재 불투명도에서 방향을 바꾼다.
초기 체력 수신, 같은 HP 재수신, MaxHP만 변경, 다른 플레이어의 체력은 표시하지 않는다.

`/Game/Ter/UI/Hud/WBP_TerUIHUDScreen`에 Create Instance 방식으로
TerCombatHUDViewModel을 연결하고 `HUDOpacity → Overlay_1.RenderOpacity`를 MVVM 바인딩한다.
BP의 `Combat HUD > Combat HUD Hide Delay`는 초 단위 대기 시간이며 기본값 5초다.
Construct/Destruct에서 소유 플레이어 구독을 시작/해제한다.

기존 Attack Ability의 `Ter.Player.Message.AttackStarted`를 받으므로
공격 입력 자체가 아니라 실제 공격 시작 기준이다. Opacity 자체가 보간되므로 BP 애니메이션은 없다.
HP는 기존 PlayerState GAS → UI_Health_Changed 메시지 라우터 경로를 사용한다.
추가 BP 연결은 필요 없다.
타겟 락온 UI와 인벤토리는 별도 위젯이며, 위젯 계층·배치·입력 모드는 변경하지 않는다.

## 락온 표시 유지
- 실제 공격 시작 또는 실제 HP 변경 시 HUD를 표시하고 대기 시간을 갱신한다.
- 락온 중에는 공격/HP 변경이 없어도 HUDOpacity=1을 유지하며 숨김 타이머를 중단한다.
- 락온 해제 후 기존 Hide Delay(기본 5초)를 새로 센다. 그 사이 공격·HP 변경은 대기를 다시 갱신한다.
- 표시/숨김 페이드는 기존 0.2초이며 월드 정지 시 같이 멈춘다. 기존 BP MVVM 바인딩을 그대로 쓴다.
