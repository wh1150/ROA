# Ter Dialogue 확장 사용법

## Sub-Dialogue

Sub-Dialogue 노드의 NEXT는 자식 대화가 Return 또는 End에 도달했을 때 돌아올 부모 노드입니다. 러너가 각 호출의 복귀 위치를 스택에 보관하므로 중첩 호출도 가능합니다. Stop은 호출 스택을 초기화합니다. 안정된 Line/Choice에서 [Snapshot을 SaveGame에 보관](DialogueRuntimeSaveLoad.md)하면 복귀 흐름을 복원할 수 있습니다. 최대 호출 깊이는 32입니다.

## Action 메시지

Action Tag를 지정하면 해당 Gameplay Message 채널로 `FTerDialogueActionRequest`를 발행합니다. 프로젝트에 등록된 `Ter.Dialogue.Action.*` 태그를 사용하세요. 기본 제공 채널은 `Ter.Dialogue.Action.Request`입니다.

게임 측 수신자는 GameplayMessageSubsystem에 이 구조체 타입으로 리스너를 등록합니다. 요청의 Runner, RequestId, NodeId, TargetActor, Parameters를 읽고 게임 동작을 실행합니다.

- FireAndForget: 메시지를 발행한 뒤 다음 노드로 진행합니다.
- WaitForCompletion: 게임 동작이 끝났을 때 `Request.Runner->CompleteMessageAction(Request.RequestId, true, FText())`를 호출합니다. 실패 시 false와 오류 텍스트를 전달합니다.
- 대기 중 Timeout Seconds가 지나면 러너가 실패합니다. 대기 모드에서는 양수의 타임아웃이 필요합니다.
- 완료 책임을 가진 수신자는 하나로 정하세요. 중복 완료 및 이전 요청의 완료는 무시됩니다. 게임 스레드에서 완료하세요.

Action Tag가 없으면 기존 Action ID / Action Handler 방식이 유지됩니다. 메시지 방식의 대기는 기존 `CompletePendingAction`으로 해제할 수 없습니다.

Action Handler가 Pending을 반환할 때는 실행 함수 안에서 `Runner->GetPendingActionRequestId()`를 캡처하고, 비동기 작업 완료 시 `Runner->CompleteAction(CapturedRequestId, true, FText())`를 호출하세요. 완료 시점에 새 Request ID를 읽으면 다른 요청을 완료할 수 있으므로 반드시 실행 시점의 ID를 보관합니다. 기존 ID 없는 `CompletePendingAction`은 동기 실행 중에만 허용되며 비동기 완료에는 사용할 수 없습니다. 레거시 Handler에도 양수의 Timeout Seconds와 World가 필요합니다.

포맷 인자 이름은 FString이며 대소문자를 구분합니다. `{PlayerName}`의 바인딩을 `playername`으로 정의하면 컴파일/번역 검증에서 거부합니다. 기존 생성 에셋은 컴파일러 버전 6으로 다시 컴파일됩니다.

## Presentation 진행

Line의 Advance Policy 기본값은 Manual입니다. Timed로 설정하면 Minimum Display Seconds 이후 자동 진행합니다. Timed에서는 `ContinueDialogue()`가 false를 반환하며 클릭으로 건너뛸 수 없습니다. UI는 `CanContinue()`로 다음 버튼 활성 여부를 결정할 수 있습니다. Timed에는 양수의 시간이 필요합니다. Stop과 실패는 예약된 타이머를 취소합니다.

타이핑·선택지·음성·표시별 입력 검증이 필요한 UI는 [Presentation Controller와 TerUI 위젯 연결](DialoguePresentation.md)을 사용하세요.

## 분기 태그와 ASC

Condition Source가 TargetPlayerASC이면 Context의 TargetActor가 이미 가진 ASC의 태그를 읽습니다. DialogueContextTags이면 Context의 DialogueTags를 읽습니다. 대화 전용 ASC를 생성하지 않습니다. 게임 상태용 태그와 대화 세션용 태그를 구분하세요.

## 번역 키와 JSON 삭제

새 GUID 기반 키는 `Text.G<GUID>` / `Node.G<GUID>` 형식으로 만들어 숫자로 시작하는 세그먼트를 방지합니다. 기존 잘못된 GUID 기반 Line/Choice 키는 Dialogue Editor의 Migrate Legacy Keys로 이전하세요. 사용자 정의 키는 임의로 변경하지 않습니다.

이전은 원문 JSON, 번역용 JSON, PO, archive, manifest를 백업한 뒤 새 키로 동기화합니다. 기존 번역과 fuzzy 표시를 보존하며 충돌이나 미리보기 이후 변경이 발견되면 중단합니다. 이후 Build All Localization을 실행해 LocRes를 재생성하세요.

Delete JSON 또는 소스 목록의 우클릭 메뉴로 등록된 소스 JSON만 삭제할 수 있습니다. 생성된 에셋과 번역 데이터는 자동으로 삭제하지 않습니다. 마지막 삭제는 Restore Deleted JSON으로 복원하고, 이전 삭제본은 `Saved/TerDialogue/Deleted`에서 복구할 수 있습니다.

## UI Text Migration

NKM Localization의 UI Text Migration 버튼 또는 Tools 메뉴에서 실행합니다.

1. Widget Blueprint를 저장하고 컴파일합니다.
2. 검색할 `/Game/...` 폴더, Table ID, String Table 에셋 경로를 지정합니다. UI 이전에는 Localization source JSON이 필요하지 않습니다.
3. Scan / Preview에서 이전 대상 및 제외 항목을 확인합니다. 하위 폴더도 검색합니다.
4. Apply Migration을 승인하면 독립 String Table을 생성/동기화하고 FText를 String Table 참조로 연결한 뒤 Blueprint를 컴파일·저장합니다.
5. Build All Localization으로 PO/LocRes를 재생성합니다.

지원 범위는 WidgetTree의 직접 FText 프로퍼티와 사용자 선언 FText 변수 기본값입니다. 기존 String Table 참조, 빈 텍스트, culture-invariant 텍스트, 동적 바인딩은 건드리지 않습니다. MVVM 확장이 있는 Blueprint는 명시적 검토를 위해 제외합니다. 그래프 리터럴, 중첩 구조체/배열, 런타임 생성 텍스트는 자동 이전 범위가 아닙니다.

기존 테이블 항목을 삭제하거나 namespace를 바꾸는 이전은 거부합니다. 미리보기 이후 변경도 다시 확인합니다. 백업 위치는 성공/실패 메시지에 표시되며 에셋 백업은 `Saved/NKMLocalization/UIBackups`, 텍스트 백업은 `Saved/NKMLocalization/Migrations`에 보관됩니다. 에셋 컴파일/저장 실패 시 백업과 Files.txt를 이용해 복구한 뒤 다시 스캔하세요.

JSON이 소유한 생성형 테이블에는 독립 UI 이전을 적용하지 않습니다. 별도 테이블을 선택하세요. 수동 테이블은 NKM Localization 설정의 String Table Asset Root 하부에 두고 저장하면 JSON/CSV 없이도 Build All에서 수집됩니다. [통합 파이프라인과 데이터 문구 저작](LocalizationAuthoring.md)을 참고하세요.
