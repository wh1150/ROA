# AI 인수인계 및 입력 조사
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신: 2026-11-18 KST. 미커밋 변경 포함.

## 연결
DA_InputConfig_PlayerDefault.UIMappings -> IMC_UI -> IA_UI_Confirm -> Input_UI_Confirm -> TerUIInput::IsActionKey -> FMenuNavigationConfig::GetNavigationActionFromKey -> Slate Accept.
이 프로젝트의 메뉴는 Enhanced Input Trigger 바인딩이 아니라 IA/IMC 매핑과 사용자 리맵을 조회해 Slate로 전달한다. F 하드코딩을 추가하지 않았다. IMC_UI는 다른 메뉴에도 공유되므로 F 확인 기능도 공유된다.
MenuTab은 NativeOnAddedToFocusPath/RemovedFromFocusPath가 bPreviewFocused를 갱신하며 기존 Anim_Hover를 재사용한다. 상태 변경 시에만 재생하며 새 Tick/할당을 추가하지 않았다.

## IA/IMC를 거치지 않는 입력 (정적 확인)
- Player/Input/TerUIInput.cpp: FMenuNavigationConfig는 Tab 탐색을 Slate 기본 규칙에 위임한다. 아날로그 탐색 override가 없어 기본 Slate 아날로그 탐색도 남는다. 메뉴 밖/텍스트 편집/수정키 조합은 기본 규칙으로 위임한다.
- UI/Dialogue/TerDialogueLetterBoxWidget.cpp:166: 대화 진행은 아무 키 입력을 직접 받는다. Escape와 콘솔 키/OS 수정키 제외.
- UI/Skill/TerSkillTreeWidget.cpp:575,596,630: 휠 줌과 왼쪽 버튼 드래그 패닝.
- Private/UI/FrontEnd/TerStepSlider.cpp:214,227: 왼쪽 버튼 슬라이더 드래그.
- Private/UI/FrontEnd/TerMainMenuWidget.cpp:340: 옵션 행 왼쪽 클릭 활성화. 1590 부근: 키 재설정은 임의 키 캡처. 캡처 취소는 IA/IMC 조회.
- Private/UI/FrontEnd/TerInventorySocketWidget.cpp:202: 소켓 왼쪽 클릭 정보 표시.
- Player/TerPlayerController.cpp:206~288: 스겟 명령의 마우스 축/좌우 클릭 및 카메라 축 직접 판정.
- Player/TerPlayerController_Respawn.cpp:34,44: 에디터 Escape 통과 예외.
마우스 클릭, 드래그, 임의 키 캡처는 현재 장치 이벤트 기반 처리이며 자동으로 결함으로 판단하지 않았다. 키 아이콘/컨트롤러 그림용 EKeys는 실행 입력 분기가 아니므로 제외했다.

## 조사 범위/제한
Source/TerGame의 UI 및 Player 입력 소스, TerUI 공통 스킨 입력/포커스 소스, WBP_MainMenu/WBP_Options 구조 메타데이터, 실제 IMC_UI와 DA_InputConfig_PlayerDefault를 확인했다. 모든 BP 이벤트 그래프/다른 플러그인 입력까지 전수 조사하지 않았다. 새 F 매핑은 스킬 습득 F와 공유되지만 SkillScreen의 PreviewKeyDown이 습득을 우선 소비한다.

## F 아이콘과 WBP 설정
기준 develop / 9495a65875cc908f104e936a36885c8d3c8339ba · 2026-11-19 18:08 KST · 미커밋 변경 포함

DefaultGame.ini의 TerKeyIconSettings.KeyboardHintKeys에서 Confirm 및 Interact가 F를 선택한다. 둘 다 기존 keyboard_f 소프트 참조를 사용한다. IMC_UI 기본 매핑에도 IA_UI_Confirm F가 저장됐다. 공통 Confirm 의미를 사용하는 옵션, 인벤토리 및 팝업에 적용된다.
WBP_PauseMenu.ConfirmHint와 WBP_SkillDetail.LearnHint의 Hint는 이미 Interact다. TerPauseMenuWidget의 고정 Hint 지정과 TerSkillDetailWidget의 Confirm 액션 덮어쓰기를 제거했다. SkillDetail의 bCanLearn 표시 조건 및 HoldProgress 전달은 기존 C++에서 처리한다. 선택이나 홀드 입력은 기존 IA_UI_Confirm 조회를 유지한다. 새 프레임 작업과 동기 로딩은 없으며, 상세 패널의 데이터 갱신에서 입력 설정 조회와 아이콘 강제 갱신이 제거됐다.


## 레이아웃 순서 탐색
기준 develop / 5d447a281575d094eb7de811151e8fe203940975 · 2026-11-19 20:22 +09:00 · 미커밋 변경 포함

메인 메뉴는 시작 버튼 부모 패널의 슬롯을 순회하고 로드 목록 준비 후 Continue가 활성화되면 다시 연결한다. 옵션 Tabs 배열은 기존 탭 ID 연결에 사용하고, 실제 위아래 탐색은 패널 슬롯 순서로 정렬한 목록을 쓴다. FocusPages는 옵션 행 후보를 지정하며 탐색 순서는 실제 트리를 따른다. 동적 키 설정 행은 KeyBindingsList 위치에 삽입한다. 확인 팝업은 두 힌트가 배치된 부모 패널을 기준으로 좌우를 연결한다. Tick, 로딩 및 에셋 변경 없음.

## 옵션 화면 확인 바인딩

기준 develop / 86f9bf48a · 2026-11-28 00:28 KST · 미커밋 변경 포함

UTerSettingsWidget의 ConfirmButton·RevertButton은 선택 바인딩이다. 없는 버튼은 기존 ConfirmHint·BackHint가 확인·복원을 대신하고, 표시 중 라벨을 변경한다. 화면 확인 타이머와 복원 경로는 기존 것을 사용한다.
