# 메뉴 포커스와 선택 입력
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신: 2026-11-18 KST. 미커밋 변경 포함.

## 적용
- TerMenuTabWidget::RefreshHoverTarget에서 포커스도 Anim_Hover 정방향/역방향 조건에 포함했다. 메인 메뉴와 옵션 탭의 공통 WBP_MenuTab에 적용된다.
- /Game/Ter/Input/IMC/IMC_UI의 IA_UI_Confirm에 F를 추가하고 저장했다. Enter/SpaceBar/Gamepad_FaceButton_Bottom 유지.
- 옵션 행의 UTerUIRowSkin과 버튼의 UTerUIButtonSkin은 기존부터 포커스를 강조 조건에 포함한다. 플러그인 코드는 읽기만 수행했다.
- 추가 WBP 연결, ViewModel 생성 또는 View Binding 변경은 필요 없다. 기존 WBP와 입력 설정을 사용한다.

## 확인 순서
1. C++ 빌드 후 메인 메뉴에서 방향키로 항목을 옮겨 호버와 동일한 연출을 확인한다.
2. F로 옵션을 열고 옵션 탭/행/팝업 선택을 확인한다. Enter와 패드 확인 키도 확인한다.
3. 포커스를 이동하거나 메뉴를 다시 열어 이전 강조가 해제되는지 확인한다.
4. 스킬 화면은 F가 기존 습득 액션에도 매핑되어 있다. 해당 화면은 습득 입력을 먼저 처리하므로 길게 누르기 동작을 확인한다.

구현과 에셋 저장 완료. 빌드/PIE 미실행. IMC 재조회로 F 추가와 기존 키 보존을 확인했다.

## 메뉴 결정 및 스킬 습득 F 아이콘
기준 develop / 9495a65875cc908f104e936a36885c8d3c8339ba · 2026-11-19 18:08 KST · 미커밋 변경 포함

요청 범위는 Pause, Option, Skill, Inventory의 결정 입력 및 표시다. 공통 확인 설정을 사용하므로 같은 Confirm 종류를 쓰는 공통 팝업과 메뉴에도 F 아이콘이 적용된다.
- IMC_UI의 IA_UI_Confirm에 F를 저장했다. Enter, SpaceBar, 패드 하단 버튼도 지원한다.
- /Game/Ter/UI/FrontEnd/PauseMenu/WBP_PauseMenu (TerPauseMenuWidget)의 ConfirmHint, /Game/Ter/UI/FrontEnd/Skill/WBP_SkillDetail (TerSkillDetailWidget)의 LearnHint는 기존 Designer의 상호작용(F) 설정을 사용한다. 별도 에셋 편집이나 View Binding 설정은 필요 없다.
- 에디터를 재시작해 DefaultGame.ini를 다시 읽고 빌드한 뒤, Pause와 Option에서 F 아이콘과 포커스된 항목 결정을 확인한다. Inventory에서는 아이템 선택 및 상세 페이지의 결정 표시와 F 입력을 확인한다.
- Skill에서는 습득 가능한 노드를 선택해 F 아이콘을 확인한다. F를 중간에 놓으면 취소되고 끝까지 누르면 습득되는지 확인한다. 패드로 전환하면 하단 버튼 아이콘이 표시되는지 확인한다.


## 레이아웃 순서 탐색
기준 develop / 5d447a281575d094eb7de811151e8fe203940975 · 2026-11-19 20:22 +09:00 · 미커밋 변경 포함

WBP_MainMenu의 버튼은 부모 패널에 보이는 순서대로 위아래 이동하며 양끝에서 순환한다. WBP_Options의 카테고리와 행도 디자이너 배치 순서를 따른다. WBP_ConfirmDialog의 확인·취소는 같은 행에서 좌우로 순환한다. 별도 에셋 설정 또는 View Binding은 필요 없다. 빌드 후 저장이 있을 때와 없을 때 각각 메인 메뉴 위아래 순환, 옵션의 탭·행과 키 바인딩 열, 팝업의 좌우 순환을 확인한다.

## 옵션 화면 확인 바인딩

기준 develop / 86f9bf48a · 2026-11-28 00:28 KST · 미커밋 변경 포함

WBP_Options를 C++ 빌드 후 다시 열어 컴파일한다. Standalone에서 화면 모드를 변경하고 하단 결정으로 유지, 뒤로로 복원, 15초 뒤 자동 복원을 각각 확인한다.
