# Ter 메인 메뉴와 옵션

- 메인: `/Game/Ter/UI/FrontEnd/WBP_MainMenu`
- 옵션: `/Game/Ter/UI/FrontEnd/WBP_Options`
- UI 전용 테스트 맵: `/Game/Ter/UI/L_UITest`
- 테스트 Experience: `/Game/Ter/Experiences/B_UITestExperience`
- 테스트 Policy: `/Game/Ter/UI/Tests/BP_TerUITestPolicy`
- 실제 시작 맵: `/Game/Ter/Map/L_MainMenu`
- START 목적지: `/Game/Reconstruction/Maps/Art/BG/Demo_Baked/Matrix_XI_Demo_P_Baked`

테스트 맵의 World Settings에서 `DefaultGameplayExperience`를 지정합니다. `Activate Ter UI` Action은 String Table 및 Policy/RootLayout 준비 후 `InitialWidgets`를 순서대로 Push합니다: `WBP_TerUIFrontEndScreen` → `Ter.UI.Layer.HUD`, `WBP_MainMenu` → `Ter.UI.Layer.Menu`. 옵션은 메인 메뉴의 자식 오버레이가 아니라 같은 Menu 스택에 Push되고, Back/닫기로 Pop되어 기존 메뉴가 재활성화됩니다. Level Blueprint에서 직접 Create Widget/Add to Viewport하지 않습니다.

`L_MainMenu`는 `BP_MainMeunGameMod` → `B_MainMenuExperience`의 `Activate Ter UI` Action으로 실제 `BP_TerDefaultPolicy`, RootLayout, HUD와 메인 메뉴를 활성화합니다. START는 `DA_MainExperienceTravel`을 통해 `Matrix_XI_Demo_P_Baked`를 `B_MainExperience`와 함께 엽니다. 목적지는 Asset Manager의 Map 목록과 Packaging의 MapsToCook에 명시적으로 등록합니다. UI 단독 검증은 위 테스트 맵을 직접 열고 PIE로 실행하세요.

참조 이미지의 중앙 타이틀·하단 메뉴 스트립, 설정 화면의 상단 탭·중앙 목록/상세 분할·하단 작업 바를 UMG Designer에서 편집할 수 있게 구성했습니다. 배경은 별도 외부 이미지 없이 UMG 색면과 실루엣으로 구성합니다.

## 일시정지(ESC) 흐름

- 선택 패널 `WBP_PauseMenu`(`UTerPauseMenuWidget`): 인벤토리 / 시스템 설정. 인벤토리는 메뉴를 닫고 `Ter.Player.Input.UI.Inventory` 입력 태그를 ASC에 보내 기존 `GA_UIOpen`을 실행합니다.
- 시스템 설정 `WBP_SystemMenu`(`UTerSystemMenuWidget`): 저장하기 / 불러오기 / 옵션 / 타이틀로 돌아가기 / 게임 종료. 같은 Menu 스택에 Push됩니다.
- 저장·불러오기 `WBP_SaveSlotPopup`(`UTerSaveSlotPopupWidget`, Modal 레이어): 수동 슬롯 1~10과 저장 시각. 빈 슬롯 저장은 즉시, 덮어쓰기·불러오기·타이틀·종료는 `WBP_ConfirmDialog`(`UTerConfirmDialogWidget`, Modal) 확인을 거칩니다.
- 뒤로(B / Esc)는 한 단계씩만 돌아갑니다: 드롭다운·팝업·다이얼로그 → 옵션 → 시스템 설정 → 선택 패널 → 게임. 열린 콤보박스 목록은 Slate 메뉴라 위젯 포커스 경로 밖에 있으므로, 옵션 위젯이 등록한 입력 전처리기가 B/Esc를 받아 목록만 닫습니다.
- 패드 Start/Menu는 어느 단계에서든 일시정지 메뉴 전체를 닫습니다(`ATerPlayerController::ClosePauseMenu`).

## 설정

탭: 언어 · 게임 · 카메라 · 화면 · 사운드 · 기타 · 조작설정. 탭 버튼은 포커스를 받지 않으며(`InitIsFocusable(false)`) `LB/RB`(키보드 `Q/E`) 또는 마우스 클릭으로만 전환합니다. 페이지는 인덱스가 아니라 `LanguagePage`·`CameraPage`·`ScreenPage`·`AudioPage`·`ControlsPage`·`PlaceholderPage` 위젯으로 선택합니다. 게임·기타는 아직 항목이 없어 placeholder("아직 없음")를 보여 줍니다.

언어: NKMLocalization `SupportedCultures`(ko/en) 중에서 선택하고 Apply 시 `SetCurrentCulture(..., true)`로 저장합니다.

카메라: 좌우/상하 반전, 좌우/상하 회전 속도(`LookSpeedX/Y`, 장치 감도에 곱해 `UTerInputModifierUserLookSettings`가 적용). 기본 거리·전투 중 거리·줌 속도는 저장만 하고 아직 카메라가 읽지 않습니다(사용자 조절 기능이 없음).

화면: 밝기(`GEngine->DisplayGamma` 1.7~2.7, 조절·호버 중 우측 `BrightnessPanel`의 보정 아이콘 표시, 저장 전 미리보기는 닫으면 복원), 해상도, 화면 모드, 모니터 선택(`FDisplayMetrics` 모니터 작업 영역으로 창 이동), 수직 동기화, 그래픽 프리셋 낮음/중간/높음(Scalability 1/2/3, 개별 변경 시 사용자 설정). 창·해상도·모니터·VSync 행은 windowed mode를 지원하지 않는 플랫폼에서 숨깁니다.

사운드: 배경음악, 효과음, 대사 볼륨과 사운드 출력 장치(`UAudioMixerBlueprintLibrary`, 빈 값은 시스템 기본값). 전체 볼륨 값은 유지되지만 UI에는 노출하지 않습니다.

조작설정: 마우스/게임패드 감도, 스틱 데드존, 진동 사용/강도, 키보드·마우스·게임패드 키 리맵. 리맵은 Enhanced Input 사용자 프로필에 즉시 저장하며 중복 키는 거부합니다. 기본 플레이어 IMC는 메인 메뉴에서도 등록되므로 Pawn이 없어도 목록을 구성합니다. 게임패드에서는 Foundation의 실제 컨트롤러 그림(`UTerControllerDiagramWidget`) 위에 버튼 앵커에서 좌우 레이블 열까지 리더라인을 그리고 바인딩된 액션 이름을 표시합니다. 앵커 좌표는 위젯의 `Callouts` 배열에서 조정합니다.

슬라이더(`UTerStepSlider`)는 0~10 단계 핍입니다. 마우스를 올리면 그 단계까지 미리보기로 차오르고 클릭·드래그로 확정합니다. 패드/방향키 좌우는 한 단계씩 움직이고 위아래는 일반 네비게이션입니다. 슬라이더를 움직이지 않은 값은 Apply 때 단계에 맞춰 덮어쓰지 않습니다.

키 안내(`UTerKeyHintWidget`)는 `[B]`·`[ESC]` 같은 텍스트 대신 Foundation `Controller_Icon` 텍스처를 표시하고, CommonInput 장치 전환 시 키보드/Xbox/PlayStation/Nintendo 아이콘으로 바뀝니다. 경로 선택은 `TerUIKeyIcons::ResolveIconPath` 한 곳에 있습니다.

키 행의 포커스가 바뀌면 `SettingsScroll->ScrollWidgetIntoView`를 호출하여 방향키/D-pad 탐색 시 선택 행이 항상 보이게 합니다. KBM 리맵은 중앙 입력 대기 모달을 사용하고 중복·미할당 행을 노란색으로 표시합니다. 게임패드 이동/카메라 축은 잠금 행으로 표시합니다.

변경 사항은 Apply로 저장됩니다. Reset은 키보드 `R` 또는 게임패드 상단 페이스 버튼을 1.5초 누른 뒤 설정 초안과 활성 키 프로필을 기본값으로 복원하며, 푸터 게이지로 진행도를 표시합니다. 옵션을 닫으면 저장되지 않은 초안을 버립니다. 화면 모드·해상도·모니터를 변경한 실제 게임에서는 15초 내 Confirm하지 않으면 되돌립니다. 확인 중 종료·실패에 대비해 새 화면 값은 확인 전 디스크에 저장하지 않습니다. PIE에서는 게임 설정 값만 저장하고 에디터 창의 모드·해상도·모니터는 변경하지 않습니다.

설정은 `Saved/Config/<Platform>/GameUserSettings.ini`의 `/Script/TerGame.TerGameUserSettings`에 저장됩니다. `DefaultEngine.ini`의 `GameUserSettingsClassName`이 이 클래스를 엔진 싱글턴으로 등록합니다. 사용자 설정을 공유하거나 원본 Config에 덮어쓰지 마세요.

옵션 행은 78 Slate unit 높이와 6 unit 행간, 레이블-컨트롤 24 unit 간격을 기준으로 합니다. 카테고리는 상단 탭 바로 배치하고 `Q/E` 또는 `LB/RB`로 전환합니다. `OptionsRoot`는 부모 Overlay를 가득 채우므로 활성 페이지의 Desired Size와 관계없이 옵션 창 크기가 고정됩니다. 탭 전환 시 각 페이지의 첫 행으로 포커스를 옮기므로 키보드와 게임패드만으로 모든 구현된 옵션을 조정할 수 있습니다.

## 사운드 연결

`/Game/Ter/Audio/UserSettings`의 `SC_TerMusic`, `SC_TerEffects`, `SC_TerDialogue`에 음악/효과음/대사 사운드를 분류하세요. 세 클래스는 프로젝트의 `SC_TerMaster` 아래에 연결되어 있습니다. 신규 기본 사운드는 Effects 클래스를 사용하며 Dialogue Runner의 음성 컴포넌트는 Dialogue 클래스로 재생합니다. 전체 볼륨은 게임 월드의 오디오 장치에 적용되어 별도 Sound Class도 포함합니다. 기존 외부 플러그인의 Sound Class는 재분류하지 않았으므로 카테고리 볼륨에 포함하려면 명시적으로 연결해야 합니다.

볼륨은 `SM_TerUserSettings` 믹스의 해당 Sound Class override로 적용되고, 월드 이동 후 `TerAudioSettingsSubsystem`이 재적용합니다. 다른 믹스를 기본 믹스로 교체하는 게임 코드는 이 사용자 믹스와 함께 동작하도록 연결해야 합니다.

## 검증

`Automation RunTests Ter.FrontEnd`는 사용자 설정 싱글턴 등록, 입력값 정규화, 그래픽 프리셋, 음량 정규화·독립 임시 INI 저장/재로드·위젯 바인딩·탭 이동·초안 폐기를 검사합니다. 실제 디스플레이 전환, 콘솔별 그래픽 프로파일과 청취/진동 결과는 Standalone·패키징·실기에서 검증해야 합니다.

2026-10-15 ESC 메뉴·옵션 개편 검증: Game/Editor 빌드, `Ter.FrontEnd` 테스트 5개(StepSlider 포함) 통과. `Matrix_XI_Demo_P` PIE에서 패드 Start로 선택 패널 열기 → 시스템 설정 → 옵션, Esc 3회로 옵션 → 시스템 설정 → 선택 패널 → 게임 재개(일시정지 해제) 확인. 저장 팝업(슬롯 10개)은 B로 팝업만 닫힘, 언어 드롭다운을 연 상태의 B는 목록만 닫힘, RB 2회로 화면 → 사운드 → 기타 이동 시 탭 버튼에 포커스가 가지 않음, D-pad 좌로 슬라이더 10 → 8 초안 변경(저장값 유지), 옵션 안에서 Start로 전체 닫힘을 확인했습니다. PIE에서는 메뉴가 닫힌 상태의 Esc가 에디터의 PIE 종료 단축키로 먼저 처리됩니다. 화면 표시(레이아웃·아이콘·패드 리더라인 앵커), 마우스 호버 미리보기, 실제 저장/불러오기, 타이틀/종료 다이얼로그, 인벤토리 버튼, 밝기·모니터·출력 장치 실제 전환은 아직 육안·실기로 확인하지 않았습니다.

2026-10-05 분리 검증: Editor·Game 빌드, FrontEnd 테스트 3개와 LetterBox 테스트 4개 통과. `L_UITest` PIE에서 Experience가 Policy/RootLayout을 생성하고 FrontEnd/HUD → MainMenu/Menu를 배치하는 것을 확인했습니다. 옵션 열기·닫기 2회에서 같은 Menu 스택 Push/Pop과 기존 메뉴 재활성화를 확인했고, START 후에도 동일 맵/Experience/Root가 유지됐습니다. 동일 스택에서 Choice → 1초 Action 완료 → 오른쪽 분기 대사 및 실제 NewDialogue 재생/Stop을 확인했습니다. 재시작 후 설정·에셋 유지와 옵션 초안 변경 → 적용 없이 닫기 → 재열기 시 원래 값 복원을 확인했습니다. 에셋 참조 조회상 MainMenu/테스트 Policy는 테스트 Experience만, 테스트 Experience는 테스트 맵만 참조합니다. 검증은 MCP 객체·스택 조회로 수행했으며 Computer-Use/이미지 캡처는 사용하지 않았습니다.

2026-10-04 검증: 메뉴 테스트 2개와 기존 Dialogue 테스트 35개 통과. 비동기 저장 테스트는 별도 `UnrealEditor-Cmd -NullRHI` 프로세스에서 실행했습니다. PIE에서는 옵션 열기, 음량 초안/적용, 뒤로, `L_Main`으로 Experience 이동을 확인했습니다. 배치는 이미지 캡처 없이 MCP의 런타임 geometry로 검사했습니다.

위젯 이름은 상속된 UObject 속성과 충돌하지 않아야 합니다. 예를 들어 세로 탭 박스는 `Navigation` 대신 `CategoryNavigation`을 사용합니다. `Navigation`은 이미 `UWidgetNavigation` 타입의 기본 엔진 속성이므로 다른 타입의 위젯에 사용하면 자동 바인딩 시 충돌할 수 있습니다.
