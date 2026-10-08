# 01 — 시스템 경계·객체 관계·소스 지도

이 문서는 현재 구현의 소유권과 변경 진입점을 설명한다. 게임용 기본 경로는 **Subsystem 관리 재생**이며 직접 Runner를 만드는 코드는 호환/독립 UI/저장 복원용 하위 API다.

## 1. 모듈 경계

| 모듈/플러그인 | 소유 기능 | 하지 않는 일 |
|---|---|---|
| `TerGame` | 컴파일된 Dialogue 타입, Context/Provider, Runner, Session/Subsystem, 결과·Skip, Presentation, LetterBox, 게임 테스트 리시버 | JSON 저작 UI·소스 컴파일 |
| `TerDialogueEditor` (Editor 모듈) | Slate/EdGraph 편집, RuleSet/경로, JSON parser/compiler, localization adapter, 이전·검증 | 패키지 게임에서 실행 |
| `NKMLocalization` | FNKMTextRef/포맷 타입·검증, StringTable 준비, 문화/번역 런타임 | 노드 흐름·QTE 구현 |
| `NKMLocalizationEditor` | 텍스트 인덱스, 원문/StringTable/Unreal Target/PO 파이프라인, transaction/lock/recovery | 연출 실행 |
| `TerUI`, `CommonUI`, `UIExtension` | Policy, RootLayout, 레이어, 위젯 push/remove, 입력/확장 연결 | Dialogue의 분기/Action 결과 |
| `GameplayMessageRuntime` | 월드 관련 객체들이 쓰는 로컬 메시지 버스 | 복제 RPC나 Action 에셋 자동 로드 |

선언 위치: [TerGame.Build.cs](../../../Source/TerGame/TerGame.Build.cs), [TerDialogueEditor.Build.cs](../../../Source/TerDialogueEditor/TerDialogueEditor.Build.cs), [TerGame.uproject](../../../TerGame.uproject). `TerGameEditor.Target.cs`의 Editor 모듈 포함도 확인한다. 런타임에 Editor 모듈 의존성을 추가하지 않는다.

## 2. 런타임 객체와 수명

```text
Game/PIE UWorld
└─ UTerDialoguePlaybackSubsystem (UTickableWorldSubsystem)
   ├─ ready receiver registry: UObject + TargetActor + exact ActionTags + Generation
   └─ active Sessions[FGuid]
      └─ UTerDialoguePlaybackSession (UObject, 재생 핸들)
         ├─ Request: Script/Policy/Context/Player/TargetActor/Owner
         ├─ loaded Script + loaded UI class + StreamableHandle
         ├─ Runner (root)
         │  ├─ Frames: Script/CurrentNode/ReturnNode/UIVisible/Results
         │  └─ ParallelRunners (lane UObject들, 중첩 가능)
         ├─ PresentationController (타이핑·음성·표시 토큰)
         └─ Widget (TerUI layer에 push된 WBP_LetterBox)

Context: TargetActor + Providers + DialogueTags + optional legacy ActionHandler
Receiver: 게임 Actor/Component/UObject가 직접 소유, Subsystem이 생성하지 않음
```

- Subsystem은 `Game`/`PIE`만 지원한다. 일반 Editor preview 월드에 같은 방식으로 생성된다고 가정하지 않는다.
- `PlayDialogue`는 Session을 만들고 **최소 다음 Tick**에 준비를 시작한다. 반환 직후 이벤트를 바인딩할 수 있다.
- `Session.RequestId`는 **전체 재생 ID**다. Action의 `SessionId`와 같은 값이다.
- Action마다 별도의 `RequestId`를 만든다. 같은 노드 재진입도 새 ID다.
- 표시마다 `PresentationId`를 만든다. NodeId/DialogueId/SessionId 대신 UI 입력 상관관계에 사용한다.
- 종료 후 Subsystem의 active map에서 Session을 제거한다. 상태/결과를 조사하려면 호출자가 Session을 UPROPERTY/BP 변수로 보관한다.
- Runner/Context/Controller/Provider 인스턴스도 GC 추적되는 변수로 보관한다. 비동기 콜백에 원시 포인터만 남기지 않는다.
- Receiver registry는 약한 참조이고 등록 세대를 갖는다. 재등록/제거 전의 콜백은 새 Receiver 계약으로 인정하지 않는다.

## 3. 재생 준비 순서

`PlayDialogue → BeginPreparation → TryStart`의 순서는 다음과 같다.

1. World/ID/Script/Policy/Target/Player/Owner/timeout 검증.
2. Script 비동기 로드. 개발 편의 옵션으로 기본 Provider를 생성할 경우 Provider 클래스도 준비.
3. GameInstance의 `UNKMLocalizationSubsystem` StringTable 준비 완료와 성공 상태 확인.
4. 컴파일된 Script의 런타임 검증. `ExecutionMode`를 알게 된 뒤 UI 필요 여부 결정.
5. 같은 Player의 UI 점유 검사. 기본 거부, 명시적 `bReplaceExisting`일 때 이전 세션 취소.
6. Context 생성 또는 제공받은 Context의 TargetActor 일치 검사.
7. UI 클래스 소프트 로드, `RequiredActions`에 해당하는 Receiver 등록/선택 및 선택적 프리로드.
8. UI 사용 시 Experience가 TerUI Policy를 준비했는지 대기한 후 해당 layer에 Widget push.
9. Runner 및 Presentation 생성·연결. `OnStarted`와 `Play.Started`를 **첫 노드 실행 전에** 알림.
10. Runner 시작. 준비 handle은 살아 있는 객체 참조를 확보한 뒤 해제.

준비 제한은 현재 World game-time deadline/타이머 기반이다. Skip ACK watchdog만 실시간 기준이다. 시간 정책을 바꿀 때 둘을 혼동하지 않는다.

## 4. Experience와 테스트의 분리

- `UTerGameFeatureAction_ActivateTerUI`가 Experience 활성화 흐름과 비동기 장벽에 연결된다. Localization 준비와 Policy/RootLayout/위젯 비동기 완료를 기다린다.
- Dialogue Subsystem은 Experience 데이터 에셋에 넣어 직접 로드하는 대상이 아니다.
- Experience는 UI Policy·InitialWidgets, Receiver Actor/Component의 배치/등록, 필요한 게임 콘텐츠를 준비한다. 재생 요청 `Owner`를 Experience Action으로 두면 해제 때 `StopDialoguesForOwner`로 회수할 수 있다. 자동으로 모든 Action이 이 코드를 수행하는 것은 아니다.
- 테스트 레벨은 `/Game/Ter/UI/L_UITest`. `B_UITestExperience`는 `/Game/Ter/UI/Tests/BP_TerUITestPolicy`를 **명시적으로** 사용한다.
- develop에서 전역 기본 `BP_TerDefaultPolicy`와 `DA_HUDTestExtensions`가 도입됐다. 현재 유지 중이다. 테스트가 전역 Policy를 공백으로 되돌려야 한다는 예전 가정은 폐기됐다.
- 외부 `L_MainMenu`/기존 게임 레벨을 테스트용으로 다시 연결하지 않는다. 테스트 START는 같은 UI 테스트 레벨에 머문다.
- `ActivateTerUI` 인스턴스 Action은 Experience runtime CDO가 소유해야 한다. `UBlueprint`를 Outer로 만들면 Editor에서는 보이더라도 cook 후 Action이 제거될 수 있다.

## 5. 런타임 코드 지도

경로 접두사는 `Source/TerGame/Dialogue/`다.

| 파일 | 변경할 때 확인할 핵심 |
|---|---|
| `TerDialogueTypes.h` | 노드 enum/데이터, 조건, 포맷 바인딩, choice, presentation metadata |
| `TerDialogueScriptDataAsset.h/.cpp` | schema 범위, generated metadata, 그래프/visibility/parallel/result 검증 |
| `TerDialogueSpeakerDataAsset.h/.cpp` | SpeakerId, DisplayNameText, 기본 emotion metadata |
| `TerDialogueRunner.h/.cpp` | 실행 상태, 자동 전이, 이벤트 재진입, call stack, delay/timed/action, lane 그룹 |
| `TerDialogueRunnerSave.cpp`, `TerDialogueSnapshot.h` | 체크포인트·fingerprint·SaveGame 직렬화·비동기 복원 |
| `TerDialogueContext.h/.cpp` | Provider schema와 인스턴스 연결, FText 포맷, target tags, legacy handler |
| `TerDialogueSettings.h/.cpp` | Project Settings의 Provider/Action catalog와 타입 호환 검사 |
| `TerDialoguePlaybackSubsystem.h/.cpp` | 관리 진입점·준비·완료 소유권·UI 점유·취소·Skip watchdog |
| `TerDialoguePlaybackPolicy.h` | 세션 UI·RequiredActions·Receiver 로드 정책·각 timeout |
| `TerDialogueActionReceiver.h/.cpp` | Prepare/SupportsSkip/Cancel/Release 인터페이스, 기본 구현 |
| `TerDialogueActionPayload.h/.cpp` | 요청 schema, 제한된 reflected JSON import/export/value 검증 |
| `TerDialogueActionResult.h/.cpp` | 결과 타입·버전·Outcome·predicate·SaveGame 결과 직렬화 |
| `TerDialoguePresentationController.h/.cpp` | resolved display, grapheme 타이핑, token 검증, LastLine, 선택적 voice |
| `TerDialogueGameplayTags.h/.cpp` | native 대화/요청/세션 알림/Skip 태그 |
| `TerDialogueCheatExtension.h/.cpp` | 개발 재생·상태·choice·QTE 테스트 명령; 일반 카탈로그 아님 |

관련 코드:

- `Source/TerGame/UI/Dialogue/TerDialogueLetterBoxWidget.h/.cpp`: CommonUI/TerUI 입력·화자·선택지 adapter.
- `Source/TerGame/UI/Dialogue/TerDialoguePresentationWidget.h/.cpp`: 일반 UUserWidget용 presentation adapter.
- `Source/TerGame/GameModes/TerGameFeatureAction_ActivateTerUI.h/.cpp`: Experience UI 활성화 Action.
- `Plugins/TerUI/Source/TerUI/Private/UI/Subsystem/TerUIManagerSubsystem.cpp`: Policy 준비·layer push/remove.
- `Source/TerGame/UI/Tests/TerDialogueUITestActor.*`, `TerDialogueUIExpandedTest.cpp`, `TerDialogueUIResultTest.cpp`, `TerDialogueUITestPayload.h`: 실제 메시지 수신 예제.

## 6. Editor 코드 지도

경로 접두사는 `Source/TerDialogueEditor/`다.

| 파일 | 담당 |
|---|---|
| `Private/TerDialogueEditorModule.cpp` | Tools 메뉴/Tab, FormatBinding customization 등록·해제 |
| `Public/TerDialogueGraphEditorTypes.h`, `Private/TerDialogueGraphEditorTypes.cpp` | UObject 그래프/노드, 핀, source text 표시, identity 생성/이전, Details 옵션 |
| `Private/STerDialogueGraphEditor.h/.cpp` | 창 전체 UX, load/save, BuildJson, sidecar, dirty/외부 변경, 삭제·복구, navigation |
| `Public/TerDialogueCompiler.h`, `Private/TerDialogueCompiler.cpp` | RuleSet/schema/parser/compiler, 경로 충돌·owner 검증·증분 캐시 |
| `Public/TerDialogueCompileCommandlet.h`, `Private/TerDialogueCompileCommandlet.cpp` | headless compile/migrate와 publication transaction |
| `Public/TerDialogueLocalizationAdapter.h`, `Private/TerDialogueLocalizationAdapter.cpp` | Dialogue 원문 → 번역 JSON → StringTable 동기화 |
| `Public/TerDialogueTranslationStatus.h`, `Private/TerDialogueTranslationStatus.cpp` | node/choice별 문화 번역 상태 집계 |
| `Public/TerDialogueEditorSettings.h` | RuleSetFile DeveloperSettings |
| `Private/TerDialoguePathSettings.h/.cpp`, `TerDialogueProjectPaths.h` | 경로 UI, inventory, 절대 project base 정규화 |
| `Private/TerDialogueSourceBrowser.h/.cpp` | rule/folder tree, 검색, generated source 역매핑, Jump 후보/연결 |
| `Private/TerDialogueProviderDiscovery.h/.cpp` | registered + discovered BP Provider 후보/명시적 등록 |
| `Private/TerDialogueFormatBindingCustomization.h/.cpp` | Provider/ValueKey 드롭다운, FString header 안전 읽기 |
| `Public/TerDialogueMigration.h`, `Private/TerDialogueMigration.cpp` | 의미 불변 schema 업그레이드 계획/적용 |
| `Private/Tests/` | compiler, authoring, path, browser, payload/result, publication, migration 회귀 |

## 7. 변경 범위 판별

- 노드 타입/JSON 변경: `Types → Asset Validate → Runner → Compiler Parse → Graph BuildJson/Pins/Details → schema → Tests`가 하나의 변경 묶음이다.
- Action 계약 변경: `Settings/Schema → Payload/Result Validate → Runner → Subsystem → Receiver → Editor → Snapshot` 영향 확인.
- UI 변경: Runner의 결과 타입을 재해석하지 말고 Controller/Widget에서 처리. layer/cook/Blueprint BindWidget 이름을 확인.
- 경로 변경: source와 generated를 독립적으로 확인. source 이동을 uasset 이름만 바꿔 완료한 것으로 처리하지 않는다.
- Localization 공용 기능은 NKMLocalization에 위치한다. Dialogue 전용 우회로로 PO/transaction/lock을 복제하지 않는다.
