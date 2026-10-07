# Ter Dialogue 핵심 사용 가이드

현재 Action 결과·QTE·Skip·프로젝트 설정까지 포함한 통합 사용법은 [Ter Dialogue · 연출 사용 가이드](DialogueUsageGuidelines.ko.md)를 참고한다.

## 1. 서브시스템과 재생 시작

`UTerDialoguePlaybackSubsystem`은 **Game/PIE 월드 생성 시 자동 생성**된다.
직접 생성하거나 Experience로 서브시스템 자체를 로드하지 않는다. 러너는 서브시스템이 세션별로 생성한다.

```text
World → PlaybackSubsystem → PlaybackSession → 루트 Runner → 병렬 레인 Runner
Action 메시지 → 등록된 Receiver → Subsystem 완료 응답 → 해당 Runner 재개
```

대화 UI를 사용하면 Experience의 **Activate Ter UI Action**으로 UI Policy·루트 레이아웃을 활성화해야 한다.
리시버는 해당 월드의 Actor/Component 등으로 배치·생성하고 재생 전에 등록한다.
UI 테스트의 기준 레벨은 `/Game/Ter/UI/L_UITest`이다.

다음은 Actor 안에서 재생하는 핵심 코드다. `Script`는 컴파일된 다이얼로그의 소프트 참조,
`Policy`는 로드된 `UTerDialoguePlaybackPolicy`, `Player`는 UI를 사용할 로컬 PlayerController다.

```cpp
auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
FTerDialoguePlayRequest Request;
Request.Script = Script;
Request.Policy = Policy;
Request.Player = Player;
Request.TargetActor = this; // 리시버 등록 대상과 정확히 일치해야 함
Request.Owner = this;
Session = Playback->PlayDialogue(Request);
```

- `Session`은 `UPROPERTY(Transient) TObjectPtr<UTerDialoguePlaybackSession>`으로 보관한다.
- 반환값이 있으면 즉시 `OnStarted`·`OnFinished`를 바인딩한다. 준비·실행은 다음 틱 이후 시작한다.
- `Policy`: `WidgetClass=WBP_LetterBox`, `LayerTag=Ter.UI.Layer.Menu`, `RequiredActions`에 사용할 Action 태그 지정.
- 중지: `StopDialogue(Session->RequestId)`. 소유자의 전체 세션 정리: `StopDialoguesForOwner(this)`.
- 메시지로 시작하려면 `Ter.Dialogue.Play.Request`에 `FTerDialoguePlayRequest`를 발송한다.
  이 방식은 `World`와 고유 `RequestId`를 지정하고 결과 메시지를 먼저 구독한다.

## 2. 에디터에서 대화·연출 작성

1. **Ter Dialogue Editor → New JSON**으로 생성한다. **Path Settings**에서 원본·출력 경로를 확인한다.
2. Entry부터 노드를 연결하고 Line의 화자·원문, Action의 태그·페이로드를 설정한다.
3. **Save + Compile**한다. 원본 JSON → Dialogue 에셋 → 번역용 JSON·StringTable로 동기화된다.
   런타임은 원본 JSON이 아닌 **컴파일된 Dialogue 에셋**을 재생한다.

기본 원본: `Content/Ter/Localization/Dialogue/Source`.
출력: `/Game/Ter/Localization/Dialogue/Scripts`.
현재 테스트 원본은 `Source/Test`, 컴파일된 대화는 `Scripts/Test`, 화자는 `Speakers/Test`에 있다.
원본 하위 폴더를 출력에서도 유지하므로 테스트 JSON은 `Source/Test`에 생성한다.
번역은 Localization의 Gather/PO 파이프라인으로 처리한다.

| 노드 | 사용법 |
| --- | --- |
| Entry / End | 시작 / 현재 다이얼로그 종료. 서브 대화의 End는 호출한 흐름으로 복귀한다. |
| Line | 화자·원문 지정. Manual은 입력으로 진행, Timed는 지정 시간 후 진행한다. |
| Choice | 선택지 문구와 각각의 목적지를 지정한다. |
| Branch | Context 태그 또는 대상 플레이어 ASC 조건으로 분기. 불일치는 Default로 간다. |
| Action | 등록된 GameplayTag로 요청을 발송. 페이로드 필드를 입력한다. |
| Delay | `Delay Seconds` 후 NEXT 실행. 게임 시간 기준이므로 일시정지·시간 배율의 영향을 받는다. |
| Jump | 드롭다운으로 같은 다이얼로그의 목적 노드를 선택한다. 복귀 지점은 저장하지 않는다. |
| SubDialogue / Return | 다른 Dialogue를 호출 / 호출 다음 노드로 복귀. 서브 노드에서 원본 파일로 이동할 수 있다. |
| Parallel | LANE 출력을 동시에 시작. 별도로 JOIN/MERGE BOUNDARY를 지정한다. 기존 Fork는 호환 목적으로만 유지한다. |
| Join (AND) | 모든 레인이 경계에 도착하면 NEXT를 한 번 실행한다. |
| Merge (OR) | 먼저 도착한 레인으로 NEXT 실행. 나머지 레인의 진행 중 요청은 취소한다. |
| SetUIVisibility | 대화 UI를 숨기거나 복원. 카메라·다른 HUD·이동 입력은 변경하지 않는다. |

**Action 대기:** `WaitForCompletion`은 리시버의 완료 응답까지 기다리고,
`FireAndForget`은 발송 직후 NEXT로 간다. `timeoutSeconds`는 기다림의 제한 시간이며,
페이로드의 `Duration`은 실제 연출 시간이다. Timeout은 실패이며 다음 노드로 자동 통과하지 않는다.

**병렬:** 각 레인의 모든 경로를 지정한 경계로 연결한다. Line·Choice·SetUIVisibility는
레인 안이 아닌 병렬 시작 전/합류 후에 둔다. 연출 종료까지 합류를 기다리려면 Action을 Wait로 설정한다.
XOR은 지원하지 않는다.

**연출만 실행:** 그래프 배경 선택 → `Execution Mode=CinematicOnly`.
대화 위젯·UI 포커스 없이 실행하며 Manual Line·Choice는 사용할 수 없다.
카메라·Sequencer·입력 제어는 별도 Action 리시버로 구현한다.

## 3. 태그·페이로드·리시버 구현 예시

아래는 기존 테스트의 핵심 발췌다. 완전한 구현은
[페이로드 정의](../../TerGame/UI/Tests/TerDialogueUITestPayload.h),
[리시버 구현](../../TerGame/UI/Tests/TerDialogueUIExpandedTest.cpp),
[등록·재생 구현](../../TerGame/UI/Tests/TerDialogueUITestActor.cpp)을 참고한다.

### A. 태그와 페이로드 정의 → 등록

개발자가 페이로드 구조체를 한 번 정의하고 태그와 타입을 Actions 설정에 연결한다.
태그는 아래처럼 네이티브로 정의하거나 프로젝트 Gameplay Tags 설정에 등록할 수 있다.
대화마다 C++에서 페이로드를 새로 작성하지 않는다. 에디터의 각 Action에서 등록된 태그를 고르고 값만 입력한다.
리시버는 그 타입으로 값을 읽어 연출을 실행한다. 태그만 추가한다고 리시버가 자동 생성되지는 않는다.

네이티브 태그는 `.cpp`에 정의한다.

```cpp
#include "NativeGameplayTags.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(LightPayloadAction, "Ter.Dialogue.Test.Action.LightPayload");
```

페이로드는 `.generated.h`를 포함한 헤더에 `USTRUCT(BlueprintType)`으로 정의한다.
기존 `FTerDialogueUITestLightPayload`의 편집 필드는 다음과 같다.

```cpp
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") FName TargetKey = TEXT("Light");
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") float TargetIntensity = 18000.f;
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action") float Duration = 1.f;
```

빌드 후 **Project Settings → Game → Ter Dialogue → Actions**에
태그·Version=1·DefaultPayload 구조체를 등록한다. 현재 예시의 `DefaultGame.ini` 설정:

```ini
[/Script/TerGame.TerDialogueSettings]
+ActionSchemas=(ActionTag=(TagName="Ter.Dialogue.Test.Action.LightPayload"),Version=1,DefaultPayload=/Script/TerGame.TerDialogueUITestLightPayload(TargetKey="Light",TargetIntensity=18000,Duration=1))
```

에디터의 Action에서 이 태그를 선택하고 밝기·시간을 편집한다.
기존 문자열 Action은 **Use Registered Action Payload**로 명시적으로 전환한다.
JSON에서는 아래와 같이 저장된다. 필드명은 UPROPERTY 이름과 대소문자까지 일치해야 한다.

```json
"actionTag": "Ter.Dialogue.Test.Action.LightPayload",
"payloadVersion": 1,
"payload": {"TargetKey": "Light", "TargetIntensity": 5000, "Duration": 1},
"waitPolicy": "WaitForCompletion",
"timeoutSeconds": 5
```

### B. 리시버 등록 → 메시지 대기

테스트처럼 Actor가 `ITerDialogueActionReceiver`를 구현한다.
BeginPlay에서 **메시지 구독**과 **준비된 리시버 등록**을 각각 수행한다.

```cpp
auto& Messages = UGameplayMessageSubsystem::Get(this);
LightPayloadListener = Messages.RegisterListener<FTerDialogueActionRequest>(
    LightPayloadAction, this, &ThisClass::ReceiveExpandedAction);
GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->RegisterReadyReceiver(
    this, this, FGameplayTagContainer(LightPayloadAction));
```

`RegisterReadyReceiver`만으로는 메시지를 받지 않는다. 동일 태그·동일 TargetActor에는
완료 책임자가 한 명이어야 한다. 여러 태그를 맡으면 한 컨테이너에 모두 넣어 한 번 등록한다.

### C. 요청 수신 → 연출 → 완료 응답

메시지 자체는 `FTerDialogueActionRequest`이며 그 안의 `Payload`가 사용자 구조체다.

```cpp
void ATerDialogueUITestActor::ReceiveExpandedAction(
    FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
    if (!PlaybackSession || Request.SessionId != PlaybackSession->RequestId
        || Request.TargetActor != this || Request.CompletionOwner != this) { return; }

    const auto* Payload = Request.Payload.GetPtr<FTerDialogueUITestLightPayload>();
    // 타입·버전·TargetKey·수치 범위 검증 후 값을 복사한다.
    // ExpandedActions[Request.RequestId]에 SessionId, 목표 밝기, Duration 등을 보관한다.
    // TickExpandedActions에서 보간하고 실제 목표에 도달한 뒤 아래 완료 응답을 보낸다.
}

// 완료 시: 저장해 둔 해당 작업의 ID로 응답한다.
Playback->CompleteReceiverAction(SessionId, RequestId, this, true, FText());
```

이 발췌의 검증·작업 저장·보간 전체 코드는 위 리시버 파일에 구현되어 있다.
실패 시 마지막 인자를 오류 FText로 설정하고 성공 여부를 `false`로 응답한다.
**병렬 레인의 Request.Runner는 세션 루트 Runner와 다르다.** 루트 러너 비교로 요청을 거르지 말고,
`SessionId + RequestId + CompletionOwner + TargetActor`로 구분한다.

### D. 취소·해제 구현

- `CancelDialogueAction_Implementation`: 해당 요청 ID의 타이머·애니메이션·로드 작업을 중단한다.
- `ReleaseDialogue_Implementation`: 세션별 자원을 정리한다. 정상 종료 시 FireAndForget 연출을 임의로 중단하지 않는다.
- EndPlay/Experience 해제: 소유 세션 중지 → `UnregisterReceiver(this)` → Listener.Unregister 순서로 정리한다.
- Merge·중지·실패 시 취소 콜백을 반드시 처리한다. 이미 바뀐 월드 상태는 자동 롤백되지 않는다.

## 4. 놓치기 쉬운 필수 항목

- **로드:** Script·UI는 서브시스템이 비동기 준비한다. 연출 에셋은 리시버가 로드한다.
  `PreloadBeforePlay` 정책이면 `PrepareDialogue`에서 Ready/Pending/Failed를 반환하고,
  Pending 완료 시 `CompleteReceiverPreparation(SessionId, this, ...)`로 응답한다.
  OnDemand는 리시버가 Action 수신 후 로드·실행한다.
- **컨텍스트:** 닉네임 등 포맷 인자는 Context에 Provider를 등록해 공급한다. `TargetKey`는 리시버의 로컬 별칭이며 Provider ID가 아니다.
  Context를 직접 전달하면 Context 대상과 Request.TargetActor를 일치시킨다. 분기에 별도 Dialogue ASC는 필수가 아니다.
- **식별자:** 노드·번역 키를 안정적으로 유지한다. `payloadVersion`은 Action 등록 버전이며 문서 `schemaVersion`과 별개다.
- **패키징:** 컴파일된 Script·StringTable·리시버 연출 에셋이 Cook 대상인지 확인한다.
- **저장:** 병렬·Delay 진행 중에는 체크포인트를 저장하지 않는다. 합류 후 안정된 Line/Choice에서 저장한다.
- **UI 세션:** 기본적으로 동일 플레이어의 동시 대화 UI는 거부한다. 교체가 필요하면 Policy의 `bReplaceExisting`을 명시한다.

## 5. 바로 실행해 보기

`L_UITest`에서 Play 후 개발 콘솔:

```text
TerDialoguePlay UITestExpandedNodes
TerDialogueTestExpandedAuto
TerDialogueStop
```

로그 `LogTerDialogueExpandedTest`의 PAYLOAD / DISPATCH / COMPLETE / CANCEL / RELEASE에서
태그·구조체·세션·요청·러너 관계를 확인한다. 테스트는 UI 구조와 실행 상태를 검증했으며,
화면 외형·물리 입력·이번 예시의 패키징까지 검증한 것은 아니다.
