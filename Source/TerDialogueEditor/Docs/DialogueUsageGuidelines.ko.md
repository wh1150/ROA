# Ter Dialogue · 연출 사용 가이드

대상: 대화·연출을 저작하는 UI/기획 담당자와 실제 연출·QTE를 구현하는 게임플레이 개발자.
현재 프로젝트의 GameplayTag + 타입 페이로드 경로를 기준으로 한다. 새 기능은 기존 문자열 `ActionId / ActionParameters` 대신 이 경로를 사용한다.

## 1. Subsystem ↔ Runner ↔ Receiver

```text
재생 요청 → World의 UTerDialoguePlaybackSubsystem
              └─ UTerDialoguePlaybackSession (재생 핸들)
                   ├─ Runner: 노드 순서·조건·대기·결과 분기
                   └─ Presentation / WBP_LetterBox: 대사·선택지·입력

Runner → ActionTag 메시지 → Receiver: 로드·애니메이션·QTE 실행
Runner ← 소유권/결과 검증 ← Subsystem 완료 API ← Receiver
```

- **Subsystem**: Game/PIE 월드에서 자동 생성된다. 직접 생성하거나 Experience로 서브시스템 자체를 로드하지 않는다. 재생·준비·취소·리시버 연결을 관리한다.
- **Session**: 한 번의 재생을 식별한다. Session의 `RequestId`가 Action 메시지의 `SessionId`다. 종료 상태를 확인하려면 핸들을 보관한다.
- **Runner**: 서브시스템이 세션별로 생성한다. 병렬 레인에는 별도 Runner가 있으므로 리시버가 루트 Runner 하나만 대상으로 삼으면 안 된다.
- **Receiver**: Actor/Component 등 게임팀의 구현이다. 태그를 받아 실제 연출을 실행하고 완료를 응답한다. 태그·노드만 추가해도 연출 구현이 생기는 것은 아니다.
- **Experience**: 대화 UI를 쓸 때 `Activate Ter UI` Action으로 TerUIPolicy와 루트 레이아웃을 활성화한다. 리시버도 레벨 배치 또는 게임 기능 활성화 과정에서 준비해야 한다.

## 2. JSON 저작 → DataAsset 컴파일 → 재생

Dialogue Editor는 **JSON 저작 도구**다. 런타임은 JSON 파일을 직접 읽지 않고 `UTerDialogueScriptDataAsset`을 재생한다.

```text
*.dialogue.json + *.dialogue.layout.json (그래프 배치)
  → Save + Compile
  → PDA_TerDialogue_*.uasset + 화자 에셋
  → 번역용 Source/Dialogue.json + ST_Ter_Dialogue
  → NKM Localization Build All → PO / LocRes
```

현재 경로 기준:

| 용도 | 경로 |
|---|---|
| 대화 원본 JSON | `Content/Ter/Localization/Dialogue/Source/` — 하위 폴더도 검색 |
| 컴파일된 대화 | `/Game/Ter/Localization/Dialogue/Scripts/` — 원본 하위 폴더 유지 |
| 화자 에셋 | `/Game/Ter/Localization/Dialogue/Speakers/Test/` |
| 번역용 통합 JSON | `Content/Ter/Localization/Source/Dialogue.json` |
| 스트링 테이블 | `/Game/Ter/Localization/StringTables/ST_Ter_Dialogue` |

`Source/Dialogue.json`은 번역 원문 동기화용이지 노드 그래프 원본이 아니다. 두 JSON을 혼동하지 않는다. 런타임 에셋을 직접 고치는 대신 원본을 수정하고 다시 컴파일한다.

**Path Settings**에서 경로를 명시적으로 변경할 수 있다. 원본/번역 JSON은 프로젝트 파일 경로(`Content/...`), 에셋 출력은 Unreal 경로(`/Game/...`)다. 기존 파일을 먼저 복사·이동하고 **Validate + Apply**한다. 이 기능이 파일을 자동 이동하지는 않는다. 규칙은 `Config/Dialogue/DialogueRules.json`에 저장된다.

## 3. Receiver 개발 계약

### 3.1 태그와 페이로드 정의

태그는 네이티브 GameplayTag 또는 프로젝트 Gameplay Tags 설정으로 먼저 등록한다. 프로젝트 규칙대로 `Ter.<도메인>...`을 사용한다. 아래 테스트 태그와 구조체는 이미 구현되어 있으므로 중복 정의하지 않는다.

```cpp
// .cpp: 새 연출은 태그 이름과 심볼을 해당 도메인에 맞게 변경한다.
#include "NativeGameplayTags.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(QTEAction, "Ter.Dialogue.Test.Action.QTE");
```

페이로드는 개발자가 헤더에 정의하고 빌드한다. 아래는 기존 `TerDialogueUITestPayload.h`의 계약이다. 새 구조체 헤더에는 `CoreMinimal.h`와 마지막 include로 해당 파일의 `.generated.h`가 필요하다.

```cpp
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueUITestQTEPayload // 요청: 에디터에서 입력
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 RequiredSuccesses = 2;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Duration = 8.f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueUITestQTEResult // 응답: 리시버에서 계산
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Score = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SuccessCount = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FailureCount = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ElapsedSeconds = 0.f;
};
```

- JSON 필드는 **UPROPERTY 이름과 대소문자까지 일치**해야 한다. 표시 이름을 사용하지 않는다.
- 요청/결과는 `FInstancedStruct`에 위 타입을 담는다. 요청 버전과 결과 버전은 각각 설정에 등록한 값과 일치해야 한다.
- 지원: bool, 정수/실수, enum, FName/FString, 지원 필드만 포함한 값 구조체, soft asset 참조. 하드 UObject 참조, FText, 배열/Map/Set, 내부 동적 타입 컨테이너는 사용하지 않는다. NaN/Inf도 금지한다.
- Branch가 비교할 결과는 최상위 bool·수치·enum·FName·GameplayTag 필드로 정의한다. FString·벡터·중첩 필드 경로는 직접 분기 필드로 사용할 수 없다.
- `TargetKey` 같은 별칭의 실제 대상 찾기와 수치의 업무적 범위 검증은 리시버 책임이다. soft asset 참조도 자동 로드되지 않는다.

### 3.2 반드시 구독할 채널

| 채널 | 메시지 타입 | 담당 |
|---|---|---|
| 노드의 실제 ActionTag, 예: `Ter.Dialogue.Test.Action.QTE` | `FTerDialogueActionRequest` | 해당 연출 Receiver가 구독 |
| `Ter.Dialogue.Action.Skip.Request` | `FTerDialogueActionSkipRequest` | 스킵을 지원하는 Receiver가 추가 구독 |
| `Ter.Dialogue.Play.Request` / `Ter.Dialogue.Stop.Request` | `FTerDialoguePlayRequest` / `FTerDialogueStopRequest` | Subsystem이 이미 구독. 호출자가 발송 |
| `Ter.Dialogue.Play.Started / Completed / Failed / Cancelled` | `FTerDialoguePlaybackEvent` | 전체 재생 결과를 관찰할 호출자가 선택 구독 |

**Action 완료용 브로드캐스트 태그는 없다.** 아래 완료 API로 응답한다. `Play.Completed`는 전체 세션 완료 알림이며 Action 완료 응답이 아니다. 정의되어 있는 `Ter.Dialogue.Action.Request`도 모든 Action을 받는 공통 채널이 아니다. 실제 노드의 ActionTag를 구독해야 한다.

### 3.3 구독 + 준비 등록 + 요청 수신

새 Receiver 클래스는 `AActor, public ITerDialogueActionReceiver` 또는 Component + 인터페이스로 구현한다. 다음은 Actor 내부에 넣는 연동 코드이며 QTE 플레이 자체의 입력·타이머는 게임팀이 구현한다.

사용 헤더: `Dialogue/TerDialogueRunner.h`, `Dialogue/TerDialogueActionReceiver.h`, `Dialogue/TerDialoguePlaybackSubsystem.h`, `Dialogue/TerDialogueGameplayTags.h`, `GameFramework/GameplayMessageSubsystem.h`, `Engine/World.h`, 자신이 정의한 페이로드 헤더. 다른 모듈에서 구현하면 직접 사용하는 `TerGame`, `GameplayTags`, `GameplayMessageRuntime`, `StructUtils` 모듈 의존성도 확인한다.

```cpp
// Receiver 클래스 멤버. OnAction/OnSkip은 아래 메시지 타입을 받는 멤버 함수.
FGameplayMessageListenerHandle ActionListener, SkipListener;
UPROPERTY(Transient) TMap<FGuid, FTerDialogueActionRequest> ActiveRequests;
void OnAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
void OnSkip(FGameplayTag Channel, const FTerDialogueActionSkipRequest& Skip);

// BeginPlay: 리스너부터 연결한 뒤 준비된 리시버로 등록한다.
auto& Messages = UGameplayMessageSubsystem::Get(this);
ActionListener = Messages.RegisterListener<FTerDialogueActionRequest>(
    QTEAction, this, &ThisClass::OnAction);
SkipListener = Messages.RegisterListener<FTerDialogueActionSkipRequest>(
    TerDialogueTags::Action_Skip_Request, this, &ThisClass::OnSkip);
const bool bRegistered = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()
    ->RegisterReadyReceiver(this, this, FGameplayTagContainer(QTEAction));
// bRegistered=false이면 실행하지 말고 등록 실패를 진단한다.
```

등록과 구독은 별개다. 여러 Action을 맡으면 태그들을 한 컨테이너로 묶어 한 번 등록한다. 동일 **TargetActor + 정확한 ActionTag**에는 완료 책임자가 한 명이어야 한다. Component는 두 번째 인자에 `GetOwner()`를 전달한다.

```cpp
void AMyDialogueReceiver::OnAction(FGameplayTag, const FTerDialogueActionRequest& Request)
{
    if (Request.CompletionOwner != this || Request.TargetActor != this
        || !Request.Runner || Request.Runner->GetWorld() != GetWorld()) { return; }

    const auto* P = Request.Payload.GetPtr<FTerDialogueUITestQTEPayload>();
    if (Request.PayloadVersion != 1 || !P || P->RequiredSuccesses < 1
        || !FMath::IsFinite(P->Duration) || P->Duration <= 0.f)
    {
        GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
            Request.SessionId, Request.RequestId, this, false,
            FText::FromString(TEXT("Invalid QTE payload")));
        return;
    }
    ActiveRequests.Add(Request.RequestId, Request); // 요청을 복사해서 보관한다.
    // P의 값을 복사하고 QTE 입력·타이머를 시작한다.
    // 완료 시 이 RequestId의 작업만 종료하고 아래 API로 응답한다.
}
```

작업 데이터는 수신 시 복사한다. `Request`나 `P`의 주소를 비동기 콜백까지 보관하지 않는다. **SessionId + RequestId**를 유지하며 새 GUID나 NodeId로 응답하지 않는다. 여러 세션·병렬 레인의 요청이 섞일 수 있으므로 단일 LastRequest로 관리하지 않는다. Component의 TargetActor 비교는 `GetOwner()`로 바꾼다.

### 3.4 일반 Wait / QTE 완료 응답

모든 완료 API는 게임 스레드에서 호출한다. 작업 스레드의 콜백은 게임 스레드로 전환한다.

**결과 데이터가 없는 일반 연출**: 실제 연출이 종료된 뒤 보관한 ID로 응답한다. 결과 Payload나 필수 Outcome 계약이 있으면 bool API 대신 다음의 타입 결과 API를 사용한다.

```cpp
Playback->CompleteReceiverAction(SessionId, RequestId, this, true, FText());
// 실행 실패: false와 원인 FText를 전달한다.
```

**QTE / 타입 결과**: `FTerDialogueActionCompletion`으로 반환한다. 아래는 QTE 플레이 실패를 정상 종료 결과로 처리하는 예다. `SessionId / RequestId`는 해당 작업에서 꺼낸 값, `QTEFailure`는 등록된 `Ter.Dialogue.Result.QTE.Failure` 태그다. `Playback`은 현재 월드의 서브시스템이다.

```cpp
FTerDialogueActionCompletion C;
C.SessionId = SessionId;
C.RequestId = RequestId;
C.Status = ETerDialogueActionStatus::Completed;
C.OutcomeTag = QTEFailure;
C.PayloadVersion = 1; // Project Settings의 ResultVersion
C.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
auto& Result = C.Payload.GetMutable<FTerDialogueUITestQTEResult>();
Result.Score = 0;
Result.FailureCount = 1;
Result.ElapsedSeconds = ElapsedSeconds; // 실제 측정값
// 해당 작업·입력·타이머를 종료하고 ActiveRequests에서 제거한 뒤 응답한다.
const bool bAccepted = Playback->CompleteReceiverActionWithResult(this, C);
```

`bAccepted=false`는 수락되지 않았다는 뜻이다. 타입·버전·태그 불일치는 계약 오류이며, 중복·종료된 요청·다른 소유자의 응답도 거부된다. 오래된 응답을 재전송해서 Runner를 강제로 진행시키지 않는다.

| 결과 | Status / 내용 | Runner 처리 |
|---|---|---|
| QTE 성공·플레이 실패·입력 시간 만료 | Completed + Success / Failure / Expired OutcomeTag + 결과 Payload | 정상 결과로 NEXT → Branch |
| 연출 스킵 완료 | Skipped + SkipRequestId. 결과 계약이 있으면 OutcomeTag / Payload도 필요 | NEXT → Branch |
| 로드 실패·연출 실행 실패 | Failed + Error | ExecutionFailureTarget, 미지정이면 세션 실패 |
| Runner의 대기시간 초과 | TimedOut | 실행 오류 경로. QTE Expired와 별개 |

`WaitForCompletion`은 이 응답까지 기다린다. `FireAndForget`은 발송 직후 NEXT로 가지만 Receiver는 작업을 관리하고 종료 시 응답·정리를 수행한다. FireAndForget 결과로 Runner를 재개하거나 Branch를 판정하지 않는다. 세션 종료 후 응답이 거부되어도 Receiver 자체의 정리는 필요하다.

### 3.5 Skip / Cancel / 로드와 해제

스킵에는 **Schema.bAllowSkip + 노드의 Allow Action Skip + Receiver의 SupportsDialogueActionSkip** 허용이 모두 필요하다. Receiver 클래스에서 다음 인터페이스 함수를 재정의한다.

```cpp
virtual bool SupportsDialogueActionSkip_Implementation(
    const FTerDialogueActionRequest& Request) const override;
virtual void CancelDialogueAction_Implementation(
    const FTerDialogueActionRequest& Request) override;
virtual void ReleaseDialogue_Implementation(
    FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled) override;
```

Supports 함수는 자기 소유의 ActiveRequests에 해당 RequestId가 있고 현재 작업을 스킵할 수 있을 때만 true를 반환한다. 기본 구현은 false다. FireAndForget까지 명시적 스킵 대상으로 삼으려면 노드의 **Skip Fire And Forget**도 켠다.

`OnSkip(FGameplayTag, const FTerDialogueActionSkipRequest&)`에서 World / CompletionOwner / SessionId / RequestId를 자기 작업과 대조한 뒤 다음 순서로 처리한다.

```cpp
// 1. 해당 연출을 중단하고 최종 위치·상태를 적용한다.
// 2. 입력·타이머·작업 등록을 해제한 뒤 ACK한다.
FTerDialogueActionCompletion C;
C.SessionId = Skip.SessionId;
C.RequestId = Skip.RequestId;
C.SkipRequestId = Skip.SkipRequestId; // 수신한 값을 그대로 반환
C.Status = ETerDialogueActionStatus::Skipped;
// QTE 등 결과 계약이 있으면 아래 값도 반드시 설정한다.
C.OutcomeTag = QTESkipped; // Ter.Dialogue.Result.QTE.Skipped
C.PayloadVersion = 1;
C.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
Playback->CompleteReceiverActionWithResult(this, C);
```

타입 결과와 Outcome 계약이 없는 연출이면 위 OutcomeTag / PayloadVersion / Payload 설정을 생략한다. 명시적 스킵 입력은 `Session->RequestSkip(true)`를 호출한다. true는 **요청 수락/이미 대기 중**이지 연출 완료가 아니다. ACK 미응답은 Policy의 `SkipAcknowledgementTimeoutSeconds` 후 실행 오류가 된다. 일반 클릭이 QTE를 스킵하지 않도록 QTE Schema는 `bConsumesAdvanceInput=true`로 설정한다.

- **Cancel**: `CancelDialogueAction_Implementation(Request)`에서 해당 RequestId의 로드·입력·연출·타이머를 중단한다. Skip과 달리 NEXT를 진행하지 않는다. 완료 API로 Cancelled를 반환하지 말고 인터페이스의 취소 처리를 구현한다.
- **Release**: `ReleaseDialogue_Implementation(SessionId, Runner, bCancelled)`에서 세션 준비 리소스를 해제한다. 정상 종료 시 아직 실행 중인 FireAndForget을 임의로 중단하지 않는다.
- **OnDemand**: Action 수신 후 비동기 로드·실행은 Receiver 책임이다. 노드 timeout에는 이 대기도 포함된다.
- **PreloadBeforePlay**: `PrepareDialogue_Implementation`에서 Ready / Pending / Failed를 반환한다. Pending의 로드 완료 시 `CompleteReceiverPreparation(SessionId, this, bSucceeded, Error)`로 응답한다. 구현 없이 이 Policy를 선택하면 준비에 실패한다.
- **EndPlay / Experience 해제**: 해당 Owner의 세션 중지 → `UnregisterReceiver(this)` → `ActionListener.Unregister()` / `SkipListener.Unregister()` → 남은 자체 작업 중지. 늦은 콜백은 약한 참조와 요청 ID로 방어하고 취소·해제는 중복 호출에도 안전하게 구현한다.

## 4. Dialogue Editor 사용 순서

1. **Tools → Ter Dialogue Editor**를 연다. Path Settings 확인 후 **New JSON**으로 생성한다. 기존 파일은 Refresh Sources 후 왼쪽 폴더 목록에서 열고 이름 검색으로 찾는다.
2. Node Palette에서 추가하고 출력 핀을 다음 노드의 파란 FLOW IN에 연결한다. 노드 선택 시 Details, 선택 해제 시 문서 전체 설정을 편집한다.
3. Line의 Source Text / Speaker, Choice의 문구·목적지를 입력한다. TextId는 안정적인 키를 사용한다. ASCII 식별자의 각 구간을 영문자 또는 `_`로 시작하며 숫자 시작 GUID를 그대로 구간으로 쓰지 않는다. Presentation 지정은 선택 사항이다.
4. ActionTag를 선택하고 등록된 Payload 값을 편집한다. 기존 문자열 Action은 **Use Registered Action Payload**로 명시적으로 전환한다. Wait Policy, Timeout, Result Key, Skip 허용 여부를 정한다.
5. 결과 분기는 Branch CASE의 **Condition Source=ActionResult**에서 ResultKey·Field·Comparison·Value를 설정한다. CASE와 DEFAULT 목적지를 연결한다. 예: `QTE / Score / GreaterOrEqual / 100`, `QTE / Status / Equal / Skipped`.
6. **Save + Compile**으로 검증·공개한다. Save JSON만으로는 런타임 에셋이 갱신되지 않는다. 번역은 NKM Localization에서 Build All → PO 편집·Import → 재빌드한다.

| 노드 | 핵심 사용법 |
|---|---|
| Entry / End | 시작 / 현재 그래프 종료. 자식의 End는 호출자로 복귀 |
| Line / Choice | Manual은 입력 진행, Timed는 시간 진행 / 사용자 선택별 경로 |
| Branch | CASE 순서상 첫 일치 채택. Context 태그·대상 ASC·Action 결과 판정, 불일치는 DEFAULT |
| Action | 태그 발송. Wait는 응답 대기, FireAndForget은 즉시 NEXT |
| Delay | 지정 초 후 NEXT. 게임 시간으로 일시정지·시간 배율 영향 |
| Jump | 같은 그래프의 노드 ID를 드롭다운으로 선택. 호출 복귀 없음 |
| SubDialogue / Return | 다른 에셋 호출 / 호출자의 NEXT로 복귀. Open Sub-Dialogue로 원본 이동 |
| Parallel → Join / Merge | LANE 동시 시작. AND는 전체 대기, OR는 선착 후 패자 취소. BOUNDARY도 지정. XOR 미지원 |
| SetUIVisibility | 대화 UI만 숨김/복원. 카메라·다른 HUD·이동 입력은 Receiver의 Action으로 제어 |

새 병렬 노드는 Parallel을 사용한다. 기존 JSON의 Fork는 호환 목적으로 로드·실행되지만 추가 메뉴에는 표시하지 않는다.

병렬 내부에는 연출·Delay 등을 두고 Line / Choice / SetUIVisibility는 시작 전 또는 합류 후에 둔다. 기다려야 하는 연출은 Wait로 설정한다. Join 후 결과 키는 `레인 시작 NodeId.ResultKey`이며 SubDialogue 결과는 자식→부모의 `SubDialogueResultExports`로 명시적으로 내보낸다. 자식 결과의 CASE에는 ActionTag도 지정한다.

순수 연출은 그래프 전체의 **Execution Mode=CinematicOnly**를 선택한다. UI/포커스 없이 재생하며 Manual Line / Choice는 사용할 수 없다. 일반 대화에서 CinematicOnly 에셋을 SubDialogue로 호출하지 말고 별도 Session으로 재생한다.

## 5. Project Settings와 재생 측 설정

### 5.1 Project Settings → Game → Ter Dialogue

**Actions → Action Schemas**에 ActionTag별 한 건을 등록한다. 중복 태그의 Schema는 무효다.

| 설정 | 입력 내용 |
|---|---|
| ActionTag / Version | 등록된 태그 / 요청 Payload 버전(1 이상) |
| DefaultPayload | 요청 USTRUCT 타입과 기본값. 에디터 파라미터의 기준 |
| DefaultResultPayload / ResultVersion | 반환 USTRUCT와 버전. 결과 데이터가 불필요하면 타입은 비움 |
| AllowedOutcomes | Success / Failure / Expired / Skipped 등 실제 반환할 태그 목록 |
| Allow Skip | Action의 스킵 허용 여부. 노드 측 허용만으로는 부족 |
| Consumes Advance Input | QTE 등이 일반 진행 입력을 사용하면 true. 명시적 Skip API와 별개 |

기존 QTE Schema: ActionTag=`Ter.Dialogue.Test.Action.QTE`, 요청 타입=`FTerDialogueUITestQTEPayload` / Version=1, 결과 타입=`FTerDialogueUITestQTEResult` / ResultVersion=1, AllowedOutcomes=`Ter.Dialogue.Result.QTE.{Success,Failure,Expired,Skipped}`, Allow Skip=true, Consumes Advance Input=true. 설정은 `Config/DefaultGame.ini`에 저장된다.

**Providers**는 대사의 `{PlayerName}` 등 값을 제공한다. ProviderId + `ITerDialogueContextProvider` 구현 클래스를 등록하고 클래스의 값 스키마로 노드의 인자·타입·ValueKey를 선택한다. 등록만으로 게임 중 인스턴스가 생성되지는 않는다. 게임 측에서 `Context->RegisterProvider(ProviderId, Instance)`한다. Provider는 Action의 요청/결과 Payload와 별개다.

### 5.2 Playback Policy + 재생 요청

Content Browser에서 `UTerDialoguePlaybackPolicy` 타입의 Data Asset을 만들고 다음을 설정한다.

- UI 사용: Show UI=true, WidgetClass=`/Game/Ter/UI/WBP_LetterBox`, LayerTag=`Ter.UI.Layer.Menu`. Experience의 TerUI 초기화와 로컬 Player가 필요하다.
- Required Actions: 재생 전에 준비를 보장할 ActionTag. 자식 그래프까지 필요한 태그를 명시한다. 자동 열거하지 않는다.
- Receiver Load Policy: OnDemand 또는 PreloadBeforePlay. Preparation Timeout은 준비 상한, Skip Acknowledgement Timeout은 스킵 ACK 대기 상한이다.
- Replace Existing: 같은 Player의 대화 UI를 교체할 때만 true. 기본은 동시 재생 거부이며 현행 UI는 주 로컬 Player만 지원한다.

게임 측 Actor의 재생 코드다. `Script`는 컴파일된 에셋의 소프트 참조, `Policy`는 위의 로드된 Data Asset, `Player`는 로컬 PlayerController다. TargetActor는 등록된 Receiver의 대상으로 맞춘다. 아래는 재생하는 Actor 자신이 대상인 예이며 Component 리시버의 대상은 그 Owner Actor다.

```cpp
// 클래스 멤버: 종료 상태도 확인하기 위해 Session을 보관한다.
UPROPERTY(Transient) TObjectPtr<UTerDialoguePlaybackSession> Session;

auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
FTerDialoguePlayRequest Request;
Request.Script = Script;
Request.Policy = Policy;
Request.Player = Player;
Request.TargetActor = this;
Request.Owner = this;
Session = Playback->PlayDialogue(Request);
if (Session)
{
    Session->OnStarted.AddDynamic(this, &ThisClass::HandleStarted);
    Session->OnFinished.AddDynamic(this, &ThisClass::HandleFinished);
}
```

클래스에는 `UFUNCTION() void HandleStarted();`와 `UFUNCTION() void HandleFinished(ETerDialoguePlaybackState State, FText Error);`를 선언·구현한다. OnStarted는 준비 완료 후 첫 노드 실행 전이므로 필요하면 여기서 Runner 이벤트를 바인딩한다. 위 클래스 멤버 선언과 실제 재생 함수 본문은 각 위치에 나눠 넣는다.

재생은 다음 Tick 이후 시작한다. 직접 API에서 World / RequestId를 생략하면 보완된다. Context를 전달할 때는 Provider를 먼저 등록하고 `Context->SetTargetActor(Request.TargetActor)`한다. Script/UI는 Subsystem이 비동기 준비하고 연출 소재는 Receiver가 준비한다.

중지는 `Playback->StopDialogue(Session->RequestId)`, Owner 단위는 `StopDialoguesForOwner(this)`다. 메시지 실행이면 Play.Request에 World + 고유 RequestId를 지정하고 결과 리스너를 먼저 등록해 World/RequestId를 대조한다.

### 5.3 최소 동작 확인·공개 전 점검

`/Game/Ter/UI/L_UITest`에서 PIE 후 콘솔로 실행한다. 아래 명령의 주석은 설명용이며 명령 부분만 입력한다.

```text
TerDialoguePlay UITestQTE       // QTE 성공·실패·만료·스킵
TerDialogueQTEInput true        // Action 중 두 번이면 성공
TerDialogueQTEInput false       // Action 중 한 번이면 플레이 실패
TerDialoguePlay UITestSkip      // 정상 완료·스킵 허용/금지
TerDialogueSkip                // 현재 Session의 명시적 스킵
TerDialogueTestQTEAuto          // 통합 예제의 5개 경로 자동 검사
```

구현 예시는 `Source/TerGame/UI/Tests/`의 `TerDialogueUITestActor.cpp`(등록/재생), `TerDialogueUIResultTest.cpp`(QTE/Skip/완료), `TerDialogueUITestPayload.h`(구조체)다. `LogTerDialogueResultsTest`에서 SessionId / RequestId / Outcome / accepted를 확인한다. 현재 QTE 예제는 콘솔/API 주입 방식이며 실제 게임용 HUD는 아니다.

공개 전 원본 JSON·규칙·Schema 설정과 생성 에셋을 함께 관리하고 Script / StringTable / 연출 소재의 Cook 대상을 확인한다. 저장·복원은 안정적인 Line/Choice 체크포인트에서만 한다. 진행 중 QTE·Action·Delay·병렬 그룹 저장은 미지원이다.
