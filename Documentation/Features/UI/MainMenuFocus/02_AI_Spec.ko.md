# 메인 메뉴 빈 영역 포커스 수정

## 요구사항

WBP_MainMenu 표시 중 빈 화면 클릭으로 메뉴 조작 포커스가 사라지는 현상을 수정한다.
수정은 해당 BP 두 속성에 한정하고 위젯 배치/계층 및 C++은 변경하지 않는다.

## 확인과 구현

MainMenu는 IsFocusable=true이나 DesiredFocusWidget이 비어 있었다.
MenuRoot Overlay도 SelfHitTestInvisible이어서 빈 영역 클릭을 받지 않았다.
DesiredFocusWidget.WidgetName을 StartButton으로, MenuRoot의 Visibility를 Visible로 바꾼다.
엔진 UUserWidget::NativeOnFocusReceived는 DesiredFocusWidget이 유효하고 같은 위젯 경로에
있을 때 SetUserFocus로 전달한다. 기존 CommonUI 활성화 포커스 로직은 그대로 유지한다.
Pause/System 메뉴에는 이미 C++ 포커스 전달이 있지만 이 메뉴는 기본 BP 설정만으로 연결한다.

## 비용과 범위

Tick/타이머/입력 라우터 강제 변경은 없다. 속성과 이벤트 시점의 엔진 포커스 전달만 사용한다.
시작 버튼으로 복귀하며 마지막 선택 버튼 기억 기능은 추가하지 않는다.
사용자의 기존 MainMenu 수정은 보존하여 같은 BP에 저장했고 다른 미저장 FrontEndScreen은 저장하지 않았다.

## 2026-11-18 시작 버튼 기본 포커스
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST, 미커밋 변경 포함.
메인 메뉴 활성화 시 C++ NativeOnActivated에서 StartButton의 내부 버튼에 사용자 포커스를 준다. 메뉴 자체가 포커스를 받으면 NativeOnFocusReceived에서 NativeGetDesiredFocusTarget으로 전달한다. 새 WBP 설정이나 ViewModel/View Binding 변경은 없다. WASD는 기존 IMC_UI 방향 액션을 조회한다.
검증: 소스 diff와 선언/정의 일치, 변경 파일 diff --check 확인. 빌드/PIE 미실행. 사용자 확인 순서: 빌드 및 에디터 재실행 → 메인 메뉴 진입 → 시작 포커스 연출 → 클릭 없이 W/S 탐색 → F/Enter 선택. 반복 메뉴 진입과 배경 클릭 후에도 버튼 조작을 확인한다.

## 보스 챌린지 버튼의 WBP 배치

기준 develop / 8ad8f587a · 2026-12-09 KST · 미커밋 변경 포함

기존 BossChallengeButton 멤버를 BindWidgetOptional로 연결한다. WBP 트리의 이름으로 연결되며 기존 클릭 핸들러와 표시 조건을 재사용한다. 구 바이너리에서 동일 이름의 자동 생성 속성과 충돌하지 않도록 디자이너 Is Variable은 꺼 두었다.
