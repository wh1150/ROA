# Ter 메인 메뉴와 옵션

- 메인: `/Game/Ter/UI/FrontEnd/WBP_MainMenu`
- 옵션: `/Game/Ter/UI/FrontEnd/WBP_Options`
- UI 전용 테스트 맵: `/Game/Ter/Map/Tests/L_UITest`
- 테스트 Experience: `/Game/Ter/Experiences/B_UITestExperience`
- 테스트 Policy: `/Game/Ter/UI/Tests/BP_TerUITestPolicy`
- START는 `bStartInCurrentLevel=true`로 메뉴만 닫습니다. 외부 맵으로 이동하지 않습니다.

테스트 맵의 World Settings에서 `DefaultGameplayExperience`를 지정합니다. `Activate Ter UI` Action은 String Table 및 Policy/RootLayout 준비 후 `InitialWidgets`를 순서대로 Push합니다: `WBP_TerUIFrontEndScreen` → `Ter.UI.Layer.HUD`, `WBP_MainMenu` → `Ter.UI.Layer.Menu`. 옵션은 메인 메뉴의 자식 오버레이가 아니라 같은 Menu 스택에 Push되고, Back/닫기로 Pop되어 기존 메뉴가 재활성화됩니다. Level Blueprint에서 직접 Create Widget/Add to Viewport하지 않습니다.

`L_MainMenu`는 UI 구현 전 커밋 `85595fa`의 원본으로 복원했고, `B_MainExperience`의 테스트 UI Action도 원복했습니다. 기본 시작 맵/기존 레벨의 GameMode·Experience는 변경하지 않습니다. 전역 DefaultPolicyClass 대신 테스트 Experience에만 Policy를 명시합니다. UI 테스트는 위 테스트 맵을 직접 열고 PIE로 실행하세요. START 이후 같은 레벨에서 `TerDialoguePlay`, `TerDialogueTestChoices`를 실행합니다.

참조 이미지의 중앙 타이틀·하단 메뉴 스트립, 설정 화면의 상단 헤더·좌측 카테고리·우측 목록·하단 작업 바를 UMG Designer에서 편집할 수 있게 구성했습니다. 배경은 별도 외부 이미지 없이 UMG 색면과 실루엣으로 구성합니다.

## 설정

화면: 창 모드, 해상도, 전체 그래픽 품질, 수직동기화, FPS 제한.

사운드: 전체, 음악, 효과음, 대사 볼륨. 조작·게임플레이·접근성·크레딧·프로필은 아직 탭/빈 패널뿐입니다.

변경 사항은 Apply로 저장됩니다. Reset은 기본값을 **초안에만** 넣으며, Back/Escape/게임패드 B는 저장되지 않은 초안을 버립니다. 화면 모드·해상도를 변경한 실제 게임에서는 15초 내 Confirm하지 않으면 되돌립니다. 확인 중 종료·실패에 대비해 새 화면 값은 확인 전 디스크에 저장하지 않습니다. PIE에서는 게임 설정 값만 저장하고 에디터 창의 모드·해상도는 변경하지 않습니다.

설정은 `Saved/Config/<Platform>/GameUserSettings.ini`의 `/Script/TerGame.TerGameUserSettings`에 저장됩니다. 사용자 설정을 공유하거나 원본 Config에 덮어쓰지 마세요.

## 사운드 연결

`/Game/Ter/Audio/UserSettings`의 `SC_TerMusic`, `SC_TerEffects`, `SC_TerDialogue`에 음악/효과음/대사 사운드를 분류하세요. 세 클래스는 프로젝트의 `SC_TerMaster` 아래에 연결되어 있습니다. 신규 기본 사운드는 Effects 클래스를 사용하며 Dialogue Runner의 음성 컴포넌트는 Dialogue 클래스로 재생합니다. 전체 볼륨은 게임 월드의 오디오 장치에 적용되어 별도 Sound Class도 포함합니다. 기존 외부 플러그인의 Sound Class는 재분류하지 않았으므로 카테고리 볼륨에 포함하려면 명시적으로 연결해야 합니다.

볼륨은 `SM_TerUserSettings` 믹스의 해당 Sound Class override로 적용되고, 월드 이동 후 `TerAudioSettingsSubsystem`이 재적용합니다. 다른 믹스를 기본 믹스로 교체하는 게임 코드는 이 사용자 믹스와 함께 동작하도록 연결해야 합니다.

## 검증

`Automation RunTests Ter.FrontEnd`는 음량 정규화·독립 임시 INI 저장/재로드·위젯 바인딩·탭 이동·초안 폐기를 검사합니다. 실제 디스플레이 전환과 청취 결과는 Standalone/패키징된 게임에서 검증해야 합니다.

2026-10-05 분리 검증: Editor·Game 빌드, FrontEnd 테스트 3개와 LetterBox 테스트 4개 통과. `L_UITest` PIE에서 Experience가 Policy/RootLayout을 생성하고 FrontEnd/HUD → MainMenu/Menu를 배치하는 것을 확인했습니다. 옵션 열기·닫기 2회에서 같은 Menu 스택 Push/Pop과 기존 메뉴 재활성화를 확인했고, START 후에도 동일 맵/Experience/Root가 유지됐습니다. 동일 스택에서 Choice → 1초 Action 완료 → 오른쪽 분기 대사 및 실제 NewDialogue 재생/Stop을 확인했습니다. 재시작 후 설정·에셋 유지와 옵션 초안 변경 → 적용 없이 닫기 → 재열기 시 원래 값 복원을 확인했습니다. 에셋 참조 조회상 MainMenu/테스트 Policy는 테스트 Experience만, 테스트 Experience는 테스트 맵만 참조합니다. 검증은 MCP 객체·스택 조회로 수행했으며 Computer-Use/이미지 캡처는 사용하지 않았습니다.

2026-10-04 검증: 메뉴 테스트 2개와 기존 Dialogue 테스트 35개 통과. 비동기 저장 테스트는 별도 `UnrealEditor-Cmd -NullRHI` 프로세스에서 실행했습니다. PIE에서는 옵션 열기, 음량 초안/적용, 뒤로, `L_Main`으로 Experience 이동을 확인했습니다. 배치는 이미지 캡처 없이 MCP의 런타임 geometry로 검사했습니다.

위젯 이름은 상속된 UObject 속성과 충돌하지 않아야 합니다. 예를 들어 세로 탭 박스는 `Navigation` 대신 `CategoryNavigation`을 사용합니다. `Navigation`은 이미 `UWidgetNavigation` 타입의 기본 엔진 속성이므로 다른 타입의 위젯에 사용하면 자동 바인딩 시 충돌할 수 있습니다.
