# QTE 결과 분기와 연출 스킵

## 에디터 설정

1. **Project Settings → Ter Dialogue → Action Schemas**에 ActionTag와 요청 `DefaultPayload`를 등록합니다.
2. 결과를 반환할 경우 `DefaultResultPayload`, `ResultVersion`, `AllowedOutcomes`를 등록합니다. 반환 타입은 USTRUCT이며 하드 UObject 참조·컨테이너·FText는 지원하지 않습니다.
3. Action 노드에서 **WaitForCompletion**, **ResultKey**(예: `QTE`)를 설정합니다.
4. Branch CASE의 **Condition Source = ActionResult**를 선택하고 ResultKey, Field, Comparison, Value를 설정합니다. 예: `QTE / Score / GreaterOrEqual / 80`, `QTE / Status / Equal / Skipped`.
5. CASE 목적지와 DEFAULT를 연결하고 Save + Compile 합니다. 새 필드는 JSON schemaVersion 10을 사용합니다. 기존 JSON은 계속 지원합니다.

`Completed + QTE.Failure`는 플레이 실패이며 정상 대화 분기로 갑니다. `Failed / TimedOut`은 실행 오류입니다. Action의 `ExecutionFailureTarget`에 복구 노드 ID를 입력하면 그쪽으로 이동하며, 비워 두면 세션이 실패합니다.

결과는 호출 프레임별로 저장됩니다. Join 뒤에는 `레인 시작 NodeId.ResultKey`로 조회하며 Merge는 승리 레인만 남깁니다. SubDialogue의 `SubDialogueResultExports`는 **자식 키 → 부모 키**입니다. 자식 결과를 Branch에서 사용할 때는 해당 CASE의 ActionTag도 지정합니다. 동일 ResultKey의 Action을 재실행하면 이전 값은 발송 전에 지워집니다. FireAndForget은 결과를 분기에 사용할 수 없습니다.

## 리시버의 완료 응답

기존 ActionTag 메시지 구독과 `ITerDialogueActionReceiver` 등록은 그대로 유지합니다. 요청의 CompletionOwner/SessionId/RequestId를 확인하고 다음 API로 응답합니다. 반드시 게임 스레드에서 호출합니다.

```cpp
FTerDialogueActionCompletion Completion;
Completion.SessionId = Request.SessionId;
Completion.RequestId = Request.RequestId;
Completion.Status = ETerDialogueActionStatus::Completed;
Completion.OutcomeTag = QTEFailureTag; // 실패한 플레이도 정상 종료
Completion.PayloadVersion = 1;       // 등록된 ResultVersion
Completion.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
auto& Result = Completion.Payload.GetMutable<FTerDialogueUITestQTEResult>();
Result.Score = 0;
Result.FailureCount = 1;
Playback->CompleteReceiverActionWithResult(this, Completion);
```

반환 타입·버전·OutcomeTag가 등록된 계약과 다르면 세션을 실패 처리합니다. 다른 소유자, 중복·이전 요청 응답은 수락하지 않습니다. 기존 bool 완료 API도 유지하지만 결과 계약이 있는 Action은 위 API를 사용해야 합니다.

## 스킵 구현

스키마의 `bAllowSkip`, 노드의 `bAllowActionSkip`, 리시버의 `SupportsDialogueActionSkip`가 모두 허용해야 합니다. QTE처럼 일반 진행 입력을 사용하는 Action은 스키마의 `bConsumesAdvanceInput = true`로 설정합니다. 그러면 LetterBox의 일반 진행 클릭은 스킵으로 전달되지 않으며 별도의 명시적 Skip API를 사용해야 합니다.

리시버는 `Ter.Dialogue.Action.Skip.Request` 채널에 `FTerDialogueActionSkipRequest`를 구독하고 World/SessionId/RequestId/CompletionOwner를 필터링합니다.

```cpp
// 스킵 메시지 핸들러: 자기 작업인지 확인한 뒤 실행합니다.
ApplyFinalState(); // 큐브의 목적 위치, 연출 종료 상태 등
StopTimersAndReleaseInput();
FTerDialogueActionCompletion Completion;
Completion.SessionId = Skip.SessionId;
Completion.RequestId = Skip.RequestId;
Completion.SkipRequestId = Skip.SkipRequestId;
Completion.Status = ETerDialogueActionStatus::Skipped;
// 결과 계약이 있으면 등록된 스킵 OutcomeTag와 타입/버전의 Payload도 채웁니다.
Playback->CompleteReceiverActionWithResult(this, Completion);
```

입력은 `Session->RequestSkip(true)`로 현재 세션에 전달합니다. 반환값 true는 요청 수락 또는 이미 응답 대기 중임을 뜻하며 **완료를 뜻하지 않습니다**. 최종 상태를 적용한 리시버가 Skipped를 반환해야 대화가 이어집니다. 미응답은 Policy의 `SkipAcknowledgementTimeoutSeconds`(기본 2초) 후 기술 오류로 처리합니다. 이 감시는 게임 일시정지와 별개인 실시간 기준입니다.

Cancel은 작업 중단·정리이고 다음 노드를 진행하지 않습니다. Skip과 혼용하지 마세요. FireAndForget은 노드의 `bSkipFireAndForget`를 켜야 명시적 스킵 대상에 포함되며, 완료해도 Runner 흐름에는 영향을 주지 않습니다.

## UI 테스트

개별 QTE / 큐브 스킵 예제와 선택지별 기대 결과는 [테스트 예제 가이드](DialogueQTESkipTestExamples.ko.md)를 참고하세요.

`/Game/Ter/UI/L_UITest`에서 PIE를 실행한 뒤 콘솔에서:

```text
TerDialoguePlay UITestQTEAndSkip
TerDialogueQTEInput true
TerDialogueQTEInput false
TerDialogueSkip
TerDialogueTestQTEAuto
```

- QTE 선택: 성공 입력 두 번이면 성공, false이면 실패, 8초 입력이 없으면 Expired 분기입니다.
- QTE 스킵 선택: `TerDialogueSkip` 후 Skipped 분기로 갑니다.
- 큐브 선택: 6초 이동 중 스킵하면 실제 목적 위치를 적용한 뒤 Skipped 분기로 갑니다.
- Auto 명령은 성공·실패·시간 만료·QTE 스킵·큐브 스킵을 순서대로 검사하고 로그를 남깁니다.

이 예제의 QTE 입력은 콘솔/Blueprint API로 주입합니다. 실제 QTE HUD와 Enhanced Input 바인딩은 게임의 리시버가 구현합니다. UI를 숨겨도 Session API로 스킵할 수 있습니다.

## 저장 및 호환성

완료된 결과는 Line/Choice 안전 지점 Snapshot v3에 포함됩니다. 진행 중 QTE·Action·병렬 그룹 저장은 지원하지 않습니다. 결과 구조체 필드는 별도 SaveGame 플래그 없이 보존합니다. 복원 때 결과 타입·버전도 다시 검증합니다.

이전 저장은 그래프 fingerprint가 일치할 때만 복원됩니다. 그래프/스키마가 바뀐 저장은 명시적 마이그레이션 또는 대화 재시작이 필요하며 자동 보정하지 않습니다.
