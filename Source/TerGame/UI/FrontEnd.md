# Ter 메인 메뉴와 옵션

## 메인 메뉴 빈 영역의 포커스 (2026-10-28)

`WBP_MainMenu`의 엔진 기본 속성 `DesiredFocusWidget.WidgetName`을 `StartButton`으로 저장했다.
별도 BP 변수/노드를 만든 것은 아니며, 실제 Details 패널에서의 표시 위치는 확인하지 않았다.
메뉴 자체에 포커스가 잡히면 엔진의 UUserWidget 경로가 시작 버튼으로 넘긴다.
Designer의 최상위 `MenuRoot` Overlay는 Visibility를 `Visible`로 두어 빈 영역도 히트 테스트한다.
자식 버튼은 기존처럼 클릭 가능하며 레이아웃/애니메이션/C++ 입력 모드는 변경하지 않았다.
이 설정은 빈 클릭으로 포커스를 잃은 뒤의 기본 복귀 대상이며 마지막 선택 항목을 별도 저장하지 않는다.

- 메인: `/Game/Ter/UI/FrontEnd/PauseMenu/WBP_MainMenu`
- 옵션: `/Game/Ter/UI/FrontEnd/PauseMenu/WBP_Options`
- UI 전용 테스트 맵: `/Game/Ter/UI/L_UITest`
- 테스트 Experience: `/Game/Ter/Experiences/B_UITestExperience`
- 테스트 Policy: `/Game/Ter/UI/Tests/BP_TerUITestPolicy`
- 실제 시작 맵: `/Game/Ter/Map/L_MainMenu`
- START 목적지: `/Game/Reconstruction/Maps/Art/BG/Demo_Baked/Matrix_XI_Demo_P_Baked`

테스트 맵의 World Settings에서 `DefaultGameplayExperience`를 지정합니다. `Activate Ter UI` Action은 String Table 및 Policy/RootLayout 준비 후 `InitialWidgets`를 순서대로 Push합니다: `WBP_TerUIFrontEndScreen` → `Ter.UI.Layer.HUD`, `WBP_MainMenu` → `Ter.UI.Layer.Menu`. 옵션은 메인 메뉴의 자식 오버레이가 아니라 같은 Menu 스택에 Push되고, Back/닫기로 Pop되어 기존 메뉴가 재활성화됩니다. Level Blueprint에서 직접 Create Widget/Add to Viewport하지 않습니다.

`L_MainMenu`는 `BP_MainMeunGameMod` → `B_MainMenuExperience`의 `Activate Ter UI` Action으로 실제 `BP_TerDefaultPolicy`, RootLayout, HUD와 메인 메뉴를 활성화합니다. START는 `DA_MainExperienceTravel`을 통해 `Matrix_XI_Demo_P_Baked`를 `B_MainExperience`와 함께 엽니다. 목적지는 Asset Manager의 Map 목록과 Packaging의 MapsToCook에 명시적으로 등록합니다. UI 단독 검증은 위 테스트 맵을 직접 열고 PIE로 실행하세요.

메인 메뉴는 옵션 UI와 같은 공용 부품(`UIStyle.md`)을 쓰며 자체 배경이 없습니다(이후 3D 월드 씬이 뒤에 보이는 것을 전제). 화면 가운데에 `GameTitle`이 있고, 그 아래(위 여백 128)에 `WBP_Panel_Frame`(`MenuFrame`, `BS_Panel_Main`) 안 폭 336 열에 시작·설정·종료가 카테고리 탭 스킨(`BTN_Style_CategoryTab`)으로 놓입니다. 포커스된 항목은 흰색으로 반전되고 브래킷이 고정되며, 위아래 포커스는 처음과 끝에서 순환합니다. `MenuStatus` 상태 문구가 표시됩니다.

## 일시정지(ESC) 흐름

- 선택 패널 `WBP_PauseMenu`(`UTerPauseMenuWidget`): 인벤토리 / 시스템 설정. 인벤토리는 메뉴를 닫고 `Ter.Player.Input.UI.Inventory` 입력 태그를 ASC에 보내 기존 `GA_UIOpen`을 실행합니다.
- 시스템 설정 `WBP_SystemMenu`(`UTerSystemMenuWidget`): 저장하기 / 불러오기 / 옵션 / 타이틀로 돌아가기 / 게임 종료. 같은 Menu 스택에 Push됩니다.
- 저장·불러오기 `WBP_SaveSlotPopup`(`UTerSaveSlotPopupWidget`, Modal 레이어): 수동 슬롯 1~10과 저장 시각. 빈 슬롯 저장은 즉시, 덮어쓰기·불러오기·타이틀·종료는 `WBP_ConfirmDialog`(`UTerConfirmDialogWidget`, Modal) 확인을 거칩니다.
- 뒤로(B / Esc)는 한 단계씩만 돌아갑니다: 드롭다운·팝업·다이얼로그 → 옵션 → 시스템 설정 → 선택 패널 → 게임. 열린 콤보박스 목록은 Slate 메뉴라 위젯 포커스 경로 밖에 있으므로, 옵션 위젯이 등록한 입력 전처리기가 B/Esc를 받아 목록만 닫습니다.
- 패드 Start/Menu는 어느 단계에서든 일시정지 메뉴 전체를 닫습니다(`ATerPlayerController::ClosePauseMenu`).
- 스타일: 선택 패널과 시스템 설정은 옵션 화면과 같은 배치입니다(반투명 검정 0.78 전체 화면, 왼쪽 여백 96·위 56에 폭 344 `WBP_Panel_Frame`, 그 안에 30pt 제목, 1px 구분선, 카테고리 탭 스킨 항목, 오른쪽 아래 키 힌트). 세이브 슬롯 팝업은 패널 프레임 안 옵션 행 스킨 버튼(`UTerUIButtonSkin::Wrap`)입니다. 포커스 표시는 모두 스킨이 그립니다(`UIStyle.md`).
- 록온 HUD(`UTerTargetInfoWidget::AddHUDToPlayerScreen`, 대상·아머 HUD 표면)는 레이어 태그로 등록하고, 루트 BP의 `AttachLayerWidget` 이벤트가 HUD 호스트에 배치합니다. `MenuLayer`/`ModalLayer`는 HUD 호스트 위에 그려집니다. 표시 전용 루트는 `HitTestInvisible`을 유지해 메뉴 입력을 가로채지 않습니다.
- CommonUI는 입력 장치(마우스·키보드·패드)가 바뀔 때마다 `GetDesiredFocusTarget()`으로 포커스를 다시 잡습니다. 선택 패널·시스템 설정·메인 메뉴는 현재 포커스된 버튼을 그대로 돌려주므로, 장치 전환 직후에도 누르던 버튼에서 포커스가 빠지지 않습니다(예전에는 인벤토리로 튀어 마우스 클릭이 취소되고 패드 A가 인벤토리를 눌렀음).

## 설정

화면은 3단 구조입니다: 왼쪽 카테고리 세로 목록(`CategoryList`), 가운데 선택한 카테고리의 항목(`SettingsPages`), 오른쪽 포커스된 항목의 설명(`DescriptionTitle`/`DescriptionText`, 밝기 보정 아이콘 `BrightnessPanel` 포함, `BS_Panel_SubGroup` 프레임 `DescriptionFrame` 안). 세 열은 메인 패널 프레임 `OptionsFrame` 안에 있고 열 사이에는 1 unit 구분선(`CategorySeparator`, `DescriptionSeparator`)이 있습니다. 배경 `OptionsRoot`는 반투명 검정(알파 0.78)이라 게임 중에는 게임 화면이 희미하게 보입니다. 색은 `MPC_UI_Global` 팔레트(흰색 강조, 짙은 남색 표면, 무채색)만 씁니다.

카테고리: 언어 · 게임 · 카메라 · 화면 · 사운드 · 기타 · 조작설정. 포커스는 카테고리 ↔ 항목 ↔ 선택 팝업 순으로 이동합니다. 카테고리 버튼은 포커스를 받고 위아래로 순환하며, 포커스가 닿은 카테고리의 항목이 바로 보입니다. 결정(A/Enter) 또는 오른쪽으로 항목에 들어가고, 항목도 카테고리 안에서 위아래로 순환합니다. 뒤로(B/Esc)는 팝업 → 항목 → 카테고리 → 옵션 닫기 순서입니다. 페이지는 인덱스가 아니라 `LanguagePage`·`CameraPage`·`ScreenPage`·`AudioPage`·`ControlsPage`·`PlaceholderPage` 위젯으로 선택합니다. 게임·기타는 아직 항목이 없어 placeholder("아직 없음")를 보여 줍니다.

언어: NKMLocalization `SupportedCultures`(ko/en) 중에서 선택하고 선택 즉시 `SetCurrentCulture(..., true)`로 저장합니다. 에디터(PIE)에서는 에디터 UI 언어와 에디터 설정을 바꾸지 않도록 에디터의 게임 언어 미리보기(`FTextLocalizationManager::EnableGameLocalizationPreview`)로 게임 텍스트만 바꾸며, PIE가 끝나면 에디터가 미리보기를 끕니다(`UTerPIESettingsSubsystem`).

카메라: 좌우/상하 반전, 좌우/상하 회전 속도(`LookSpeedX/Y`, 장치 감도에 곱해 `UTerInputModifierUserLookSettings`가 적용). 기본 거리·전투 중 거리·줌 속도는 저장만 하고 아직 카메라가 읽지 않습니다(사용자 조절 기능이 없음).

화면: 밝기(감마 1.7~2.7, `UTerGameUserSettings::ApplyDisplayGamma`가 Game/PIE 월드의 게임 뷰포트에만 `FSceneViewport::SetGammaOverride`로 적용하며 에디터 뷰포트가 쓰는 `GEngine->DisplayGamma`는 바꾸지 않음, 월드 BeginPlay마다 재적용, 포커스·조절·호버 중 설명 열의 `BrightnessPanel` 보정 아이콘 표시), 해상도, 화면 모드, 모니터 선택(`FDisplayMetrics` 모니터 작업 영역으로 창 이동), 수직 동기화, 그래픽 프리셋 낮음/중간/높음(Scalability 1/2/3, 개별 변경 시 사용자 설정). 창·해상도·모니터·VSync 행은 windowed mode를 지원하지 않는 플랫폼에서 숨깁니다.

사운드: 배경음악, 효과음, 대사 볼륨과 사운드 출력 장치(`UAudioMixerBlueprintLibrary`, 빈 값은 시스템 기본값). 전체 볼륨 값은 유지되지만 UI에는 노출하지 않습니다.

조작설정: 마우스/게임패드 감도, 스틱 데드존, 진동 사용/강도, 키보드·마우스·게임패드 키 리맵. 리맵은 Enhanced Input 사용자 프로필에 즉시 저장합니다. 목록에 올릴 IMC는 프로젝트 설정 `Ter Input`(`UTerInputSettings::PlayerInputConfig`, `DefaultGame.ini`, 현재 `DA_InputConfig_PlayerDefault`)의 `DefaultMappings` 전부이며, 메인 메뉴에서도 등록하므로 Pawn이 없어도 목록을 구성합니다. 이 값은 `ATerPlayerController`의 `InputConfig`와 같은 에셋으로 유지합니다. 행 이름·분류는 IA(또는 IMC 매핑 덮어쓰기)의 Player Mappable Key Settings `DisplayName`/`DisplayCategory`, 오른쪽 설명은 IA의 `Description > Action Description`에 쓴 문장 + 공통 안내문이고, 비어 있으면 공통 안내문만 표시합니다. 새 리맵 키는 IA(Player Mappable Key Settings의 Name·Display Name·Category·Action Description 입력) + 그 config의 IMC 매핑만 추가하면 되고 UI 코드는 고치지 않습니다. 키 목록은 `WBP_OptionsControls`의 `KeyBindingsList`(DynamicEntryBox)가 Entry Widget Class(`WBP_OptionsKeyBindingsRow`, `UTerSettingsKeyBindingRow`)로 동작마다 한 행을 만들며, 행 외형은 이 WBP 하나에서 수정합니다. 행은 동작 이름과 주/보조 키 칸(`KeyBindingMainButton`/`KeyBindingSubButton`)을 가지며, 키는 현재 입력 장치(키보드·마우스 또는 연결된 패드 계열)의 키 아이콘(`KeyBindingMainIcon`/`KeyBindingSubIcon`, 키 힌트와 같은 아이콘 매핑)으로 표시하고 아이콘이 없는 키와 미할당은 텍스트로 표시합니다. 키 칸에 호버·포커스하면 배경 이미지가 왼쪽에서 오른쪽으로 펼쳐지고(`WGA_MainHover`/`WGA_SubHover`, 해제 시 역재생), 입력 대기 중인 칸은 펼친 상태를 유지합니다. 새 키가 같은 장치의 다른 칸(다른 동작 또는 같은 동작의 다른 칸)에서 쓰이던 키이면, 그 칸을 미할당(빈 키)으로 바꾸고 새 키를 저장합니다. `UnMapPlayerKey`는 기본 키로 되돌리므로 빈 키를 직접 할당하며, 표시·중복 판정은 현재 키만 사용합니다(미할당 칸에 기본 키를 대신 표시하지 않음). 현재·기본 키가 모두 없는 슬롯은 다음 할당에 재사용합니다. `WBP_Options` 클래스 기본값의 `HiddenKeyMappings`(기본: `InventoryPreviousModule`, `InventoryNextModule`)는 메뉴 전용 고정 입력이라 목록과 중복 검사에서 제외합니다. 키 하나에 동작 하나만 할당하며 LB/RB+버튼이나 Ctrl/Alt/Shift+키 같은 조합 입력은 지원하지 않습니다(Shift 등도 단독 키로 할당). 게임패드도 같은 목록에서 패드 버튼 아이콘으로 표시·리맵하며, 중복 처리 규칙은 키보드와 같습니다. 컨트롤러 그림(`UTerControllerDiagramWidget`)은 표시하지 않습니다. 입력 대기 중에는 `EInputPreProcessorType::PreEngine` 입력 전처리기가 CommonUI보다 먼저 키를 받으므로 A 버튼도 할당할 수 있습니다. 저장된 키 프로필에 남아 있지만 현재 IMC에 없는 매핑(예: 예전 `Ter.Jump`)은 목록과 그림에서 숨깁니다.

슬라이더(`UTerStepSlider`)는 0~10 단계 핍입니다. 마우스를 올리면 그 단계까지 미리보기로 차오르고 클릭·드래그로 확정합니다. 패드/방향키 좌우는 한 단계씩 움직이고 위아래는 일반 네비게이션입니다. 슬라이더를 움직이지 않은 값은 저장할 때 단계에 맞춰 덮어쓰지 않습니다.

키 안내(`UTerKeyHintWidget`)는 `[B]`·`[ESC]` 같은 텍스트 대신 Foundation `Controller_Icon` 텍스처를 표시하고, CommonInput 장치 전환 시 키보드/Xbox/PlayStation/Nintendo 아이콘으로 바뀝니다. 경로 선택은 `TerUIKeyIcons::ResolveIconPath` 한 곳에 있습니다.

키 행의 포커스가 바뀌면 `SettingsScroll->ScrollWidgetIntoView`를 호출하여 방향키/D-pad 탐색 시 선택 행이 항상 보이게 합니다. 리맵은 선택 팝업과 같은 중앙 패널(`RebindModal`: 어두운 배경, 560 폭 패널, 파란 제목, 구분선)로 입력을 기다리고, KBM 목록은 중복·미할당 행을 노란색으로 표시합니다.

드롭다운 UI는 쓰지 않습니다. 선택형 항목(`UTerSettingsChoiceButton`: 언어·해상도·화면 모드·모니터·그래픽 프리셋·사운드 출력)을 결정하면 중앙 팝업(`ChoicePopup`)이 열리고, 위아래(순환)로 고른 뒤 결정하면 바로 반영됩니다. 팝업에서 뒤로는 변경 없이 닫습니다.

적용 버튼은 없습니다. 항목에서 값을 바꾸면 즉시 반영·저장됩니다. 하단 바에는 전체 초기화(Backspace / 패드 X·□), 카테고리 초기화(R / 패드 Y·△), 결정(Enter / A·✕), 뒤로(Esc / B·○)가 항상 표시됩니다. 두 초기화 모두 `ConfirmDialogClass`(`WBP_ConfirmDialog`, Modal 레이어) 경고 팝업을 거치며 기본 포커스는 취소입니다. 카테고리 초기화는 현재 카테고리만(조작설정은 활성 키 프로필 포함), 전체 초기화는 모든 설정과 키 설정을 기본값으로 되돌립니다. 화면 모드·해상도·모니터를 변경한 실제 게임에서는 15초 내 Confirm하지 않으면 되돌립니다. 확인 중 종료·실패에 대비해 새 화면 값은 확인 전 디스크에 저장하지 않습니다. PIE에서는 게임 설정 값만 저장하고 에디터 창의 모드·해상도·모니터는 변경하지 않습니다.

설정은 `Saved/Config/<Platform>/GameUserSettings.ini`의 `/Script/TerGame.TerGameUserSettings`에 저장됩니다. `DefaultEngine.ini`의 `GameUserSettingsClassName`이 이 클래스를 엔진 싱글턴으로 등록합니다. 사용자 설정을 공유하거나 원본 Config에 덮어쓰지 마세요.

간격은 모두 8의 배수입니다. 항목 행은 64 unit 높이와 8 unit 행간이며, 행 컨테이너(`<항목>Frame` = `WBP_Option_Row_Container`, 기존 `<항목>Row`가 `Slot_Controller`에 들어감) 안쪽 좌우 24 unit 패딩, 레이블-컨트롤 24 unit 간격입니다. 레이블은 남은 폭을 채우고 컨트롤은 같은 오른쪽 끝에 맞춥니다(슬라이더 360 + 16 + 값 48 = 선택형·토글 424). 카테고리 열은 280, 설명 열은 440, 열 사이 여백은 32, 카테고리 버튼은 64 높이(`Tab<이름>Skin`)입니다. 포커스되거나 마우스가 올라간 행은 흰색으로 반전되고(글자·게이지·체크박스도 반전) 나머지는 옅은 표면색입니다. 슬라이더는 `M_UI_Tech_Gauge` 분할 게이지입니다. 카테고리를 바꾸면 그 페이지 행들이 차례로 부팅 깜빡임을 재생합니다. `OptionsRoot`는 부모 Overlay를 가득 채우므로 활성 페이지의 Desired Size와 관계없이 옵션 창 크기가 고정됩니다.

## 사운드 연결

`/Game/Ter/Sound/UserSettings`의 `SC_TerMusic`, `SC_TerEffects`, `SC_TerDialogue`에 음악/효과음/대사 사운드를 분류하세요. 세 클래스는 프로젝트의 `SC_TerMaster` 아래에 연결되어 있습니다. 신규 기본 사운드는 Effects 클래스를 사용하며 Dialogue Runner의 음성 컴포넌트는 Dialogue 클래스로 재생합니다. 전체 볼륨(옵션의 `MasterVolume` 행, 0~10단계)은 사용자 Sound Mix로 `SC_TerMaster`에 적용되고 하위 세 클래스에 곱해집니다. `SC_TerMaster` 아래에 없는 Sound Class(엔진 기본 Master 등)는 전체 볼륨의 영향을 받지 않습니다. 기존 외부 플러그인의 Sound Class는 재분류하지 않았으므로 카테고리 볼륨에 포함하려면 명시적으로 연결해야 합니다.

볼륨은 `SM_TerUserSettings` 믹스의 해당 Sound Class override로 적용되고, 월드 이동 후 `TerAudioSettingsSubsystem`이 재적용합니다. 다른 믹스를 기본 믹스로 교체하는 게임 코드는 이 사용자 믹스와 함께 동작하도록 연결해야 합니다.

## 검증

`Automation RunTests Ter.FrontEnd`는 사용자 설정 싱글턴 등록, 입력값 정규화, 그래픽 프리셋, 음량 정규화·독립 임시 INI 저장/재로드·위젯 바인딩·카테고리 페이지 전환·즉시 반영(임시 INI 저장)·카테고리 초기화를 검사합니다. 실제 디스플레이 전환, 콘솔별 그래픽 프로파일과 청취/진동 결과는 Standalone·패키징·실기에서 검증해야 합니다.

2026-10-17 옵션 3단 개편 검증: Editor 빌드, `Ter.FrontEnd` 테스트 5개 통과(`UnrealEditor-Cmd -NullRHI`). `L_UITest` PIE에서 카테고리 위아래 순환과 포커스에 따른 페이지 전환, 결정으로 항목 진입, 항목 순환, 그래픽 프리셋 팝업 열기 → 선택 즉시 저장(Scalability 2) / 뒤로 시 변경 없음, R → 경고 팝업(기본 포커스 취소) → 확인 시 화면 카테고리 기본값 복원, Esc로 항목 → 카테고리, KBM 키 행 12개와 보조 슬롯 이동, 패드 입력 전환 시 목록 → 컨트롤러 그림 전환과 그림 포커스·첫 레이블 설명 표시를 확인했습니다. 패드 A로 그림 레이블 결정 → 입력 대기 → 버튼 맞바꾸기, 입력 대기 중 A 할당, 실제 화면 표시(레이아웃·색), 마우스 조작은 아직 확인하지 않았습니다(작업 중 GPU 타임아웃과 갑작스러운 종료로 런타임 확인을 중단). PIE에서 옵션을 처음 열 때 포커스가 비어 있는 것은 에디터 전용 CommonUI 조건(PIE 뷰포트가 포커스 경로에 없으면 포커스를 옮기지 않음) 때문으로 보이며, 기존 메인 메뉴도 같은 상태였습니다.

2026-10-15 ESC 메뉴·옵션 개편 검증: Game/Editor 빌드, `Ter.FrontEnd` 테스트 5개(StepSlider 포함) 통과. `Matrix_XI_Demo_P` PIE에서 패드 Start로 선택 패널 열기 → 시스템 설정 → 옵션, Esc 3회로 옵션 → 시스템 설정 → 선택 패널 → 게임 재개(일시정지 해제) 확인. 저장 팝업(슬롯 10개)은 B로 팝업만 닫힘, 언어 드롭다운을 연 상태의 B는 목록만 닫힘, RB 2회로 화면 → 사운드 → 기타 이동 시 탭 버튼에 포커스가 가지 않음, D-pad 좌로 슬라이더 10 → 8 초안 변경(저장값 유지), 옵션 안에서 Start로 전체 닫힘을 확인했습니다. PIE에서는 메뉴가 닫힌 상태의 Esc가 에디터의 PIE 종료 단축키로 먼저 처리됩니다. 화면 표시(레이아웃·아이콘·패드 리더라인 앵커), 마우스 호버 미리보기, 실제 저장/불러오기, 타이틀/종료 다이얼로그, 인벤토리 버튼, 밝기·모니터·출력 장치 실제 전환은 아직 육안·실기로 확인하지 않았습니다.

2026-10-17 조합 키 제거·밝기·메인 메뉴 검증: Editor·Game 빌드, `Ter.FrontEnd` 테스트 7개 통과(밝기 적용 후 `GEngine->DisplayGamma` 불변 확인 포함), `RenderPreviews`의 `MainMenu.png`로 배경 없는 메인 메뉴 배치 확인. PIE에서 실제 밝기 변화(게임 뷰포트만 변하는지)와 메인 메뉴 포커스 강조·순환은 아직 확인하지 않았습니다.

2026-10-05 분리 검증: Editor·Game 빌드, FrontEnd 테스트 3개와 LetterBox 테스트 4개 통과. `L_UITest` PIE에서 Experience가 Policy/RootLayout을 생성하고 FrontEnd/HUD → MainMenu/Menu를 배치하는 것을 확인했습니다. 옵션 열기·닫기 2회에서 같은 Menu 스택 Push/Pop과 기존 메뉴 재활성화를 확인했고, START 후에도 동일 맵/Experience/Root가 유지됐습니다. 동일 스택에서 Choice → 1초 Action 완료 → 오른쪽 분기 대사 및 실제 NewDialogue 재생/Stop을 확인했습니다. 재시작 후 설정·에셋 유지와 옵션 초안 변경 → 적용 없이 닫기 → 재열기 시 원래 값 복원을 확인했습니다. 에셋 참조 조회상 MainMenu/테스트 Policy는 테스트 Experience만, 테스트 Experience는 테스트 맵만 참조합니다. 검증은 MCP 객체·스택 조회로 수행했으며 Computer-Use/이미지 캡처는 사용하지 않았습니다.

2026-10-04 검증: 메뉴 테스트 2개와 기존 Dialogue 테스트 35개 통과. 비동기 저장 테스트는 별도 `UnrealEditor-Cmd -NullRHI` 프로세스에서 실행했습니다. PIE에서는 옵션 열기, 음량 초안/적용, 뒤로, `L_Main`으로 Experience 이동을 확인했습니다. 배치는 이미지 캡처 없이 MCP의 런타임 geometry로 검사했습니다.

위젯 이름은 상속된 UObject 속성과 충돌하지 않아야 합니다. 예를 들어 세로 탭 박스는 `Navigation` 대신 `CategoryNavigation`을 사용합니다. `Navigation`은 이미 `UWidgetNavigation` 타입의 기본 엔진 속성이므로 다른 타입의 위젯에 사용하면 자동 바인딩 시 충돌할 수 있습니다.

공용 확인창 `WBP_ConfirmDialog`(초기화 경고, 저장 덮어쓰기, 타이틀·종료)도 같은 부품을 씁니다: 560 폭 `WBP_Panel_Frame`(`DialogFrame`)에 흰 제목, 1 unit 구분선, 자동 줄바꿈 본문, 오른쪽 정렬 액션 스킨 버튼(키 힌트를 담음). 포커스된 버튼은 외곽선과 브래킷이 강조됩니다.

`Automation RunTests Ter.FrontEnd.RenderPreviews`는 렌더링이 가능한 에디터에서 컨트롤러 그림(Xbox/PlayStation), 확인창, 조작설정 화면과 입력 재할당 패널을 화면 캡처 없이 오프스크린으로 그려 `Saved/FrontEnd/Previews/*.png`로 저장합니다. NullRHI에서는 건너뜁니다. 프리뷰에는 플레이어가 없어 키보드 목록 상태가 그려지며, 키 아이콘은 텍스처 스트리밍 전이라 체크무늬로 보일 수 있습니다.

## 로딩 화면

맵 이동 로딩 화면은 `DefaultGame.ini`의 `CommonLoadingScreenSettings.LoadingScreenWidget`이 가리키는 `/Game/Ter/UI/LoadingScreen/WBP_TerLoadingScreen`(`UTerLoadingScreenWidget`)입니다(기존 Lyra `W_LoadingScreen_Host` 대체). 디자이너 루트가 없으면 위젯이 직접 트리를 만듭니다: 불투명 검정 `Backdrop`, 오른쪽 아래(여백 64/56) 56 크기 `LoadingIndicator`, 가운데 아래 `ReasonText`. 같은 이름의 디자이너 위젯을 두면 그쪽이 바인딩됩니다.

무한 게이지는 UI 머티리얼 `M_TerLoadingMorph`입니다. SDF 외곽선이 동그라미 → 세모 → 네모로 1.2초마다 모핑하며 천천히 회전하고, 색은 `ShapeColor` 파라미터(기본 파랑)입니다. `ReasonText`는 `ULoadingScreenManager::GetDebugReasonForShowingOrHidingLoadingScreen()`(기존 Lyra 디버그 문구)를 `ReasonTextStyle`(기본 `CTS_BodySmall`)로 표시하며, Shipping/Test 빌드에서는 코드가 컴파일되지 않고 위젯도 접힙니다(`UTerLoadingScreenWidget::ShowsLoadingReason`).

맵 로드(`OpenLevel`) 구간은 게임 스레드가 막혀 화면이 처음 한 번만 그려지므로 그동안 게이지는 멈춰 보이고, 이후 Experience 로딩처럼 프레임이 도는 구간에서 움직입니다.
