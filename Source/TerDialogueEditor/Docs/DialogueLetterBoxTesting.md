# WBP_LetterBox 다이얼로그 테스트

Development/PIE에서 플레이어 콘솔로 실행합니다. 기존 PlayerController/CheatManager를 교체하지 않고 `TerDialogueCheatExtension`이 자동 등록됩니다. Shipping에서는 등록되지 않습니다.

| 명령 | 기능 |
| --- | --- |
| `TerDialoguePlay` | 기본 `PDA_TerDialogue_NewDialogue` 재생 |
| `TerDialogueTestChoices` | 왼쪽/오른쪽 선택 → 1초 테스트 Action 완료 → 서로 다른 결과 대사를 재생 |
| `TerDialoguePlay /Game/Ter/Localization/Dialogue/Scripts/PDA_TerDialogue_Intro` | 지정한 **컴파일된 Dialogue 에셋** 재생. JSON 파일 경로가 아닙니다. |
| `TerDialogueNext` | Manual 대사 펼치기 / 다음 노드 진행 |
| `TerDialogueChoose ChoiceId` | 현재 선택지의 고유 Choice ID 선택 |
| `TerDialogueStatus` | 비동기 로드 여부, Runner 상태, 표시 ID 출력 |
| `TerDialogueStop` | 로드 취소, Runner 중지, UI 제거 |

새 Play는 이전 테스트 세션을 정리합니다. 완료/실패도 위젯·입력·음성·로드를 정리합니다. Output Log에서 `LogTerDialogue` 또는 `DIALOGUE CHEAT`로 필터링하면 로드 경로, 시작, 노드·화자·텍스트, Choice ID와 라벨, 완료/실패를 확인할 수 있습니다.

## UI 연결

`/Game/Ter/UI/WBP_LetterBox`의 부모는 `TerDialogueLetterBoxWidget`입니다. 기존 CommonUI 계층과 상·하단 Border 스타일을 유지합니다.

- `DialogueText`: 기존 CommonTextBlock. 컨트롤러의 Visible Text를 표시합니다.
- Manual 대사: 키보드 키·게임패드 버튼·화면의 마우스 버튼을 누르면 진행합니다. 타이핑 중 첫 입력은 펼치고, 전체 표시 후 입력은 다음 노드로 이동합니다. 길게 누른 키의 반복 입력은 진행하지 않습니다. 마우스 이동·스크롤·스틱 축 입력은 진행 입력이 아닙니다.
- 다음 버튼과 라벨은 제거했습니다.
- `DialogueChoices`: Lower 밖의 ChoiceArea 하단 우측에 표시됩니다. 각 버튼에는 해당 옵션의 FText 라벨을 표시하며, 생성 당시 Presentation ID를 유지하여 오래된 입력을 거부합니다. 선택 중에는 Lower에 직전 Line의 전체 대사를 유지합니다.

일반 대사에서는 위젯 자체가 입력 초점을 받고, Choice에서는 선택지로 초점을 옮겨 기존 탐색·선택을 유지합니다. Timed는 키/클릭으로 건너뛰지 못합니다. Escape·콘솔 키와 Ctrl/Alt/Command 조합은 진행 입력에서 제외하여 메뉴·콘솔·OS 단축키를 보존합니다. 활성 LetterBox는 CommonUI Menu 입력 모드로 게임플레이 입력을 차단합니다.

일반 게임 코드에서도 `Set Presentation Controller`로 연결할 수 있습니다. 치트도 `TerUIManagerSubsystem.PushWidget(Ter.UI.Layer.Menu, WBP_LetterBox)`를 사용하며 Stop·완료·실패 시 같은 레이어에서 제거합니다. 화면에 직접 AddToPlayerScreen하지 않습니다.

`/Game/Ter/Map/Tests/L_UITest`를 열고 PIE로 실행합니다. `B_UITestExperience`의 `Activate Ter UI` Action이 String Table 준비 → Policy·RootLayout 비동기 로드 → UIExtension 등록 → FrontEnd/HUD 및 MainMenu/Menu Push를 완료한 뒤 Experience 활성화를 완료합니다. START를 누르면 같은 레벨에서 메뉴만 닫히며 이후 위 명령을 실행할 수 있습니다. 활성화 전에 Play하면 Not Ready 오류를 출력하며 별도 Policy나 화면을 임의 생성하지 않습니다. 기존 `L_Main`/`L_MainMenu`에는 테스트 UI를 연결하지 않습니다.

테스트 전용 Policy는 `/Game/Ter/UI/Tests/BP_TerUITestPolicy`, RootLayout은 `/Game/Ter/UI/WBP_TerUIRootLayout`입니다. 이전 NetKarma의 HUD·FrontEnd 호스트도 각각 `/Game/Ter/UI/Hud/WBP_TerUIHUDScreen`, `/Game/Ter/UI/FrontEnd/WBP_TerUIFrontEndScreen`으로 이전했고 UIExtension 태그는 `Ter.UI.Extension.*`을 사용합니다. 이 호스트들은 확장 등록용이며 LetterBox 자체를 교체하지 않습니다. 대화 JSON → 컴파일된 Script·String Table → PO 파이프라인과 경로는 변경하지 않습니다.

`/Game/Ter/UI`는 Always Cook 대상으로 등록되어 있습니다. 네이티브 코드의 경로 문자열로 로드하는 LetterBox도 패키징 대상에 포함하기 위한 설정이며, 치트 자체는 여전히 Shipping에서 등록되지 않습니다.

2026-10-04 검증: Editor·Game 빌드, LetterBox 테스트 4개와 AsyncActionBarrier 테스트 1개 통과. 재시작 후 이전된 에셋을 재로드하고, `L_Main` PIE에서 Experience → TerUI RootLayout → MenuLayer → LetterBox 경로로 실제 `NewDialogue`와 양쪽 Choice/Action 분기를 재생했습니다. MCP runtime geometry로 화자 이름 좌측 상단 정렬·선택지 Lower 위 우측 배치를 확인했고 Stop 후 MenuLayer가 비워지는 것도 확인했습니다. 이미지 캡처는 사용하지 않았습니다. 패키징 실행은 별도 검증이 필요합니다.

Provider는 Dialogue Settings 카탈로그의 UObject 클래스를 기본값으로 생성합니다. Actor/Component Provider 및 게임 상태에 의존하는 값은 게임의 정상 Context 등록이 필요합니다. Action 메시지 완료를 가짜로 처리하지 않으므로 실제 수신자가 없으면 기존 Runner의 오류/대기 정책을 따릅니다.

`TerDialogueTestChoices`는 별도의 임시 String Table/Script와 테스트 메시지 수신자를 생성합니다. 선택지 Left/Right 각각의 Action을 로그로 출력하고 1초 후 일치하는 Request ID로 완료합니다. 정상 `TerDialoguePlay`에는 이 수신자를 등록하지 않습니다. Stop·재시작 시 타이머/수신자/임시 테이블도 정리하며, 원본 JSON·PO·프로젝트 에셋을 수정하지 않습니다. 정상 대사에서도 `Choice.target → Action(WaitForCompletion).next → Line`으로 연결하고 게임 측 수신자가 `CompleteAction(RequestId, ...)`을 호출하면 같은 방식으로 분기합니다.

2026-10-05: 테스트 위치를 `L_UITest`/`B_UITestExperience`로 격리했습니다. `L_MainMenu`는 구현 전 Git LFS 원본으로 복원했고 `B_MainExperience`에 추가했던 UI Action 및 전역 DefaultPolicyClass는 제거했습니다. 새 테스트 맵에서 START 후 같은 Root/Menu 스택의 Choice/Action 분기와 실제 NewDialogue 재생·Stop을 검증했습니다. LetterBox 자동 테스트 4개도 새 테스트 Policy/Experience 기준으로 통과했습니다. 위 2026-10-04 기록은 분리 전 이력입니다.

이 LetterBox는 일반 TextBlock 표시 어댑터이며 RichText 태그 렌더링, 화자 초상화와 전용 연출은 포함하지 않습니다. 음성 재생과 실제 배치의 시각 확인은 디바이스에서 별도 확인해야 합니다.
