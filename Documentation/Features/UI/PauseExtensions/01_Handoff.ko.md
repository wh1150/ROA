# Pause / 락온 UI Extension 연결

PC_Character의 LockOnHUDClass/LockOnHUD/LockOnHUDRoot 및 PauseMenuClass/PauseMenu 속성을 제거했다.
락온 HUD는 기존 DA_HUDTestExtensions의 WBP_TargetInfoHUDSurface 등록을 그대로 사용한다.
Pause 화면은 DA_HUDTestExtensions에 Ter.UI.Extension.Menu.Pause → WBP_PauseMenu로 등록한다.
이 태그는 요청할 화면을 찾는 키이며 FrontEnd Designer에 별도 Extension Point를 만들지 않는다.

Esc/Start → 컨트롤러의 TogglePauseMenu → UIManager.PushExtensionWidgetForPlayer → Menu 레이어.
컨트롤러는 WBP 클래스/인스턴스를 저장하지 않는다. 기존 입력, 일시정지, 스겟 마커 숨김을 유지한다.
인벤토리 버튼은 Pause 종료 후 기존 Inventory Extension을 요청한다.
시스템/옵션 하위 화면에서는 Pause가 일시 비활성화돼도 논리적으로 열린 상태를 유지한다.
명시적 CloseMenu 시 하위 메뉴 정리 → Extension 참조 해제 → OnClosed → 비활성화 순서다.

위젯 교체: DA_HUDTestExtensions의 Pause 항목 Widget Class를 TerPauseMenuWidget 파생 WBP로 변경.
위젯 트리·레이아웃·스타일은 변경하지 않았다. SystemMenuClass는 Pause BP의 기존 설정을 유지한다.
