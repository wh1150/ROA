# HUD 배치·레이어·월드 시간 인수인계

## 조절 위치

- WBP_TargetInfoHUD → Target Info / Target / Health / Health Safe Area Insets:
  Left/Top/Right/Bottom은 화면 비율이며, 패널 전체가 이 구역을 벗어나면 중앙 상단으로 이동한다.
  기본값은 0 / 0.15 / 0 / 0. 각 값은 실행 중 0~0.45로 제한한다.
- 타겟 렌더박스가 화면의 좌/상/우/하 어느 쪽으로든 일부 벗어나거나 투영에 실패해도
  같은 중앙 상단으로 이동한다. 렌더박스 판정은 화면 경계이며 위 패널용 여백과 구분한다.
- 기본 배치가 Screen Top Center여도 코너스캔 중 박스에 부착된 패널은 이탈 판정을 수행한다.
- 중앙 상단 목적지는 기존 Health Bar Top Margin을 그대로 사용한다. 새 목적지 좌표는 없다.
  도착 후 2초 유지 및 기본 Health Bar Placement로의 복귀는 유지한다.
- 아머는 렌더박스 중앙을 기준으로 해당 사분면을 우선한다. 유효한 기존 위치를 유지하며,
  공간이 없으면 기존 높이의 반대편을 먼저 찾고 그다음 높이를 조정한다.
  패널 회피는 실제 사각형을 사용하므로 서로 반대편인 아머가 같은 높이에 배치될 수 있다.

## 레이어 BP 연결

- WBP_TerUIRootLayout의 HUDGroup은 HUDLayer와 HUDWidgets를 포함한다.
  MenuLayer/ModalLayer는 HUDGroup보다 뒤에 있어 위에 그려진다.
- Event Attach Layer Widget이 레이어 태그를 검사하고 HUDWidgets에 위젯을 추가한다.
  슬롯의 Fill 정렬도 BP에서 설정한다. 디자이너는 이 BP에서 호스트·정렬을 변경한다.
- Target Info / HUD / HUD Layer Tag를 Ter.UI.Layer.HUD로 설정한다.
  WBP_TargetInfoHUDSurface 안의 HUDInfo에도 같은 태그를 설정한다. 아머는 부모 태그를 사용한다.
- C++은 생성된 인스턴스의 등록·해제와 UI 루트 준비 전 요청 보관만 담당한다.
  뷰포트 직접 추가나 레이아웃 컨테이너 생성은 하지 않는다.

## 정지·재개

- TerUIUserWidget의 UI / Animation / Use World Time을 켜면 BP Tick이 월드 시간을 사용한다.
  월드 정지 시 실행 중인 BP 애니메이션은 위치·방향·루프 상태를 유지하고 재개한다.
- 타겟/아머, HUDSurface, PlayerStateWidget에 적용한다. 메뉴의 기본값은 꺼짐이다.
- 타겟 연출·이동·복호화·쉴드 소멸 및 플레이어 HUD/버스트 페이드는 월드 DeltaSeconds를 사용한다.
- 일반 UserWidget에 새 HUD 애니메이션을 만들 때는 TerUIUserWidget 부모와 Use World Time을 사용한다.
  내부 위젯의 BP 애니메이션에는 해당 위젯 자체의 설정이 필요하다.

기존 AddHUDToPlayerScreen 함수 이름과 ZOrder 인자는 호출 호환성을 위해 유지한다.
현재 부착 순서·정렬은 BP에서 정하므로 ZOrder로 viewport 순서를 조절하지 않는다.
HUDTest 레벨 BP의 과거 독립 HUD 생성은 BeginPlay 연결을 끊어 비활성화했다.


## 이벤트 자막 전용 하단 슬롯
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-20 22:33 +09:00 · 미커밋 변경 포함

WBP_TerUIHUDScreen의 UIExtensionPointWidget_Dialogue와 DA_HUDExtensions의 WBP_EventSubtitle 항목은 Ter.UI.Extension.HUD.Dialogue.BottomCenter를 사용한다. 별도 BP 작업이나 View Binding이 필요 없다. 새 PIE에서 월드 이벤트의 CinematicOnly Timed Line이 중앙 하단에 나타나는지 확인한다.
