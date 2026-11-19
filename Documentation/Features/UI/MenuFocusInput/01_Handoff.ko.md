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
