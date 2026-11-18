# Dialogue 이벤트 호스트 저작

R5 공간 전환·로딩 게이트·연출 BP 계약·유지 배치 제약은 [공간 전환 저작 안내](R5_SpatialTransition.ko.md)를 따른다. `TransitionArea`/`MovePlayer`를 사용하는 BP에는 Event Transition Receiver를 추가한다. 단독 `ATerEventHostActor`는 기본 포함한다.

이벤트의 Script·역할 연결·세션·완료 기록은 **Event Host 컴포넌트**(`UTerEventHostComponent`)가 소유한다(R9, D70). 어떤 액터든 이 컴포넌트를 붙이면 호스트가 된다. 같은 액터의 `UTerEventReceiverComponent`가 `SetActive`, `Spawn`, `WaitDefeated`, `StartBossCombat`을 처리하고 `UTerEventCinematicReceiverComponent`가 `PlayCinematic`을 처리한다. Dialogue 세션의 TargetActor는 호스트 컴포넌트를 가진 액터이고, 세션 Owner는 호스트 컴포넌트다. `ATerEventHostActor`는 이 묶음을 기본으로 가진 단독 배치용 액터다. 튜토리얼 Action은 후속 R이다.

### 트리거·상호작용 BP에 호스트 붙이기 (R9)

1. 트리거(`TerEventTrigger` 파생) 또는 상호작용(`TerInteractableActor` 파생) 기반 BP의 Components에 **Event Host**, **Event Receiver**, **Event Cinematic Receiver**를 하나씩 추가한다. 1회성 기록(`bRecordCompletion`)을 쓸 BP에는 **World Progress**도 하나 추가한다. 기반 BP 하나에서 한 번 하면 그 BP를 배치할 때마다 같이 따라온다.
2. 레벨에 BP를 배치하고 Details의 컴포넌트 목록에서 **Event Host**를 선택한다. Script, Role Bindings, Record Completion, Auto Start와 **Add Missing Script Roles** 버튼이 여기에 있다. 값은 배치 인스턴스마다 따로 저장되고 액터를 옮겨 Construction Script가 다시 돌아도 유지된다.
3. 같은 BP의 Actions에 **Start Event Host**를 추가하고 `EventHost`를 비워 둔다. 비어 있으면 트리거는 자기 자신, 상호작용은 상호작용 대상 액터의 호스트를 시작한다. Construction Script에서 연결할 필요가 없다. `EventHost`는 다른 액터의 호스트를 시작할 때만 그 액터를 지정한다.
4. 호스트 컴포넌트는 액터당 하나다. 두 개 이상이거나 Receiver가 빠졌거나, 1회성인데 World Progress가 하나가 아니면 데이터 검증이 오류를 내고 런타임은 시작하지 않는다(경고 로그). Child Actor로 호스트를 넣는 구성은 레벨 인스턴스에서 설정을 편집할 수 없으므로 쓰지 않는다.

호스트와 Receiver의 런타임 초기화는 `Game`/`PIE` 월드와 유효한 메시지·Dialogue Subsystem이 있을 때만 수행한다. Blueprint Editor 미리보기/컴포넌트 시뮬레이션에서 BeginPlay가 호출되어도 메시지 등록과 자동 시작을 하지 않으며, 초기화하지 않은 객체의 EndPlay는 게임 타이머·세션 정리를 시도하지 않는다.

## 에디터 설정

공통 Base Blueprint는 `Script`를 비워 두고 만들 수 있다. 클래스 기본값·템플릿·미리보기에서는 Script 누락과 역할 연결(`RoleBindings`는 배치 인스턴스에서만 편집 가능)을 검사하지 않는다. `BossEventHost`, `WaveEventHost` 같은 자식 Blueprint 또는 배치 인스턴스에서 Script를 지정한다. 레벨에 배치된 호스트의 Script 누락은 여전히 Error다.

호스트 설정과 **Add Missing Script Roles** 버튼은 단일 `Event Host` 카테고리에 표시한다. `CallInEditor` 버튼과 프로퍼티의 카테고리 해석이 달라지는 것을 피하기 위해 이 카테고리에 `|` 계층 구분자를 사용하지 않는다.

1. Dialogue Editor에서 테스트 이벤트를 만들고 컴파일한다. 실행 모드는 `CinematicOnly`로 설정한다. Dialogue 원본 JSON을 직접 수정할 필요는 없다.
2. Action 태그 `Ter.Dialogue.Action.Event.SetActive`를 선택한다. payload v1의 `Role.Key`에 예를 들어 `EntranceDoors`를 넣고 `bActive`, `bImmediate`를 설정한다. 완료·실패 흐름을 확인하려면 노드를 `WaitForCompletion`으로 저작한다. `FireAndForget`도 호출은 하지만 실패가 그래프의 대기 실패 분기로 전달되지는 않는다.
3. 레벨에 `TerEventHostActor`(또는 그 BP 자식)를 배치하거나, 위 절차로 호스트를 붙인 트리거·상호작용 BP를 배치한다. Details에서 Event Host 컴포넌트를 선택하고 `Script`에 컴파일된 Script 에셋을 지정한다.
4. Details의 **Add Missing Script Roles**를 누른다. Script와 재귀 SubDialogue가 비동기로 로드된 뒤 빠진 키만 추가된다. 완료 여부와 로드 실패는 Output Log의 `LogTer`에서 확인한다. 기존 연결은 덮어쓰지 않는다.
5. `RoleBindings`에서 역할 종류를 선택하고 `Actors`에 레벨 액터를 스포이드로 연결한다. 새 키의 기본 종류는 `EventObject`다. `SetActive` 대상은 `TerEventActivatable`을 구현해야 한다. 문·투명벽 BP는 기존 `TerEventActiveActor`를 사용할 수 있다.
6. 호스트와 레벨을 저장한다. 1회성 기록은 같은 액터의 `WorldProgress` Component 하나를 쓰며 배치 액터 GUID와 기본 `Completed` 종류를 사용한다. `TerEventHostActor`에는 이미 하나 들어 있으므로 더 추가하지 않는다.
7. 아래 진입점 중 필요한 것을 연결한다. R1에는 별도 Policy 에셋이 필요 없다.

| 바인딩 Key | 종류 | Actors 예시 |
|---|---|---|
| `MainPlayer` | Player | 배치된 플레이어 액터 |
| `GuardA` | Enemy | 경비병 A |
| `GuardB` | Enemy | 경비병 B |
| `EntranceDoors` | EventObject | 왼쪽 문, 오른쪽 문 |

키는 호스트 안에서 유일하고 종류는 반복할 수 있다. 종류는 저작 분류이며 자동 액터 검색이나 클래스 제한을 수행하지 않는다. 모든 참조는 직접 연결한다. 런타임 스폰 플레이어·적을 종류만으로 자동 연결하는 기능은 제공하지 않는다. payload의 `FTerEventRole`에는 Key만 있고, 액터 배열은 호스트의 `FTerEventRoleBinding`에만 있다.

## 진입점과 상태

- 트리거: 기존 `TerEventTrigger` 인라인 Actions에 **Start Event Host**(`UTerEventAction_StartEvent`)를 추가한다. `EventHost`가 비어 있으면 트리거 자신의 호스트를, 지정하면 그 액터의 호스트를 시작한다. 호스트가 없으면 시작하지 않고 경고를 남긴다. `SetActive`는 유지한다. 기존 **Start Spawner Boss Combat**은 R4에서 제거됐으므로 호스트 Dialogue의 `Event.StartBossCombat`을 사용한다.
- 상호작용: 상호작용 액터 Actions에 **Start Event Host**(`UTerInteractionAction_StartEvent`)를 추가한다. `EventHost`가 비어 있으면 상호작용 대상 액터의 호스트를 쓴다. 호스트가 없거나 시작할 수 없으면 상호작용 옵션이 비활성이다. 기존 `UTerInteractionAction_Dialogue`는 대화 전용이다.
- BP·C++: `Find Host Component`(`UTerEventHostComponent::FindHostComponent`) 또는 `TerEventHostActor`의 `Get Event Host`로 호스트 컴포넌트를 얻고 `StartEvent(StartingPlayer)`에 같은 월드의 로컬 Pawn 또는 PlayerController를 넘긴다. 반환값은 세션 요청 수락 여부다. 최종 완료 여부를 뜻하지 않는다. `GetEventState`는 `NotStarted`, `Running`, `Completed`를 제공한다.
- 자동 시작: `bAutoStart` 기본 false. `bRecordCompletion`이 켜진 경우만 진행도 준비를 기다린다. 로컬 PC·준비 중 Receiver 등 일시적인 대기는 0.1초 타이머로 재시도한다. 시작 성공·기존 실행·영구 완료는 레벨 수명의 자동 시작 기회를 소모한다. 빈 Script·Receiver 등록 실패·Playback의 요청 거절은 한 번 경고하고 재시도를 멈춘다. 월드 리셋이 자동 시작 기회를 재무장하지 않는다.

`Running`에는 Script 비동기 준비 단계도 포함한다. 실행 중 재요청은 무시한다. 정상 완료 후 비1회성 호스트는 다음 명시적 시작을 허용한다. 실패·취소는 `NotStarted`로 돌아간다.

`bRecordCompletion` 기본 false. 켜면 진행도 준비 전에는 시작하지 않으며, 이미 저장된 완료는 실행하지 않는다. 정상 세션 완료 때만 `RecordCompleted()`를 호출한다. 기록 불가 시 경고를 남기고 현재 실행 수명에서는 완료 상태를 유지한다. 실패·취소에는 기록하지 않는다. 저장 슬롯 지원과 실제 저장 시점은 기존 WorldProgress/Save 흐름에 따른다.

월드 리셋은 소유 세션을 중지하고 `NotStarted`로 되돌린다. 영구 완료 기록은 지우지 않으므로 1회성 완료는 계속 실행이 차단된다. 문·스포너 등 대상 액터의 원상 복구는 각 액터의 리셋 책임이다. 종료는 세션 중지 → Receiver 등록 해제 → 리스너 해제 → 자체 자원 정리 순서를 따른다. 같은 액터의 컴포넌트끼리는 EndPlay 순서가 정해져 있지 않으므로, 호스트 컴포넌트는 소유 액터의 `OnEndPlay`(엔진이 컴포넌트 EndPlay보다 먼저 보냄)에서 이 순서로 정리한다. 액터 Destroy, 스트리밍 언로드, PIE 종료가 모두 같은 경로를 탄다. 호스트 컴포넌트만 따로 제거돼도 같은 정리를 한다. Receiver만 따로 제거되면 그 Receiver가 먼저 호스트 세션을 멈추고, 호스트는 다시 시작하지 않는다.

## 스폰·웨이브 저작 (R2)

1. 요청으로 등장시킬 `ATerEnemySpawner`의 **Wait For Event Spawn**(`bWaitForEventSpawn`)을 켠다. 기본 false인 스포너는 기존 자동 스폰을 유지한다. Experience·진행도 준비 후 적 클래스를 비동기로 미리 로드하므로, 대기 옵션을 켜도 로드를 요청 시점까지 미루지 않는다.
2. 호스트 역할 `Wave1`, `Wave2`, `BossSpawner` 등에 스포너 액터들을 연결한다. 적 Pawn을 직접 연결하지 않는다. 역할 종류는 분류용이며 모든 연결 액터가 `ATerEnemySpawner`여야 한다.
3. 세 Action의 payload는 `FTerEventSpawnerPayload` v1이고 `Role.Key`를 입력한다. 태그는 아래와 같다.

| 태그 | 완료 조건 |
|---|---|
| `Ter.Dialogue.Action.Event.Spawn` | 역할의 모든 스포너가 전투 가능. 처치 기록이 있으면 이미 충족한 것으로 즉시 완료 |
| `Ter.Dialogue.Action.Event.WaitDefeated` | 역할 스포너의 적 전멸. 이미 처치 상태면 즉시 완료. 아직 생성된 적도 처치 기록도 없는 스포너는 즉시 Failed |
| `Ter.Dialogue.Action.Event.StartBossCombat` | 모든 스포너의 보스 Controller에 세션 Player의 현재 Pawn으로 `StartCombat` 호출 |

웨이브 예: `Spawn(Wave1, WaitForCompletion)` → `WaitDefeated(Wave1, WaitForCompletion)` → `Spawn(Wave2, WaitForCompletion)` → `WaitDefeated(Wave2, WaitForCompletion)` → End. 두 역할을 동시에 기다리려면 먼저 각각 Spawn을 완료하고 Parallel의 각 lane에 WaitDefeated를 둔 뒤 Join한다. 비동기 Spawn을 Forget로 보내고 곧바로 WaitDefeated를 실행하면 아직 생성되지 않아 실패할 수 있다. 로드 시간을 포함하도록 Action timeout도 설정한다.

트리거에서 단순 등장만 요청하려면 인라인 **Spawn Enemies**(`UTerEventAction_Spawn`)의 `Spawners` 목록을 지정한다. 반환 성공은 요청 수락/이미 충족을 뜻하며 비동기 생성 완료를 뜻하지 않는다. 처치 대기는 호스트로 작성한다.

스포너의 `RequestSpawn()`은 `Pending`, `CombatReady`, `AlreadyDefeated`, `Failed`를 구분한다. 실제 전투 가능 알림은 `OnSpawnedEnemyCombatReady`이며 처치 기록만으로 이 알림을 발생시키지 않는다. 현재 생성·Controller·ASC 설정 직후 `NotifyCombatReady(Enemy)`를 호출한다. 후속 디졸브 구현에서는 그 호출을 연출 종료 지점으로 옮기고 같은 API를 사용한다. 이전 Pawn의 late 호출은 무시한다.

대기 Receiver는 요청 사본과 요청별 스포너 관찰 핸들을 보관한다. 완료/Cancel/취소 Release에서 해당 대기만 정리하며 생성된 적을 롤백하지 않는다. 정상 Release의 독립 Forget 대기는 유지하고 완료나 대상 종료 때 정리한다. 세 Action은 스킵을 지원하지 않는다. 리셋 시 호스트가 세션을 취소하고, 스포너는 적을 지운 뒤 요청 대기로 돌아간다. 영구 처치와 리셋 사이클 처치 기록은 기존 WorldProgress/WorldReset 규칙을 따른다.

R4부터 `BossAIController::StartCombat`은 인트로 분기 없이 바로 전투를 시작한다. 인트로가 필요하면 호스트 Dialogue에서 `PlayCinematic(WaitForCompletion)` → `StartBossCombat` 순서로 저작한다. R4b(D63)부터 시네마틱 Receiver만 역할의 스포너를 그 스포너가 만든 유효하고 아직 처치되지 않은 적 Pawn으로 변환한다. 배치 액터는 그대로 사용하고, 스폰된 적이 없거나 처치된 스포너는 역할 키·스포너 이름을 로그에 남기고 Action을 실패시킨다. 호스트와 다른 Action의 역할 해석은 유지한다.

## 시네마틱 저작 (R3)

임시 디버그 표시(Shipping 제외): 에디터 Output Log의 콘솔 입력이나 게임 콘솔에서 `Ter.Cinematic.Debug 1`로 켜고 `Ter.Cinematic.Debug 0`으로 끈다. 화면에 Lease(로드~복귀 소유권), Active(재생 중 입력 차단), CanSkip, Prompt, SkipRequested, 홀드 경과/기준 시간·진행률, 누른 키, 현재 매핑된 스킵 키와 Session/Request ID를 표시한다. `Mapped skip keys: NONE`이면 InputConfig의 native tag와 현재 적용된 IMC를 확인한다. 표시가 전역으로 꺼져 있으면 `EnableAllScreenMessages`를 실행한다. 기본 off이며 꺼져 있을 때 갱신 타이머는 돌지 않는다. 실제 안내 위젯과 별개로 gameplay HUD suppression 중에도 표시한다.

호스트 기본 `UTerEventCinematicReceiverComponent`가 `Ter.Dialogue.Action.Event.PlayCinematic` v1을 담당한다. payload `FTerEventCinematicPayload`의 `Sequence`는 LevelSequence soft 참조, `OriginRole.Key`는 선택적 기준 역할, `ReturnFadeDuration`은 복귀 페이드 시간(기본 0.2초, 0이면 생략)이다. 기준 역할이 있으면 정확히 한 액터를 연결하며 위치·Yaw만 원점에 적용한다. 역할 이름과 같은 시퀀스 binding tag가 있으면 그 역할의 모든 액터를 전달한다. 태그가 없는 역할은 시퀀스 바인딩에 사용하지 않는다. Sequence의 플레이어 카메라는 싱글 로컬 플레이어 기준이다.

1. Dialogue Editor에서 **WaitForCompletion**과 **Allow Action Skip**을 켠다. Forget는 재생 전에 Failed다. Action timeout은 로드·시퀀스·복귀 페이드를 모두 포함하도록 설정한다.
2. 시퀀스 에셋에 역할 이름과 같은 binding tag를 저작한다. PP·마스크·애니메이션·마지막 프레임의 가리기는 시퀀스가 소유한다. 자연 종료는 끝에서 일시정지하고 다음 틱에 Stop/RestoreState·플레이어 Pawn 카메라 복귀·검정에서 걷히는 페이드 후 완료한다.
3. 기존 player InputConfig의 NativeInputActions에 `Ter.Player.Input.CinematicSkip`과 새 Boolean Input Action을 추가하고 기존 IMC에 키보드·마우스·게임패드용 디지털 스킵 키를 매핑한다. 별도 IMC를 추가하지 않는다. raw 키 이벤트와 현재 적용된 Enhanced Input 매핑을 사용하므로 Hold trigger를 중복 저작할 필요가 없다.
4. 재생 중 아무 디지털 버튼을 누르면 안내 상태가 켜지고 스킵 키를 기본 **3초** 홀드하면 스킵을 요청한다. PC 기본값 `CinematicSkipHoldDuration`으로 조정한다. 키 해제·Flush·포커스 상실·로딩/전환 차단 진입 시 진행도를 초기화한다. 차단 중 입력은 게임 동작으로 전달하지 않는다. 스킵도 마지막 상태 평가/복구·카메라 복귀·복귀 페이드 후 Skipped ACK를 보낸다.
5. UI는 `Ter.Player.Message.CinematicSkip.Changed`의 `FTerCinematicSkipState`를 구독하고 Player로 필터링한다. SessionId/RequestId, bActive, bShowPrompt, bCanSkip, HoldProgress(0~1), HoldDuration을 사용한다. 구독 후 `Ter.Player.Message.CinematicSkip.Request`에 Player를 넣은 `FTerCinematicSkipStateRequest`를 보내 스냅샷을 요청하거나 PC의 `GetCinematicSkipState`를 호출한다. 안내 UI는 gameplay HUD suppression과 별도로 표시해야 한다. 위젯은 이번 코드에서 생성하지 않는다.

스킵 직후에는 자연 종료와 같은 마지막 유효 프레임을 Pause로 유지한다. 다음 틱 카메라 복귀 때 시퀀스를 Stop·복구하고 복귀 페이드가 끝나야 Skipped ACK를 보낸다. 거부된 스킵은 다시 홀드할 수 있으며 시네마틱 도중 사망했다면 입력 차단 해제 뒤 사망 화면 조건을 다시 평가한다(PC 종료 중 제외).

HUD suppression은 Action RequestId로 시퀀스 재생 구간에만 켜며 입력 차단도 재생 종료/스킵/취소 때 해제한다. PC의 단일 cinematic 소유권은 비동기 로드부터 복귀 페이드 완료까지 유지한다. 같은 PC에 중복 시네마틱을 요청하면 후발 요청이 Failed다. **같은 세션에서 다른 스킵 가능 Action을 시네마틱과 병렬로 저작하지 않는다.** 현재 managed Skip API는 세션의 스킵 허용 Action 집합을 대상으로 한다.

Cancel·취소/정상 Release·EndPlay는 로드·시퀀스·소유 페이드·HUD·입력을 정리하고 완료를 보내지 않는다. Wait 전용이므로 정상 Release에 남길 Forget 작업은 없다. 정상 완료/스킵은 정리를 마친 뒤 typed completion을 보낸다. 스킵 시 ACK 제한은 호스트 runtime Policy에서 복귀 페이드 + 여유 2초 이상으로 맞춘다. 게임 일시정지/시간 배율 변경 중에도 watchdog은 실시간이므로 실제 연출 검수가 필요하다.

기존 resident 검증은 스킵 허용이 꺼진 PlayCinematic과 Wait가 아닌 노드를 경고한다. 미로드 Script/SubDialogue는 기존 불완전 검증 경고를 따른다. R5의 로딩 조건은 `IsSkipLoadingReady`와 `TryFinishAfterSequence`에 추가할 수 있으며 R3에서는 항상 허용·즉시 복귀한다. 로딩 게이트는 후속 R5다.

## 크런치 연출 이전 (R4)

보스의 기존 `CrunchIntro` 기본 서브오브젝트는 `UTerCinematicEffectsComponent`로 변경됐다. C++ 멤버는 `CinematicEffects`이며 클래스·프로퍼티 CoreRedirect를 제공한다. 시퀀스 재생·Dialogue·몽타주·페이드·FXAA·PP/MID 생성은 이 컴포넌트가 담당하지 않는다. 기존 IntroDialogue/IntroSequence/IntroMontage/DesaturationMaterial/ReturnFadeDuration/bEnableCinematicFXAA 설정은 제거됐으므로 호스트·시퀀스의 새 저작 설정으로 이전한다.

크런치처럼 스폰된 보스는 호스트의 `Boss` 역할에 보스 스포너를 연결한다. `LS_Crunch_CombatStart`의 `Boss` 바인딩 태그를 확인한다. 같은 역할을 시네마틱과 `StartBossCombat`에 공용으로 사용할 수 있다. `PlayCinematic`의 태그 바인딩·`OriginRole`에는 스폰된 보스가, `StartBossCombat`에는 스포너 자체가 쓰인다. 변환 결과는 중복을 제거하며 `OriginRole`은 변환 후 정확히 한 액터여야 한다.

이벤트 대기 스포너는 `Spawn(Boss, WaitForCompletion)` → `PlayCinematic(WaitForCompletion)` → `StartBossCombat(Boss)` 순서로 저작한다. 앞선 Spawn이 "전투 가능" 알림 뒤 완료되어야 적이 이미 존재한다(D11). FireAndForget Spawn 직후 PlayCinematic은 Pending 스포너의 적이 아직 없어 실패할 수 있으며, 시네마틱 Receiver는 스폰을 기다리지 않는다. 재생 중 바인딩된 적이 처치·파괴되는 경우 별도 감시나 재바인딩은 하지 않는다. 시퀀스의 무효 바인딩 처리·계속 재생 여부는 PIE 확인 대상이다.

1. 에디터 재시작 후 `BP_BossCrunch`와 자식 BP를 열어 `CrunchIntro` 서브오브젝트가 한 개이고 새 클래스인지 확인한다. 유지 대상 컴포넌트 공통 설정·상속 override가 남는지 확인한 뒤 컴파일·저장하고 재시작 후 다시 확인한다. 제거된 인트로 전용 설정은 보존 대상이 아니다.
2. 컴포넌트의 `MaskStencil` 기본 246을 PP 머티리얼과 타이틀의 `CinematicStencil`에 맞춘다. Character는 주 SkeletalMesh, 그 외 액터는 첫 MeshComponent에 적용한다. 필요하면 파생 컴포넌트에서 setter를 확장한다.
3. 원점용 MPC에 Vector `WaveOriginWorld`를 만들고 컴포넌트 `WaveOriginCollection`에 지정한다. 다른 이름이면 `WaveOriginParameter`도 맞춘다. 등록 시 비동기로 미리 로드하며 마스크를 켤 때의 소유 액터 위치를 기록한다. 로드가 늦으면 켠 시점의 위치를 로드 완료 때 기록하며 동기 대기하지 않는다. 마스크가 이미 꺼졌다면 늦은 콜백은 기록하지 않는다. MPC가 없으면 마스크만 적용한다.
4. `LS_Crunch_CombatStart`의 `Boss` 바인딩 아래 컴포넌트 트랙에 bool **Cinematic Mask Enabled**를 추가한다. 기본 false에서 필요한 구간만 true로 키를 잡고 섹션은 **Restore State**로 설정한다. setter는 처음 켤 때 custom depth/stencil을 저장하고 끄면 이전 값을 복구한다. 반복 true 평가로 원래 값을 덮어쓰지 않으며 EndPlay/등록 해제 때도 정리한다.
5. 시퀀스에서 PP Spawnable+탈색 머티리얼, MPC 진행도 트랙, `Boss` 애니메이션 트랙, FXAA CVar 트랙을 저작한다. `WaveOriginWorld`를 MPC 트랙으로 동시에 덮어쓰지 않는다. CVar도 종료·스킵·취소 시 이전 값이 복구되는지 확인한다.

마스크 중간 스킵·취소·레벨 종료와 에디터 스크럽에서 stencil/custom depth 원복을 확인한다. 여러 컴포넌트가 같은 MPC의 원점을 동시에 쓰는 연출은 피한다. 컴포넌트는 MPC 원점을 복구하지 않으므로 다음 연출은 자신의 원점을 기록해야 한다. BP 리다이렉트·시퀀서 복구·화면 결과는 빌드만으로 검증되지 않는다. 팀원에게 기존 AI 인트로 경로가 제거됐고 호스트/시퀀스로 이전됐음을 공유한다.

## 이벤트 대사·자막 저작 (R8)

이벤트 호스트는 별도 Policy 에셋 없이 `bPublishSubtitles=true`인 transient Policy로 재생한다. Dialogue Editor에서 `CinematicOnly` Script의 Line을 `Timed`로 설정하고 화자·텍스트·선택적 Voice Asset·양수 Minimum Display Seconds를 지정한다. 시간은 음성 길이와 비슷하게 맞춘다. 음성은 비동기 2D 재생이며 음성 길이로 그래프 시간을 늘리지 않는다.

- 대사를 기다림: `Spawn(Wave1, WaitForCompletion)` → 보스 Timed Line들(`Continue Immediately=false`) → `WaitDefeated(Wave1, WaitForCompletion)`.
- 대사와 이벤트 동시 진행: Timed Line(`Continue Immediately=true`) → `Spawn(Wave1, WaitForCompletion)` → `WaitDefeated(Wave1, WaitForCompletion)`. 자막·음성의 표시 시간 동안 그래프는 스폰/처치 대기를 수행한다.
- 대사 뒤에 Parallel로 복수 Action을 시작할 수 있다. **Line은 Parallel 갈래 안에 넣지 않는다.** 연속 즉시 진행 Line은 앞 대사를 교체하므로, 여러 대사를 순서대로 들려주려면 대기 Line 또는 명시적 Delay/Wait 간격을 둔다. 자동 큐·별도 세션 시작 Action은 없다.

같은 세션의 다음 Line은 이전 자막·음성을 교체한다. 최상위 End는 마지막 대사 시간까지 세션을 유지한 뒤 완료/진행 기록을 처리한다. 취소·실패·월드 리셋·EndPlay는 즉시 정리하며, 시작 플레이어의 ASC가 제공하는 `Ter.Combat.State.Dead` 활성화도 호스트 세션을 취소한다. 이미 사망한 플레이어의 시작은 거부한다. 시작 시 ASC가 없는 커스텀 PlayerController/Pawn에는 사망 자동 취소 연결이 없으므로 별도 연결이 필요하다.

TerPlayerController의 시네마틱 재생 입력 활성화 시, 같은 플레이어의 현재 이벤트 자막·음성/비동기 음성 로드를 지운다. 그래프의 현재 Action은 유지하고, 대기 Line의 원래 deadline도 유지한다. 시네마틱 중 이후에 시작되는 대사를 전역 차단하지는 않는다. 기존 Action Skip 계약과 입력은 바꾸지 않으며 대사만 지울 때는 Runner의 `ClearTimedLine()`을 사용할 수 있다. 즉시 진행/Action/Delay/Parallel/마지막 대사 종료 대기는 snapshot 지원 대상이 아니다.

사용자 에디터 작업:

1. 성공 빌드 후 에디터를 재시작하고 Script를 새 schema로 컴파일·저장한다. 기존 compiled Script 재컴파일은 과거 snapshot fingerprint를 바꿀 수 있다.
2. HUD 레이어의 입력을 차단하지 않는 테스트 자막 위젯을 만든다. 이벤트 시작 전에 `Ter.Dialogue.Message.Subtitle.Show` / `.Clear`를 `FTerDialogueSubtitleMessage`로 구독한다. World/Player를 필터링하고 최신 Show를 표시하며, Clear는 표시 중인 SessionId·PresentationId가 모두 같을 때만 적용한다. 파괴 시 구독을 해제한다. 위젯 구현은 C++ 작업에 포함하지 않는다.
3. 위 두 그래프 예제와 대사 → PlayCinematic(Wait) 예제를 저작한다. 음성 교체, 사망·실패·리셋, 마지막 Line → End, 병렬 Action 실행 중 자막 만료를 PIE에서 확인한다. 여러 세션 음성은 별도 중재하지 않는다.

## 팝업·목표 추적·장착 (R6)

`ShowPopup`은 범용 UI Receiver, `TrackObjective`는 Objective Receiver, `EquipItem`은 기존 Event Receiver가 처리한다. 메시지/동기 ACK·닫힘 계약, 진행도 ViewModel, 다섯 신호 설정, 일시정지 공존과 PlayerState 자동 장착 옵션은 [R6 저작 안내](R6_PopupObjectiveEquipment.ko.md)를 따른다. 위젯 제작과 Dialogue 그래프 컴파일·저장은 사용자/UI 담당 작업이다.

## 검증과 확장 경계 (공통)

호스트 데이터 검증은 Script payload에서 공통 `FTerEventRole` 값을 찾아 연결 누락을 Warning, 미사용 연결을 Info로 보고한다. 연결의 null/다른 월드 액터도 경고한다. 검증 자체는 동기 로드하지 않는다. Script/SubDialogue가 미로드 상태면 불완전 검증 경고를 남기므로 **Add Missing Script Roles** 완료 후 다시 검증한다. Script를 바꾼 뒤에도 버튼을 다시 사용한다. 역할 자동 채움은 대상 액터까지 선택하지 않는다.

호스트의 런타임 Policy는 UI와 세션 전체 HUD 숨김을 끈다. 기존 Policy의 `bHideHUDDuringSession`은 true가 기본이다. 시네마틱 동안의 HUD 숨김·입력 차단은 전용 시네마틱 Receiver가 담당한다.

역할 해석은 호스트 map 조회만 사용한다. 수신자는 `CompletionOwner`, TargetActor, World, SessionId와 RequestId를 검사한다. 기본 Receiver는 요청 복사본을 GC 추적 map에 보관하고 완료 전에 제거한다. 즉시 SetActive는 스킵 비지원이며 Cancel은 실행 중 요청을 폐기하고 ACK나 자동 롤백을 하지 않는다. 정상 Release는 독립 FireAndForget를 취소하지 않는다. 이후 Action은 기본 Receiver에 명시적 처리 함수를 추가하거나, 시네마틱·튜토리얼 등 도메인 Component를 붙인다. 같은 호스트에서 동일 exact ActionTag의 완료 책임자는 하나여야 한다.

스트리밍 전환 중 유지되는 레벨에 호스트를 둔다. 연결 액터가 제거되거나 다른 월드에 있으면 Action이 실패한다. 모든 대상을 사전 검증하되, 활성화 BP가 중간에 액터를 파괴한 경우 이미 적용한 다른 액터 상태를 자동 롤백하지 않는다.

사용자·Claude의 후속 확인: 복수 문 활성화, 미연결 실패, 준비 중 중복 요청, 실행 중 리셋·재진입, 1회성 저장/로드, 자동 시작, 두 진입점, HUD 유지, 버튼/검증 표시. 빌드 결과와 미실행 범위는 shared design handoff의 최신 `Codex → Claude` 항목을 따른다.
