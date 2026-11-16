# 03 — Receiver·Action·QTE·Skip·로드 정책

게임 연출 개발자가 구현해야 할 계약이다. Dialogue 그래프는 실행 지시/순서/결과 분기를 저작한다. 큐브 이동, 애니메이션, 카메라, QTE 입력·판정·보상, 에셋 선택/로드는 Receiver의 실제 구현이다.

## 1. 프로젝트 태그와 타입 등록

Dialogue Editor의 ActionTag, Action schema와 결과 조건의 ActionTag 선택 필터는 `Ter.Dialogue`다. 이 설정은 에디터 선택 목록만 제한하며 런타임 태그 판정은 바꾸지 않는다.

새 메시지 Action은 프로젝트 GameplayTag에 태그를 등록한다. 권장 기존 규칙은 `Ter.<도메인>...`; Dialogue 전용 예는 `Ter.Dialogue.Action.<기능>`. 테스트 태그 `Ter.Dialogue.Test.Action.*`를 제품 기능에 그대로 확산하지 않는다.

`Project Settings → Game → Ter Dialogue → Actions → Action Schemas`의 계약:

| 필드 | 의미 |
|---|---|
| ActionTag | 정확한 dispatch 채널/요청 schema 식별자 |
| Version + DefaultPayload | 요청 USTRUCT 타입·버전·생략 필드 기본값 |
| ResultVersion + DefaultResultPayload | 선택적 반환 USTRUCT 타입·버전 |
| AllowedOutcomes | 정상 완료/스킵 결과에 허용할 OutcomeTag 집합 |
| bAllowSkip | schema 차원의 스킵 허용 |
| bConsumesAdvanceInput | QTE 등 일반 대화 입력을 스킵으로 재사용하면 안 되는 Action |

설정은 `Config/DefaultGame.ini`의 `[/Script/TerGame.TerDialogueSettings]`에 저장된다. 타입은 개발자가 USTRUCT/UPROPERTY로 정의하고 빌드한다. JSON이 임의 클래스 이름을 보내 타입을 생성하는 구조가 아니다.

```cpp
// 기존 구현의 요청/결과 예. 같은 이름으로 다시 정의하지 않는다.
// Source/TerGame/UI/Tests/TerDialogueUITestPayload.h
FTerDialogueUITestQTEPayload    // int32 RequiredSuccesses, float Duration
FTerDialogueUITestQTEResult    // int32 Score/SuccessCount/FailureCount, float ElapsedSeconds
FTerDialogueUITestLightPayload // 조명 테스트 요청
// Source/TerGame/Dialogue/TerDialogueActionPayload.h
FTerDialogueMovePayload        // FName TargetKey, FVector Offset, float Duration, bool bRelative
```

payload의 JSON top-level 키는 UPROPERTY의 **정확한 이름/대소문자**다. 표시명/임의 별칭 매칭이나 FString 기반 무조건 변환을 추가하지 않는다. omitted field는 등록된 default를 쓴다.

### 허용 값/금지 값

- 허용: scalar bool/numeric, FString/FName, enum, 지원 필드로 구성된 값 구조체, soft object/class 참조.
- 금지: hard UObject pointer, FText, Array/Map/Set, 고정 배열, 내부 동적 타입 컨테이너 등 unsupported reflected field.
- NaN/Inf, 잘못된 primitive 타입, 알 수 없는 top-level 필드, struct/version 불일치, 중복 schema tag는 거부한다.
- 정수는 C++ 범위뿐 아니라 JSON의 정확한 정수 표현 한계(`2^53 - 1`)를 고려해 검증한다.
- `TargetKey`를 실제 Actor/컴포넌트로 찾기, Duration의 업무적 범위 검사 등은 Receiver가 한다.
- soft reference를 넣으면 **자동 로드되지 않는다**. receiver의 OnDemand/Prepare 구현이 로드한다.

## 2. 메시지 채널

| 채널 | 구조체 | 구독 주체 |
|---|---|---|
| 노드의 실제 ActionTag | `FTerDialogueActionRequest` | 해당 연출 Receiver |
| `Ter.Dialogue.Action.Skip.Request` | `FTerDialogueActionSkipRequest` | 스킵 지원 Receiver |
| `Ter.Dialogue.Play.Request` | `FTerDialoguePlayRequest` | Subsystem (이미 구현) |
| `Ter.Dialogue.Stop.Request` | `FTerDialogueStopRequest` | Subsystem (이미 구현) |
| `Ter.Dialogue.Play.Started/Completed/Failed/Cancelled` | `FTerDialoguePlaybackEvent` | 세션 관찰자 |

`Ter.Dialogue.Action.Request`는 정의된 하나의 태그일 뿐, 모든 Action을 받는 wildcard/공통 완료 채널이 아니다. `Play.Completed`는 세션 종결 알림이고 Action ACK가 아니다. GameplayMessageRouter를 네트워크 RPC로 간주하지 않는다.

## 3. Receiver 등록과 구독

World Event `PlayCinematic` Receiver만 태그 바인딩·`OriginRole`의 스포너를 유효하고 아직 처치되지 않은 스폰 적으로 변환한다(D63). 적이 없으면 실패하며, 중복 제거 뒤 `OriginRole`은 정확히 한 액터여야 한다. 이벤트 대기 스포너는 `Spawn(WaitForCompletion)` → `PlayCinematic` 순서로 저작한다. 호스트 공통·다른 Action의 역할 해석은 유지한다.

World Event `TransitionArea`는 gameplay 입력을 차단하지 않으며, 연출 생성 기준점 → 목표 역할의 위치·yaw 변환으로 Pawn·속도·카메라 보간 상태를 함께 옮긴다(D91~D93). 자기 호스트의 HideLevels 배치는 연출 생성 전에 실패한다. 기술 실패 롤백은 현재 상태에 역변환을 적용하며, Cancel은 위치를 되돌리지 않는다. 단독 `MovePlayer`의 정지·카메라 초기화 동작은 유지한다. 저작·검증은 [R5 공간 전환 안내](../WorldEvent/R5_SpatialTransition.ko.md)를 따른다.

R5-fix11/D106: 이동 후 출발 레벨 숨김·언로드 요청이 실제 나간 뒤 커밋 완료 전 실패하면 출발지로 역이동하지 않는다. 도착 목표를 보존하고 GC 자원·볼륨 정지를 해제한 뒤 도착지를 공개하고 Failed를 보낸다. 요청 전 실패의 기존 역이동과 완료 후 위치 유지 정책은 계속 적용한다. 이동 역할 있는 Action 제한은 기본 45초 이상이며, 계산식과 복구 여유는 위 R5 안내를 따른다.

Actor 또는 Component/UObject가 `ITerDialogueActionReceiver`를 구현한다. 실제 월드가 맞아야 한다. Component의 매칭 대상은 일반적으로 Owner Actor다.

```cpp
// 멤버 선언 조각
FGameplayMessageListenerHandle ActionListener, SkipListener;
UPROPERTY(Transient) TMap<FGuid, FTerDialogueActionRequest> ActiveRequests;

// BeginPlay: 리스너를 먼저 연결하고 준비 registry에 등록
auto& Messages = UGameplayMessageSubsystem::Get(this);
ActionListener = Messages.RegisterListener<FTerDialogueActionRequest>(
    MyActionTag, this, &ThisClass::OnAction);
SkipListener = Messages.RegisterListener<FTerDialogueActionSkipRequest>(
    TerDialogueTags::Action_Skip_Request, this, &ThisClass::OnSkip);
auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
const bool bRegistered = Playback->RegisterReadyReceiver(this, this, MyActionTags);
// Component라면 두 번째 인자는 GetOwner().
// false면 등록 실패를 기록/처리한다. 성공했다고 간주하지 않는다.
```

필요 헤더: `Dialogue/TerDialogueRunner.h`, `Dialogue/TerDialogueActionReceiver.h`, `Dialogue/TerDialoguePlaybackSubsystem.h`, `Dialogue/TerDialogueGameplayTags.h`, `GameFramework/GameplayMessageSubsystem.h`, `Engine/World.h`, payload 헤더. 별도 모듈이라면 `TerGame/GameplayMessageRuntime/GameplayTags/StructUtils` 등 직접 사용하는 모듈 의존성을 확인한다.

**등록 ≠ 리스너 생성.** `RegisterReadyReceiver`는 완료 책임자를 선언한다. 여러 태그를 담당하면 한 번에 태그 집합을 등록한다. 재등록은 기존 등록을 해제하므로 실행 중 무심코 다시 호출하지 않는다.

managed dispatch 시 동일 **TargetActor + exact ActionTag**에 0명이면 실패하고 2명 이상이면 모호한 소유권으로 실패한다. 등록 API 자체가 모든 중복 등록을 즉시 거부하는 것은 아니다.

### Action 수신 시 반드시 대조할 것

```cpp
void AMyReceiver::OnAction(FGameplayTag, const FTerDialogueActionRequest& R)
{
    if (R.CompletionOwner != this || R.TargetActor != this || !R.Runner
        || R.Runner->GetWorld() != GetWorld()) { return; }
    const auto* P = R.Payload.GetPtr<FMyActionPayload>();
    if (!P || R.PayloadVersion != ExpectedVersion)
    {
        GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()
            ->CompleteReceiverAction(R.SessionId, R.RequestId, this, false,
                FText::FromString(TEXT("Invalid payload contract")));
        return;
    }
    ActiveRequests.Add(R.RequestId, R); // 요청과 필요한 값을 복사한 후 실제 처리를 시작한다.
    // P/메시지 인자의 주소를 비동기 콜백까지 보관하지 않는다.
}
```

위의 `FMyActionPayload/ExpectedVersion/MyActionTag`는 게임 측에서 정의할 자리이며 완성 클래스가 아니다. 실제 구현에서는 부작용을 시작하기 전에 수치 범위/대상의 존재도 검증한다.

메시지는 콜백 동안만 유효한 빌린 데이터다. 비동기 처리에서는 요청과 필요한 payload 값을 **Receiver 소유의 GC 추적 가능한 저장 영역으로 복사**한다.

- SessionId + RequestId를 저장한다. NodeId, 하나의 LastRequest, root Runner 포인터만으로 식별하지 않는다.
- 병렬 lane의 `R.Runner`는 root와 다르지만 정상적인 요청이다.
- 누락/중복/폐기된 요청, 재등록 전 generation의 완료는 거부된다.

## 4. Wait / Forget와 완료

World Event R6의 `ShowPopup`은 UI Receiver가 처리하는 Wait 전용 Action이며 정확한 플레이어/SessionId/RequestId의 동기 위젯 ACK가 있을 때만 일시정지한다. Closed는 타이머 없이 요청별 정리 후 완료한다. `TrackObjective`는 Objective Receiver의 재사용 신호 설정과 Changed/Request snapshot을 사용한다. 장착은 기존 Event Receiver와 트리거가 같은 EquipItem 호출 경로를 공유하며 완료는 기존 장비 API의 요청 수락 기준이다. 메시지 계약과 사용자 저작은 `Documentation/Features/WorldEvent/R6_PopupObjectiveEquipment.ko.md`를 따른다. Dialogue 코어 계약은 변경하지 않는다.

`WaitForCompletion`은 실제 완료까지 NEXT로 진행하지 않는다. timeout에는 Receiver의 로드 시간도 포함된다. `FireAndForget`은 발행 직후 NEXT로 진행하지만 Receiver는 독립 작업의 수명과 정리를 관리한다.

결과 없는 일반 연출:

```cpp
Playback->CompleteReceiverAction(SessionId, RequestId, this, true, FText());
// 기술적 실패는 false + Error. 반환값도 확인한다.
```

타입이 있는 결과/QTE:

```cpp
FTerDialogueActionCompletion C;
C.SessionId = StoredRequest.SessionId;
C.RequestId = StoredRequest.RequestId;
C.Status = ETerDialogueActionStatus::Completed;
C.OutcomeTag = QTEFailure; // 등록된 Ter.Dialogue.Result.QTE.Failure
C.PayloadVersion = 1;
C.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
auto& Result = C.Payload.GetMutable<FTerDialogueUITestQTEResult>();
Result.Score = 0;
Result.FailureCount = 1;
Result.ElapsedSeconds = ElapsedSeconds;
// 먼저 해당 작업의 입력/타이머/소유 기록을 정리한다. 응답은 동기 재진입을 일으킬 수 있다.
const bool bAccepted = Playback->CompleteReceiverActionWithResult(this, C);
```

API는 게임 스레드에서 호출한다. 작업 스레드 결과는 게임 스레드로 전달한다. false 반환을 무시하고 다른 Runner에 강제로 완료를 보내지 않는다.

| 종료 내용 | Status | 의미/진행 |
|---|---|---|
| QTE 성공 | Completed + Success outcome/result | 정상 결과로 NEXT→Branch |
| QTE 플레이 실패 | Completed + Failure outcome/result | 시스템 실패가 아니다 |
| QTE 입력 제한 시간 종료 | Completed + Expired outcome/result | Runner timeout과 다르다 |
| 스킵 최종 상태 적용 완료 | Skipped + 일치하는 SkipRequestId | NEXT→Branch |
| 로드/실행 장애 | Failed + Error | executionFailureTarget, 미지정 시 실패 |
| Runner 대기/Skip ACK 제한 초과 | TimedOut | 기술적 실패 경로 |
| 세션 정지/Merge 패배 lane | cancellation interface | NEXT 없음. Receiver가 Cancelled ACK를 보내지 않는다 |

bool 완료는 타입 결과/허용 Outcome 계약을 생략하는 만능 API가 아니다. 결과 계약이 있다면 typed completion을 사용한다. 잘못된 타입/version/outcome은 계약 위반으로 세션 실패가 되며 ExecutionFailureTarget으로 단순히 우회하지 않는다.

Forget 완료는 tracking을 제거할 뿐 Branch 결과 저장/Runner 재개를 하지 않는다. 정상 세션 종료 후 late Forget ACK가 false가 되는 것은 예상 동작이지만 Receiver 자체 정리는 필요하다.

## 5. 결과 분기 정의

Action에 ResultKey를 붙이고 Branch 조건 source=`ActionResult`로 지정한다.

- 공통 필드: `Status`, `OutcomeTag`.
- ResultPayload 최상위 bool/numeric/enum/FName/GameplayTag 스칼라. FString/Vector/깊은 property path는 분기 대상이 아니다.
- 비교: Equal/NotEqual/Less/LessOrEqual/Greater/GreaterOrEqual/Exists/NotExists. 타입별 지원 연산이 다르다.
- 수치 Equality는 Tolerance를 가진다. NaN/Inf는 payload 검증에서 거부한다.
- exported/nested key는 ActionTag 명시로 타입을 해석할 수 있다. 에디터 후보 생성과 validator를 확인한다.
- compiler/runtime validator는 키/필드/타입/경로 보장을 검사한다. 결과 누락을 의도하면 Exists/NotExists 등으로 명시한다.
- ResultKey를 생산하는 Action은 Wait 경로다. Forget 결과를 동기 Branch 입력으로 사용하지 않는다.

Join 결과는 lane prefix로 격리하고 Merge는 승자만 남긴다. SubDialogue는 `resultExports`로 명시 출력한다. 하나의 global LastResult로 대체하지 않는다.

## 6. Skip 전체 계약

World Event의 `Ter.Dialogue.Action.Event.PlayCinematic`은 전용 Component가 담당하며 Wait 전용이다. 노드 `Allow Action Skip`을 켜고 기존 player InputConfig에 `Ter.Player.Input.CinematicSkip`을 매핑한다. 기본 3초 홀드로 요청하며, 스킵도 최종 상태 복구·카메라 복귀·payload 복귀 페이드 후 ACK한다. 호스트 Policy는 페이드 + 여유 2초 이상으로 ACK 제한을 맞춘다. 동일 세션의 다른 스킵 가능 Action과 병렬로 저작하지 않는다. UI 상태 메시지와 에디터 설정은 `Documentation/Features/WorldEvent/README.md`의 R3 절을 따른다. 일반 Receiver의 Forget 수명 계약은 그대로다.

스킵은 자연 종료와 같은 마지막 유효 프레임으로 Jump한 뒤 Pause한다. exclusive 끝 경계로 이동하거나 즉시 Stop하지 않으며, 다음 틱 카메라 복귀의 `ClearSequence`까지 시퀀스와 뷰 타깃을 유지한다. `RequestSkip`이 거부되면 PC의 요청 상태를 되돌려 다시 홀드할 수 있다. 시네마틱 입력 차단 해제 뒤에는 사망 화면 조건을 다시 평가하되 PC 종료 중에는 생략한다.

```text
명시 Skip / 허용된 일반 Advance
 → Session.RequestSkip / Subsystem.RequestSkip
 → 현재 tracking 중인 Request 집합 복사·고정
 → schema + node + Receiver 런타임 허용 확인
 → Action.Skip.Request (World/SessionId/RequestId/SkipRequestId/CompletionOwner)
 → Receiver: 연출 종료 상태 적용 + 입력/타이머 해제
 → Completion(Status=Skipped, 같은 SkipRequestId, 필요한 결과)
 → 소유권/타입/기한 검증 → 원래 lane Runner 진행
```

세 허용 조건은 `Schema.bAllowSkip`, `Node.bAllowActionSkip`, `SupportsDialogueActionSkip(Request)`다. Forget를 명시 스킵에 포함하려면 `Node.bSkipFireAndForget`도 필요하다.

`SupportsDialogueActionSkip` 기본값은 false다. 자기 ActiveRequests/상태를 확인해 응답하도록 구현한다. 이 선언만으로 스킵 처리가 발생하지 않으므로 Skip 채널을 반드시 구독한다.

```cpp
// OnSkip에서 World/소유자/세션/요청을 대조한 후:
FTerDialogueActionCompletion C;
C.SessionId = Skip.SessionId;
C.RequestId = Skip.RequestId;
C.SkipRequestId = Skip.SkipRequestId; // 새 GUID를 만들지 않는다.
C.Status = ETerDialogueActionStatus::Skipped;
// QTE 결과 계약이 있다면:
C.OutcomeTag = QTESkipped;
C.PayloadVersion = 1;
C.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
// 올바른 최종 위치/상태 적용, 해당 job 제거 후 ACK
Playback->CompleteReceiverActionWithResult(this, C);
```

- `RequestSkip` bool은 **수락/이미 pending**이라는 뜻이며 연출 완료를 의미하지 않는다.
- 도중 동기 ACK로 다음 Action이 시작돼도 고정 요청 집합 밖으로 연쇄 스킵하지 않는다.
- 미지원 Action은 계속 진행한다. Join은 미지원 lane도 기다린다. 임의 End/Choice/Branch로 점프하지 않는다.
- 일반 Advance는 `bConsumesAdvanceInput`을 존중한다. QTE 입력을 Advance/Skip에 이중 전달하지 않는다.
- 명시 Skip은 `Session->RequestSkip(true)`, 일반 진행 입력 재사용은 false다.
- ACK watchdog은 `SkipAcknowledgementTimeoutSeconds`(기본 2초), 실시간 기준이며 pause 중에도 tick한다. Action timeout을 연장하지 않는다.
- 제한 초과 Wait는 TimedOut 경로, Forget의 Skip ACK 제한 초과는 세션 실패다. 정상 완료가 먼저 수락되면 그 결과를 유지한다.

## 7. Cancel / Release / World 종료

- `CancelDialogueAction(Request)`: 해당 Request의 load/timer/input/animation 중단. NEXT로 진행하지 않고 이미 적용한 월드 상태를 자동 롤백하지 않는다.
- `ReleaseDialogue(SessionId, Runner, bCancelled)`: 준비/사용한 Receiver의 세션 자원 해제. 실행 Action이 0개였어도 호출될 수 있다.
- 정상 종료 Release(false)에서 독립 실행 중인 Forget를 임의로 중단하지 않는다. job 종료까지 필요한 resource handle을 보유한다.
- Stop/실패/World end에서는 managed pending 요청을 취소하고 UI/load/listeners를 정리한다. 오래된 콜백이 새 작업을 시작하지 않게 한다.
- EndPlay/Experience 해제 기본 순서: 소유 세션 중단→Receiver 등록 해제→message listener 해제→자체 잔여 작업 해제. 중복/재진입에도 안전해야 한다.
- 인터페이스 미구현 legacy Receiver는 managed cleanup/preload/skip 계약이 부족하므로 신규 기능에 사용하지 않는다.

## 8. 로드 정책: 구현된 것과 없는 것

World Event R5의 `PlayCinematic.LoadingTargets`는 WorldStreaming 정의를 비동기 preload한다. 준비 전에는 스킵 안내/요청을 막고, 시퀀스가 먼저 끝나면 마지막 화면을 유지한다. 로드 실패면 스킵을 열고 종료 시 Failed로 완료한다. `TransitionArea`/`MovePlayer`는 별도 Receiver가 담당한다. Session별 preload 수명·전환 보고 ID·취소/복구와 저작 제약은 [World Event R5](../WorldEvent/R5_SpatialTransition.ko.md)를 따른다. Dialogue 코어의 로드/Skip/완료 계약은 바꾸지 않는다.

### OnDemand (현재 기본값)

재생 전 Policy.RequiredActions의 완료 책임자 등록을 기다린다. Action 수신 후 소재 선택→로드→실행→완료는 Receiver 책임이다. RequiredActions에 없는 태그도 dispatch 시 ready owner가 있어야 하며 없으면 실패한다.

### PreloadBeforePlay (구현됨)

Policy.RequiredActions로 찾은 Receiver의 interface `PrepareDialogue(SessionId, Script, Context, OutError)`를 해당 등록 generation에 대해 세션에서 호출한다. 응답은 Ready/Pending/Failed다.

- Pending이면 로드 완료 시 `CompleteReceiverPreparation(SessionId, this, success, Error)`.
- Ready/ACK 완료 전에는 첫 노드를 실행하지 않는다.
- 기본 Prepare는 실패한다. 플래그만 켜고 게임 소재 로드가 구현됐다고 간주하지 않는다.
- **RequiredActions는 수동 선언**이다. root/child/nested graph 전체 Action을 자동 추출하지 않는다.
- Receiver가 전달받은 Script/Context와 자체 계약으로 필요한 소재를 결정한다. 자동 dependency manifest/resource bundle 생성은 없다.
- UI/script/StringTable 로드는 기반 시스템, Receiver 소재 로드는 게임 측이라는 분리를 지킨다.

### 미구현/후속 후보

전용 Load/Unload 노드, 태그→Receiver factory 생성, 전체 SubDialogue dependency closure, 동시 세션 resource residency/reference counting, Experience bundle dependency manifest 통합은 미구현이다. 기존 Preparation이 이를 전부 대체한다고 설명하지 않는다. [07](07_Direction_Limitations_and_Change_Checklist.ko.md)의 설계 경계를 따른다.

## 9. 실제 구현 예제

- R2 `TerEventReceiverComponent`는 `Ter.Dialogue.Action.Event.Spawn` / `WaitDefeated` / `StartBossCombat`도 같은 호스트의 유일한 완료 책임자로 등록한다. 공통 `FTerEventSpawnerPayload` v1의 `Role.Key`를 스포너 목록으로 해석한다. Spawn은 모든 전투 가능 알림을 기다리고 처치 기록은 이미 충족으로 완료한다. WaitDefeated는 전멸을 기다리며 미스폰 대상은 즉시 Failed다. StartBossCombat은 세션 Player의 현재 Pawn을 사용한다. 요청별 사본·약한 스포너 참조·관찰 핸들을 보관하고 완료/Cancel/취소 Release에서 해제한다. 정상 Release의 Forget는 자체 완료까지 유지한다. 세 Action은 Skip 비지원(`bAllowSkip=false`)이며 스킵 ACK를 선언하지 않는다. 리셋은 호스트 세션 취소로 정리하고, 생성/전투 부작용을 Cancel로 롤백하지 않는다. [웨이브 저작 안내](../WorldEvent/README.md#스폰웨이브-저작-r2)를 참고한다. 런타임·저장/로드·패키징 검증 상태는 shared handoff를 따른다.
- `World/Event/TerEventHostComponent.*`, `TerEventHostActor.*`, `TerEventReceiverComponent.*`: 게임용 이벤트 진입과 기본 Receiver. TargetActor는 호스트 컴포넌트를 가진 액터, Owner는 호스트 컴포넌트(`UTerEventHostComponent`), CompletionOwner는 같은 액터의 Receiver Component다. `Ter.Dialogue.Action.Event.SetActive`는 `FTerEventSetActivePayload` v1(`Role.Key`, `bActive`, `bImmediate`)를 받고 키에 연결된 모든 액터의 `SetEventActive`를 호출한 뒤 typed completion을 보낸다. 대상 전체를 먼저 검증하고, 잘못된 역할·대상은 Failed와 로그로 보고한다. 즉시 Action이므로 스킵 지원은 false이며 비동기 Skip ACK를 선언하지 않는다. 자세한 배치·역할 검증은 [호스트 안내](../WorldEvent/README.md)를 따른다.
- `TerDialogueUITestActor.cpp`: BeginPlay 등록, Action 리스너, 재생, EndPlay.
- `TerDialogueUIExpandedTest.cpp`: 다중 job, Parallel lane 완료/취소/Release.
- `TerDialogueUIResultTest.cpp`: QTE 입력→Outcome/typed result, Skip 최종 상태→ACK.
- `TerDialogueUITestPayload.h`: 실제 request/result USTRUCT.

이들은 테스트 Actor이며 범용 production QTE HUD/입력/보상 시스템이 아니다. 게임 팀은 타입/태그/소유권 계약을 재사용하되 테스트 전용 Actor 검색/console injection을 일반 구현으로 가져오지 않는다.
