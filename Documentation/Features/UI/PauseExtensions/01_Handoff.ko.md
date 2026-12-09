## 2026-11-15 01:17 KST · 메뉴 탭 상태 연출

기준 develop / 3af4e63d8 및 미커밋 변경. 요청 대상은 Common/WBP_MenuTab이다. 선택하지 않은 탭은 흰 글자만 표시한다. 호버하면 기존 글리터가 은은하게 보이고 양쪽 대괄호가 안쪽으로 움직인다. 탭을 누르면 배경이 파란색으로 채워지고 글자와 대괄호는 진한 파란색이 된다. 색과 이동 거리는 Class Defaults > Menu > Tab > Appearance, 속도와 커브는 Anim_Hover에서 편집한다. 배치는 사용자가 만든 TabButton, TabName, LeftBracket, RightBracket, Background를 사용한다.

메인 메뉴에서 옵션을 열고 다른 탭에 마우스를 올렸다가 벗어나고 클릭한다. 선택한 탭의 채움과 제목, 기존 탭의 흰 글자 복귀를 확인한다. C++과 에디터 연결을 모두 반영했다.

## 2026-11-15 00:55 KST · 옵션 첫 진입과 포커스 연출

기준 develop / 3af4e63d8 및 미커밋 변경. 화면을 처음 열면 기본 옵션이 바로 보이도록 수정했다. 슬라이더·선택형·체크박스 행은 호버와 키 포커스에서 청록 대괄호, 양옆 점 그리드와 은은한 배경 빛을 표시한다. 클릭하거나 결정하면 같은 색으로 배경을 채우고 어두운 글자를 쓴다. 페이지를 바꾸면 선택 표시를 해제한다.

PauseMenu/Options의 WBP_OptionsSliderRow, WBP_OptionsChoiceRow, WBP_OptionsToggleRow에서 Class Defaults > Options > Focus의 FocusColor를 조정한다. Anim_Highlight에서 점멸과 벌어짐 시간을 조정한다. 배경 빛의 세기는 M_UI_OptionFocus의 GlitterOpacity 기본값으로 조정한다. 에디터에 연결을 반영했다. 메인 메뉴의 옵션을 처음 열고 행에 마우스를 올린 뒤 클릭하거나 키보드로 포커스를 주고 결정하면 된다.

## 2026-11-15 00:07 KST · 옵션 위젯 구조 분리

기준 develop / 3af4e63d8 및 사용자 작업을 포함한 미커밋 변경. 편집 대상은 일시정지 메뉴의 옵션 화면과 그 연결 코드다. WBP_Options 디자이너에는 탭 목록과 페이지 WBP가 보인다. 탭 문구와 순서는 Options/WBP_OptionsTabs에서 조정하고 탭 공통 외형은 기존 Common/WBP_MenuTab에서 편집한다. 항목 추가·배치는 해당 WBP_OptionsLanguage, Camera, Screen, Audio, Controls에서 하고, 행의 배치와 외형은 SliderRow, ChoiceRow, ToggleRow에서 한 번에 편집한다. 게임과 기타는 기존 빈 페이지를 공유한다.

에디터에서 필요한 연결은 반영했다. 메인 메뉴 또는 일시정지 메뉴에서 옵션을 열어 탭을 바꾸고, 언어 팝업과 뒤로가기, 슬라이더 표시, 입력 장치별 조작 목록을 확인하면 된다. 화면 전체 외관과 실제 패드 입력은 수동 확인 범위다.

## 2026-11-14 · 옵션 KeyHint 및 공통 탭

기준: develop / 3af4e63d8 + 사용자 이동/레이아웃 변경 및 미커밋 작업. 갱신: 2026-11-14 KST.

사용자가 모은 /Game/Ter/UI/FrontEnd/PauseMenu 및 Common 구조를 기준으로 옵션 하단 초기화/뒤로가기 안내를 WBP_KeyHint로 연결했다. 분리돼 있던 ResetAllHint/ResetHint/BackHint를 기존 하단 Bounds에 배치하고 별도 UButton 클릭 경유 없이 실제 동작을 연결한다. ConfirmHint의 선택 동작과 RebindCancelHint는 유지한다. 화면 설정 유지/복원 버튼은 기존 기능을 유지한다.

탭 7개는 /Game/Ter/UI/FrontEnd/Common/WBP_MenuTab (부모 TerMenuTabWidget) 인스턴스다. 공통 모양은 해당 WBP의 TabButton/TabSkin에서 편집하고 문구는 옵션 각 TabLanguage/TabGameplay/TabCamera/TabScreen/TabAudio/TabMisc/TabControls 인스턴스의 Label에서 편집한다. 기존 바깥 Bounds·카테고리 순서·페이지 연결은 유지한다. 새 레이아웃은 런타임 C++에서 생성하지 않는다.

Common/WBP_ConfirmDialog는 사용자 구조에 이미 ConfirmHint/CancelHint만 남아 있어 필수 UButton 바인딩을 제거하고 KeyHint에 확인/취소를 직접 연결한다. 모달 기본 포커스는 취소 KeyHint 자체이며, 해당 모달의 두 KeyHint 인스턴스만 탐색 가능하게 한다. 입력장치별 그림은 기존 KeyHint 경로를 공유한다. 필수 수동 에디터 설정은 없다. 새로운 ViewModel은 생성하지 않으며 기존 설정 저장/입력 체계를 사용한다.

최종 빌드 성공, MenuTab/Options/ConfirmDialog 컴파일 오류0 및 저장 완료. PIE에서 7탭 클릭 이벤트의 페이지·제목, 초기화/전체 초기화 확인창 열기·취소, 기본 취소 포커스, 뒤로가기·재진입 및 Backspace/R/Enter/Esc 그림 로드를 확인했다. 물리 마우스/패드 조작과 전체 외관은 미검증이다. 캡처 도구 출력에 UMG가 없어 시각 검증 완료로 보고하지 않는다. 기존 자동테스트 Ter.FrontEnd.AssetBindingsAndImmediateApply는 시작맵 기대값(Matrix XI)과 실제 Ch1_P 불일치로 실패했으며 해당 설정은 변경하지 않았다. 백업/실행 증거 Saved/Backups/PauseWidgets-20261114. 사용자는 공통 탭 모양 변경이 7개 모두에 반영되는지와 키보드/패드 안내 전환을 확인한다.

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

## 공용 UI 뷰포트 배치

기준 develop / 479ccc1e6 · 2026-12-09 KST · 미커밋 변경 포함

싱글 로컬 플레이어의 공용 UI 루트는 전체 뷰포트에 배치된다. 카메라 비율 제약이 있는 상태에서 Pause Menu와 옵션을 열고 화면 가장자리 기준으로 배치되는지 확인한다. 창 비율을 바꿔 메뉴와 HUD도 확인한다.
