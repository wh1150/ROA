# 02 — 실행·노드·분기·저장 계약

주요 근거: `TerDialogueRunner.*`, `TerDialogueScriptDataAsset.cpp`, `TerDialogueTypes.h`, `TerDialogueRunnerSave.cpp`. 이 문서의 노드 이름은 C++ enum/JSON 값이다.

## 1. 공식 재생 API

R8 추가(2026-11-09): `CinematicOnly`의 Timed Line도 PlaybackPolicy의 `bPublishSubtitles`(기본 false)를 켜면 자막 메시지를 발행한다. 이벤트 호스트의 transient Policy는 이를 켜고 HUD 숨김은 끈다. 위젯 생성·입력 모드·카메라는 바꾸지 않는다. 음성은 기존 Controller의 비동기 2D 재생이며 표시 시간은 음성 길이로 연장하지 않는다.

Line의 `bContinueImmediately` / JSON `continueImmediately`(기본 false, schema 11)는 `CinematicOnly` Timed Line에만 허용한다. false는 기존 표시 시간 대기, true는 표시·음성을 유지하면서 즉시 다음 노드로 진행한다. Runner가 그래프 cursor와 단일 활성 대사의 ID·타이머를 각각 소유한다. 다음 Line은 이전 대사를 교체하며, SubDialogue Return은 남은 대사를 유지한다. 최상위 End에서는 `WaitingForLineEnd`로 남은 표시 시간을 기다린 뒤 정상 완료하므로 호스트 완료 기록도 그때 수행한다. Stop·실패·취소는 기다리지 않고 정리한다.

기다리지 않는 Line 다음에 Delay/Wait Action/Parallel을 사용할 수 있다. **Parallel 갈래 안의 Line 금지는 유지**한다. 연속 즉시 진행 Line은 곧바로 교체되므로 순차 대사는 대기 Line이나 명시적인 간격으로 저작한다. 자동 대사 큐·별도 Script 시작 Action은 추가하지 않는다. `ClearTimedLine()`은 자막·음성을 지우며, 대기 Line의 그래프 deadline은 유지하고 즉시 진행 Line의 현재 Action은 건드리지 않는다. Action Skip은 기존 계약대로이며 새 대사 스킵 입력은 만들지 않는다.

```cpp
// Actor 메서드의 예. Script/Policy/Player는 호출자가 준비한 값이다.
auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
FTerDialoguePlayRequest Request;
Request.Script = Script;          // TSoftObjectPtr<UTerDialogueScriptDataAsset>
Request.Policy = Policy;          // 로드된 UTerDialoguePlaybackPolicy*
Request.Player = Player;          // UI 사용 시 local PlayerController
Request.TargetActor = this;       // Receiver 등록과 정확히 같은 대상
Request.Owner = this;
Request.Context = Context;        // Context의 TargetActor도 this여야 함
Session = Playback->PlayDialogue(Request);
// Session은 클래스 UPROPERTY(Transient)로 유지한다.
if (Session)
{
    Session->OnStarted.AddDynamic(this, &ThisClass::HandleStarted);
    Session->OnFinished.AddDynamic(this, &ThisClass::HandleFinished);
}
```

필요 헤더는 `Dialogue/TerDialoguePlaybackSubsystem.h`, `Engine/World.h`다. 이벤트 수신은 `UFUNCTION() void HandleStarted();`, `UFUNCTION() void HandleFinished(ETerDialoguePlaybackState State, FText Error);`로 선언·구현한다. 예제는 함수 본문/멤버를 따로 넣는 연동 조각이며 완성된 신규 클래스 파일은 아니다.

- 직접 API는 World와 재생 RequestId를 생략할 수 있다. ID가 있으면 같은 World에서 재사용할 수 없다.
- `PlayDialogue`의 nullptr은 즉시 거부다. Session이 반환됐어도 준비/실행 중 실패할 수 있으므로 OnFinished를 처리한다.
- `OnStarted`에서 Runner 이벤트를 바인딩하면 첫 Line/Action을 놓치지 않는다.
- Context를 생략하면 Subsystem이 만든다. Provider 인스턴스는 게임에서 명시적으로 등록하는 것이 기본이다. `bCreateDefaultProviders`는 개발 편의 옵션이다.
- 기본 Policy UObject에는 UI 클래스/레이어가 없으므로 UI 재생 요청은 유효한 Policy를 준비해야 한다. `CinematicOnly`는 UI 없이 실행할 수 있다.
- 중지: `StopDialogue(Session->RequestId)`. 소유자 해제: `StopDialoguesForOwner(Owner)`.

`Play.Request` 메시지 실행은 `World`를 반드시 지정하고 고유 RequestId와 결과 관찰 리스너를 먼저 준비한다. 메시지 버스는 GameInstance 범위이므로 World 필터가 여러 PIE/world 사이의 오동작을 막는다.

## 2. 상태·상관관계

| 객체 | 상태 |
|---|---|
| Session | Preparing → Running → Completed / Failed / Cancelled |
| Runner | Idle, Loading, WaitingForContinue, WaitingForChoice, WaitingForAction, WaitingForDelay, WaitingForJoin, Completed, Stopped, Failed |

`PresentationId`는 매 표시/복원마다 새로 발급한다. `SessionGeneration`은 재시작/중지/복원 이전 콜백을 거부한다. `RequestId`는 Action 한 번, `SessionId`는 재생 한 번이다. NodeId만으로 비동기 완료를 연결하지 않는다.

| Runner 공개 API/이벤트 | 용도 |
|---|---|
| `OnLineReady`, `OnChoicesReady` | 이미 해결된 ViewData 통지. UI는 일반적으로 Controller를 통해 구독 |
| `OnPresentationInvalidated` | Stop/load/Action 전환 등 이전 표시 토큰 폐기 |
| `OnDialogueCompleted`, `OnDialogueFailed` | Runner 종결. managed 세션은 Session.OnFinished로 취합 |
| `OnUIVisibilityChanged`, `IsUIVisible` | 해당 call frame의 UI 표시 상태 |
| `GetState/GetCurrentLine/GetCurrentChoices/GetCurrentPresentationId` | 현재 조회; 늦은 버튼에 새 ID를 넣어 우회하지 않음 |
| `GetActionResult` | 현재 frame의 완료 결과 조회 |
| `ContinueDialogue/SelectChoice` | 하위 flow API. 사용자 입력은 토큰 검증 Controller를 권장 |
| `RequestActionSkip` | managed Skip hook 연결; standalone에서는 별도 adapter 계약 필요 |
| `CaptureSnapshot/RestoreSnapshot` | 하위 checkpoint API |

Subsystem/Runner 이벤트 콜백 안에서 Stop/새 재생을 호출할 수 있으므로 외부 delegate 후 state/generation 재검사가 필요하다. `CompleteActionWithResult` 같은 native hook과 BlueprintCallable 공개 API를 구분한다.

자동 전이 guard는 256, SubDialogue stack은 최대 32 frames, 병렬 group 중첩은 16, 한 group은 2–16 lanes, 세션 전체 활성 lane 예산은 64다. 한도를 올리기 전에 순환/잘못된 구조가 원인인지 검사한다.

## 3. 노드별 사양

| 노드 | 실행 | JSON 주요 필드 / 핀 |
|---|---|---|
| Entry | 지정된 시작에서 NEXT로 이동 | `next` |
| Line | resolve/format한 대사 표시; Manual 입력 또는 Timed 시간 대기 | `speakerId`, `text`, `advancePolicy`, `minimumDisplaySeconds`, `next` |
| Choice | label들을 포맷해 공개; ChoiceId 선택의 목적지로 이동 | `choices[].choiceId/text/target` / CHOICE |
| Branch | CASE 배열 순서상 첫 일치, 없으면 DEFAULT | `cases[].condition/target`, `default` / CASE, DEFAULT |
| Jump | 같은 Script의 노드로 즉시 이동; return stack 없음 | `target` / JUMP TARGET |
| Action | legacy Handler 또는 ActionTag 메시지; Wait/Forget | `actionTag`, `waitPolicy`, `payload*`, `resultKey`, `next`, `executionFailureTarget` |
| SubDialogue | 다른 compiled Script 로드 후 호출 frame push | `asset`, `next`, `resultExports` |
| Return | 현재 frame 종료, 부모의 NEXT로 복귀 | 종결 노드 |
| End | root이면 전체 완료, child이면 부모로 복귀 | 종결 노드 |
| Delay | game-time n초 후 NEXT; 0이면 즉시 진행 | `seconds`, `next` |
| SetUIVisibility | 이 세션 Dialogue UI 숨김/복원, NEXT | `visible`, `next` |
| Parallel | lane들을 시작하고 명시적 경계까지 실행 | `lanes`, `join` / LANE + JOIN/MERGE BOUNDARY |
| Join | AND: 모든 lane 도착 후 한 번 NEXT | `next` |
| Merge | OR: 첫 성공 도착 후 패자 취소, 한 번 NEXT | `next` |
| Fork (legacy) | Parallel과 같은 런타임 의미 | 읽기/기존 그래프 유지용; 새 팔레트에 없음 |

### Line·Choice

- Line의 TextId와 ContentText는 StringTable identity다. 실제 원문은 JSON의 `text.source`; 생성 에셋은 reference를 저장한다.
- Timed는 Runner/Controller에서 수동 진행을 거부한다. 현재 `ValidateDialogue`는 **유한한 양수 MinimumDisplaySeconds**를 요구한다. Runner 내부에 0을 next Tick으로 처리하는 방어 코드가 있어도 저작/정상 재생에서 0을 허용한다는 뜻이 아니다. Delay의 0초 허용과 구분한다.
- 음성 길이/비동기 로드가 Timed 종료 시점을 바꾸지 않는다.
- Choice에는 자동 임의 선택/건너뛰기가 없다. 최소 옵션 수 등 제약은 compiler/asset validator가 검사한다.
- 직전 Line/speaker를 Choice에도 보여주는 캐시는 PresentationController/LetterBox 책임이다. Runner의 CurrentLine은 Choice 전환 때 초기화된다.

### Branch와 ASC

- `TargetPlayerASC`: Context.TargetActor가 이미 가진 ASC의 OwnedGameplayTags를 읽는다. 대화용 ASC를 새로 부여하지 않는다. 대상 ASC가 없으면 조건은 false다.
- `DialogueContextTags`: Context.DialogueTags를 읽는다. ASC에 태그를 자동 부여하지 않는다.
- `ActionResult`: 현재 call frame의 ResultKey를 읽고 타입 검증된 predicate로 비교한다.
- 일반 GameplayTag 조건은 HasTag, query 형태는 All/Any/None을 평가한다. receiver 매칭의 exact ActionTag 규칙과 다르다.
- CASE는 first match다. 임의 OR/XOR 멀티 입력 종결 노드가 아니다. `bNegate`는 최종 판정을 뒤집는다.

### SubDialogue·Jump

- 자식의 Return 또는 End는 호출 노드 `next`로 복귀한다. nested call도 해당 frame/lane으로 돌아온다.
- 부모 frame에 return node를 보관하므로 Jump를 함수 호출 대신 쓰지 않는다. Jump는 같은 그래프 내 재배치/루프용이다.
- 자식 Script는 unloaded이면 StreamableManager로 비동기 로드하며 중지/재시작 후 late callback은 세대로 거부한다.
- root의 CinematicOnly 계약과 lane의 presentation 금지 조건은 loaded child에도 적용한다.
- CinematicOnly는 Manual Line/Choice 및 UI를 켜는 노드를 거부한다. Hidden 상태로 도달하는 Manual Line/Choice도 거부한다. Timed Line은 UI 없이 데이터/시간 흐름으로 사용할 수 있다.
- UI visibility는 frame-local이며 자식은 부모 값을 상속, 복귀 시 부모 값을 다시 공개한다.
- 자식 결과를 가져오려면 `resultExports`에 child key → caller key를 명시한다. 자동 공유 LastResult는 없다.

## 4. 구조적 병렬 실행

```text
Parallel ─ LANE 0 → Action A (Wait) ─┐
         └ LANE 1 → Delay → Action B ├→ Join (AND) → 다음 Line
         └ BOUNDARY ────────────────┘   설정용 연결, 실행 lane 아님
```

- 동시 실행은 **게임 스레드에서 별도 Runner들이 비동기 대기**하는 구조다. worker thread로 UObjects를 동시에 실행하지 않는다.
- 모든 lane을 구성/시작한 후 동기 도착도 해석한다. 첫 lane의 즉시 완료가 나머지 출력 실행을 누락시키지 않는다.
- Join은 실제 Action 완료가 필요한 lane에서 WaitForCompletion을 써야 기다린다. Forget은 발송 완료이지 애니메이션 종료가 아니다.
- Merge는 성공 선착 경로만 유지하고 다른 runner·timer·load·pending Receiver Action을 취소한다. 이미 적용된 게임 상태를 자동 복구하지 않는다.
- 실패/timeout은 group 실패이며 siblings를 취소한다. Merge가 실패를 무시하는 fallback 레이스는 아니다.
- lane에는 Delay/Action/Branch/Jump/nested Parallel/control-only SubDialogue를 사용할 수 있다. **Line/Choice/SetUIVisibility는 lane 밖**에 둔다.
- cross-lane 배선, 공유/범위 밖 boundary, boundary 전에 End/Return, lane cycle은 validation 대상이다.
- 각 lane은 frame/result/timer/request를 분리하지만 **Context/Providers는 공유**한다. 게임 상태/변수 경쟁을 receiver가 조정해야 한다.
- 부모 결과 키는 `LaneStartNodeId.ResultKey`다. nested group이면 prefix가 누적된다. Join은 성공 lane별 결과, Merge는 승자 결과만 합친다.
- XOR arrival join은 없다. 배타적 흐름은 Choice/Branch를 쓴다.

## 5. 결과 수명

- Wait Action의 `ResultKey` 슬롯은 발송 전 비운다. 재실행에서 이전 결과를 읽지 않는다.
- 결과는 현재 frame에 저장한다. ProducedResultKeys로 이 실행에서 생산한 항목을 구분한다.
- Join/Merge와 명시적 SubDialogue exports를 통해서만 외부 scope로 내보낸다.
- FireAndForget 완료는 작업 tracking만 종료하고 frame 결과/Branch/흐름을 바꾸지 않는다.
- `FTerDialogueStoredActionResult`에는 live Receiver/Runner/request가 없다. ActionTag/Status/OutcomeTag/payload version/payload만 저장 가능한 형태다.

## 6. Snapshot / SaveGame

`FTerDialogueSnapshot::CurrentVersion = 3`. v2에 이어 완료 결과 저장을 추가한 계약이다. 이전 Snapshot 자동 변환은 없으며 명시적 게임 마이그레이션 또는 대화 재시작이 필요하다.

### 캡처 가능한 범위

- 저장된 persistent Script의 안정적인 Line/Choice 대기.
- 현재 script path/DialogueId/NodeId, 호출 frame 전체와 ReturnNodeId, 각 frame UI visibility와 완료 결과.
- runtime graph fingerprint, 남은 timed-line duration, DialogueTags.
- `UTerDialogueValueMapProvider`의 로컬 값: FText/int64/double/Gender와 Provider ID/클래스.

### 캡처하지 않는 범위

- Loading/Action/QTE/Delay/parallel 실행 중, stopped/completed/failed 상태, transient/unsaved Script.
- 즉시 진행 Line, 마지막 대사 종료 대기(`WaitingForLineEnd`), 명시적으로 표시를 지운 대기 Line도 checkpoint가 아니다. 대기 Line의 복원은 Controller 이벤트를 통해 자막을 다시 발행한다. 음성 위치는 복원하지 않으며 기존 재생 경로로 다시 시작한다.
- Actor/ASC/world 상태, 일반 게임 Provider 내부 상태, ActionHandler, 입력/타이핑 진행률/음성 위치, live request/타이머.
- SaveGame 슬롯/메뉴/UI 정책·리시버 재등록 자체.

### 복원 순서

1. 게임의 World/Actor/ASC 저장 상태를 먼저 복원한다.
2. Context/TargetActor/Handler와 Provider를 같은 stable ID/정확한 class로 다시 연결한다. Localization 준비를 보장한다.
3. Runner/Controller를 만들고 이벤트를 먼저 연결한다.
4. `RestoreSnapshot(Snapshot, Context, OutError)`를 호출한다. **StartDialogue를 먼저 호출하지 않는다.**
5. false는 동기 preflight 거부, true는 복원 완료 또는 비동기 load 수락이다. 수락 뒤 비동기 실패는 OnDialogueFailed로 온다.

동기 preflight 실패는 기존 실행과 local values/tags를 보존/롤백한다. 수락된 비동기 복원은 이미 세션을 대체했으므로 나중 실패할 수 있다. loaded Script는 이벤트를 호출 반환 전에 공개할 수 있다.

fingerprint가 바뀐 그래프/바인딩/타이밍/참조는 거부한다. 번역만 변경하면 resolved FText를 다시 얻으므로 fingerprint를 바꾸지 않는다. 에셋 이동/제거는 save migration 대상이다. soft path가 저장됐다는 이유만으로 cook되지는 않는다.

schema 10 이하의 변경하지 않은 compiled Script는 fingerprint 계산에서 신규 `bContinueImmediately` 프로퍼티를 제외해 기존 해시 계약을 유지한다. schema 11로 재컴파일한 그래프는 schema와 데이터가 바뀌므로 과거 snapshot을 자동 이식하지 않는다. 기존 snapshot/새 schema 경계는 런타임 리뷰 대상이며 이번 작업에서 자동화 테스트를 실행하지 않았다.

**현재 Subsystem에는 PlayFromSnapshot 관리 API가 없다.** Runner Restore를 직접 써서 UI/수명을 연결하는 하위 API 수준이다. Session 관리 재생과 통합하려면 별도 설계·검증해야 한다.

## 7. 독립/레거시 Runner API

`CreateDialogueRunner → bind events → StartDialogue`는 남아 있다. `ITerDialogueActionHandler::ExecuteDialogueAction`은 ActionId/Parameters를 받고 Succeeded/Pending/Failed를 반환한다.

Pending이면 handler 실행 당시 `GetPendingActionRequestId()`를 캡처하고 `CompleteAction(CapturedId, ...)`로 끝낸다. ID 없는 deprecated `CompletePendingAction`은 **동기 handler dispatch 중에만** 유효하다. 비동기 콜백에서 현재 ID를 다시 읽어 완료하지 않는다.

`CompleteMessageAction`은 standalone 호환 API이며 호출 UObject의 소유권을 보증하지 않는다. 신규 Receiver는 Subsystem 완료 API를 사용한다. standalone UI visibility/외부 Action 취소는 adapter가 이벤트를 받아 구현해야 한다.
