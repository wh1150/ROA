# Dialogue Action 결과·QTE·연출 스킵 확장 설계

상태: 런타임·에디터·JSON·테스트 구현 완료. 실제 사용법은 [QTE 결과·스킵 가이드](DialogueQTEAndSkipUsage.ko.md)를 참고한다. 아래는 설계 기준이며, 실제 Skip API는 bool(수락/이미 대기 중)을 반환한다.

## 1. 현행 계약과 변경 목표

- `FTerDialogueActionRequest`는 SessionId, RequestId, ActionTag, CompletionOwner와 타입 Payload를 전달한다.
- `CompleteReceiverAction(SessionId, RequestId, Receiver, bool bSucceeded, FText Error)`는 완료 소유자를 검증한다.
- Wait Action에서 false는 Runner 실패이며, true는 NEXT로 진행한다. 결과 데이터나 QTE 결과 분기는 없다.
- FireAndForget 완료는 추적을 정리할 뿐 대화를 진행하거나 실패시키지 않는다.
- 중지·실패·Merge의 패배 레인은 `CancelDialogueAction`으로 정리한다. 스킵 계약은 없다.

요청과 응답 모두 타입을 유지한다. QTE 자체는 리시버가 구현하며 Runner는 결과를 검증·보관·분기한다.
취소 계약은 유지하고 스킵으로 재사용하지 않는다.

## 2. 결과 응답 계약

제안 타입 `FTerDialogueActionCompletion`:

| 필드 | 의미 |
| --- | --- |
| SessionId / RequestId | 실행 중인 Action 요청과 연결. NodeId만으로 연결하지 않음 |
| Status | Completed, Skipped, Cancelled, Failed, TimedOut |
| OutcomeTag | 게임플레이 결과. 예: Ter.Dialogue.Result.QTE.Success / Failure / Expired |
| PayloadVersion / Payload | 반환 구조체 버전과 FInstancedStruct 데이터 |
| Error | 로드 실패·내부 오류 등의 진단. 번역 분기 키로 사용하지 않음 |
| SkipRequestId | Skipped 응답이면 해당 스킵 요청과 연결 |

제안 완료 진입점: `CompleteReceiverActionWithResult(Receiver, Completion)`.
Receiver의 요청 소유권·등록 세대와 Session/Request 활성 상태를 확인한 후 해당 레인 Runner에 전달한다.
선택적으로 완료 관측 메시지를 발송할 수 있으나 관측 메시지를 Runner 재개 경로로 사용하지 않는다.
모든 완료 처리는 게임 스레드에서 실행한다.

**실행 종료와 플레이 결과는 별개다.**

- QTE 성공: Completed + QTE.Success + 점수 데이터.
- QTE 실패: Completed + QTE.Failure + 점수 데이터. 대화 시스템 오류가 아님.
- QTE 입력 시간 만료: Completed + QTE.Expired. 리시버가 정상적으로 판정을 끝낸 결과.
- 리시버 미응답: TimedOut. Runner의 기술적 완료 제한 시간 초과.
- 리소스 로드 실패: Failed + Error.
- 사용자 연출 스킵 완료: Skipped. 기본적으로 QTE.Success로 간주하지 않음.
- 세션 중지·Merge 패배: Cancelled. 정리 경로이며 다음 노드로 진행하지 않음.

정상 Completed/Skipped는 결과를 저장한 뒤 NEXT로 진행한다.
Failed/TimedOut은 선택적 `ExecutionFailureTarget`으로 이동하며, 지정하지 않으면 기존처럼 세션을 실패시킨다.
잘못된 타입·버전·OutcomeTag는 계약 오류로 처리한다. 정상 완료로 받아들이거나 기본값으로 보정하지 않는다.
중복 응답·이전 세션 응답·취소된 요청 응답은 무시하고 진단을 남긴다. 먼저 수락한 종료 결과는 불변이다.

## 3. Action 스키마와 결과 필드

기존 `FTerDialogueActionSchema`에 다음 계약을 추가한다.

- 요청 Payload 정의는 유지한다.
- 반환 Payload 타입·버전과 허용 OutcomeTag 목록을 추가한다.
- 반환 타입은 선택 사항이다. 결과 데이터가 없는 기존 연출은 빈 Payload로 완료할 수 있다.
- 결과를 분기에 사용하는 Action은 반환 계약이 필수다.
- 스킵 지원 여부와 반환 필드의 분기 가능 여부를 명시한다.

QTE 반환 예시(제안):

```cpp
USTRUCT(BlueprintType)
struct FTerDialogueQTEResult
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Score = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SuccessCount = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FailureCount = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ElapsedSeconds = 0.f;
};
```

OutcomeTag가 대표 판정을 담당하고 Payload는 점수·횟수 등의 세부 판정을 담당한다.
Runner가 받은 결과에서 임의로 ASC 태그나 공유 DialogueContext 태그를 변경하지 않는다.

## 4. 에디터 결과 분기

Action에 `ResultKey`를 지정한다. 예: LockpickQTE.
기존 Branch의 Condition Source에 `ActionResult`를 추가한다.

Branch 편집 흐름:

1. 결과를 생산하는 Action/ResultKey 선택.
2. Status, OutcomeTag 또는 반환 필드 선택.
3. 자료형에 맞는 비교 연산과 비교값 선택.
4. CASE 목적지 연결. DEFAULT는 누락·예상 밖 결과의 명시적 경로.

예: OutcomeTag == QTE.Success, Score >= 80, Status == Skipped.
불리언·정수·실수·enum·FName·GameplayTag 스칼라 필드부터 지원한다.
필드는 UPROPERTY 스키마에서 드롭다운으로 제공한다. 임의 문자열 필드 경로와 배열·객체 접근은 1차 범위에서 제외한다.
실수 비교에는 허용 오차를 사용하고, NaN/Inf는 결과 검증에서 거부한다.

검증 규칙:

- 결과 분기를 쓰는 Action은 WaitForCompletion이어야 한다. FireAndForget 결과를 분기에 사용하는 것은 거부한다.
- 존재하지 않는 ResultKey, 반환 필드, 타입 불일치, 호환되지 않는 비교 연산을 컴파일 오류로 표시한다.
- Branch에 도달하는 모든 경로에서 결과가 준비되는지 검사한다. 보장하지 못하면 명시적 결과 없음 CASE/DEFAULT가 필요하다.
- 스킵 가능한 QTE에는 Skipped 처리 경로가 있어야 한다. 성공 경로에 자동 연결하지 않는다.

## 5. 결과 수명과 병렬·서브 대화

세션 전역의 단일 LastResult를 사용하지 않는다.
결과는 호출 프레임 + 레인 + ResultKey에 저장하고 실제 RequestId를 함께 기록한다.
같은 Action을 반복 실행하면 발송 전에 해당 슬롯을 초기화하여 이전 결과를 읽지 못하게 한다.
서브 대화 재진입은 별도 호출 프레임이며 다른 호출의 결과와 섞이지 않는다.

- Join: 레인별 결과를 안정적인 레인 식별자에 따라 명시적으로 노출한다. 콜백 도착 순서에 따라 덮어쓰지 않는다.
- Merge: 승리 레인 결과만 노출한다. 패배 레인의 취소·늦은 완료는 결과를 수정하지 않는다.
- 서브 대화 결과가 호출자에게 필요하면 SubDialogue에 명시적 결과 출력 매핑을 둔다. 자동 전역 공유하지 않는다.
- FireAndForget은 같은 반환 계약으로 정리할 수 있지만 결과 분기 저장소를 수정하거나 Runner를 진행시키지 않는다.

현재 Snapshot은 Line/Choice의 안전 지점 중심이다. 진행 중 QTE 저장·복원은 이번 확장에서 지원하지 않는다.
완료된 분기 결과는 안전 지점 Snapshot에 포함하고 타입·버전 검증을 수행한다.
이전 Snapshot에는 결과가 없으므로 새 Branch가 이를 명시적으로 처리하도록 마이그레이션한다.

## 6. 스킵 요청과 완료

제안 제어 메시지 채널: `Ter.Dialogue.Action.Skip.Request`.
Action 실행 메시지와 타입이 다른 메시지이므로 원래 ActionTag 채널을 재사용하지 않는다.
제안 메시지 `FTerDialogueActionSkipRequest`는 World, SessionId, RequestId, SkipRequestId와 CompletionOwner를 포함한다.

```text
유저 클릭 / Skip 입력
    → Session의 RequestSkip
    → 활성 요청·허용 정책·리시버 지원 확인
    → Action.Skip.Request 메시지
    → 소유 Receiver가 연출 최종 상태 적용 및 입력·타이머 정리
    → Skipped 결과 응답
    → Subsystem 검증 → 해당 Runner 재개 → 결과 Branch
```

스킵 지원은 세 가지를 모두 만족해야 한다.

1. Action 스키마가 스킵을 허용한다.
2. 해당 노드에서 스킵을 금지하지 않았다.
3. 해당 요청의 소유 리시버가 런타임 스킵 지원을 선언한다.

리시버는 스킵 메시지를 구독하고 SessionId/RequestId/CompletionOwner를 필터링한다.
중복 스킵은 멱등 처리한다. 메시지를 보냈다는 이유만으로 Runner가 완료를 가정하지 않는다.
제안 API는 Accepted / Unsupported / AlreadyPending / NotActive를 반환하고 실제 완료는 비동기 응답으로 처리한다.

**Skip과 Cancel의 차이**:

- Skip: 연출 종료 상태를 리시버가 적용하고 Skipped 결과를 반환한다. 정상 흐름을 이어간다.
- Cancel: 현재 작업을 안전하게 정리한다. 보상·최종 위치 적용 여부는 취소 계약에 따른다. 다음 노드를 진행하지 않는다.
- 큐브 이동 예제: Skip은 목적 위치로 이동하고 완료. Cancel은 중지 후 정리.
- QTE 기본 정책: 스킵 불가. 허용하려면 Skipped 경로와 보상 정책을 명시한다.
- 리시버가 스킵할 수 없다면 계속 기다린다. Runner가 강제로 성공시키거나 End로 점프하지 않는다.

지원 선언 후 미응답하는 리시버를 위한 SkipAcknowledgementTimeout을 정책에 둔다.
이 제한은 기존 Action 제한 시간과 별개이며 정상 대기 시간을 스킵으로 연장하지 않는다.
미응답은 기술적 오류로 진단·실패 처리하고 취소 정리한다. 원래 Action 완료가 먼저 수락되면 그 결과를 유지한다.
스킵 전용 제한 시간은 일시정지 중에도 측정 가능하도록 실시간 기준을 사용한다.

## 7. 입력과 스킵 범위

기본 범위는 현재 세션의 현재 대기 Action이다. 전체 그래프·다음 Choice·Branch를 건너뛰지 않는다.
Fork/Parallel 대기 중이면 해당 활성 병렬 그룹의 현재 Action들을 대상으로 한다.
부분 지원이면 지원하는 요청만 스킵하고 Join은 미지원 레인을 계속 기다린다.
스킵 시작 당시의 RequestId 집합을 고정하여, 동기 완료로 새로 시작된 다음 Action까지 연쇄 스킵하지 않는다.
동시에 진행 중인 FireAndForget 연출은 요청 추적이 남아 있고 명시적으로 스킵에 참여하도록 설정된 경우만 포함한다.

입력 우선순위:

- Line: 기존처럼 글자 즉시 표시 → 다음 대화 진행.
- Choice: 선택지 입력만 처리. 클릭으로 선택지를 건너뛰지 않음.
- QTE: 리시버/UI가 게임플레이 입력을 소유한다. 일반 클릭을 자동 스킵으로 취급하지 않음.
- Wait Action: 정책상 허용된 클릭·Skip 입력을 Session RequestSkip으로 전달.
- UI 숨김/CinematicOnly: WBP_LetterBox가 아닌 별도 입력 라우터도 같은 Session API를 호출할 수 있음.
- SessionId로 대상을 명시한다. 다른 세션·월드·플레이어의 연출에 브로드캐스트 스킵하지 않음.

QTE 수행에 사용하는 클릭과 연출 스킵 클릭의 충돌을 피하기 위해 입력 소유권을 세션 상태에 노출한다.
진행 중 QTE가 일반 Advance 입력을 소비하면 별도의 명시적 Skip 액션만 사용할 수 있다.

## 8. 구현 순서와 검증 기준

1. 결과 구조체·반환 스키마·완료 API. 기존 bool API는 deprecated 래퍼로 유지하며 true/false 의미를 보존한다.
2. 호출 프레임·레인별 결과 저장소와 Branch 조건, JSON 스키마·컴파일·디테일 패널 연동.
3. 스킵 지원 계약·제어 메시지·최종 상태 적용·응답 대기·입력 라우팅.
4. Snapshot 버전·이전 데이터 마이그레이션·문서.
5. UI 테스트 레벨에서 QTE와 큐브/조명 예제 및 회귀 테스트.

검증할 핵심 항목:

- QTE 성공/실패/입력 만료는 서로 다른 대화로 분기하며 시스템 실패가 되지 않는다.
- 타입·버전·필드 오류와 리시버 미응답은 기술적 실패로 표시한다.
- 큐브 스킵은 실제 목적 위치 적용 후에만 다음 노드로 간다.
- 스킵 불가 리시버, FireAndForget, 중복 클릭, 정상 완료와 스킵 경쟁, 늦은 완료를 처리한다.
- 병렬 Join/Merge, 중첩 서브 대화, 반복 Action에서 결과가 섞이지 않는다.
- QTE 클릭이 Skip/Advance로 중복 전달되지 않는다.
- 중지·월드 종료 후 타이머·입력·메시지 리스너·결과 콜백이 남지 않는다.
- 기존 bool 완료와 기존 JSON은 이전처럼 동작한다.

선행 안정화: 보고된 StructUtilsEditor 페이로드 디테일 크래시를 재현·수정한 뒤 반환 페이로드 편집 UI를 확장한다.

## 구현 검증 (2026-10-07)

- TerGameEditor Win64 Development 정식 빌드 통과.
- Ter.Dialogue 자동화 테스트 70개 통과, 실패 0. 기존 임시 에셋 생성/복구 테스트의 경고 1개 포함.
- UI 테스트 레벨의 QTE 성공·실패·입력 만료·QTE 스킵·큐브 스킵 자동 실행 통과.
- 완료된 타입 결과의 SaveGame 직렬화·복원, Join/Merge·서브 대화 격리·반복 슬롯 초기화, 스킵 응답 watchdog·중복·입력 소유권·FireAndForget 정책 검증.
- 중첩 레인 결과의 Branch 판정 및 에디터 키/필드 목록 검증. 편집 중 생긴 순환 그래프도 목록 탐색이 종료됨을 검증했다.
- 기존 전체 노드 및 확장 노드의 UI 테스트 레벨 회귀 실행도 통과했다.
- 페이로드 동일 타입 초기화는 메모리 주소를 유지하고, 타입 교체 시 디테일 갱신을 지연 예약하며 그래프 교체 전에 디테일 참조를 해제한다. 이전 StructUtilsEditor 크래시의 동일 조작 재현 여부는 아직 확인하지 못했으며 완전 해결로 판정하지 않는다.
- 화면 캡처/Computer-Use 없이 commandlet과 로그로 검증했다. 실제 QTE HUD·Enhanced Input 바인딩은 게임 리시버의 구현 범위다.
