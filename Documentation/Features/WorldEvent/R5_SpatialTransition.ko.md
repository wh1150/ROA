# R5 — 공간 전환·시네마틱 로딩 게이트

소스 구현: `UTerWorldStreamingSubsystem`, 전용 Transition Receiver, 기반 연출 액터. 빌드·런타임 검증 결과는 shared handoff의 최신 R5 항목을 따른다. 에셋은 사용자가 에디터에서 저작한다.

## 책임과 수명

- WorldStreaming은 Game/PIE 월드별 로드·표시·숨김·언로드와 복구를 담당한다. 요청은 소유자/Session 흐름별로 분리하고 동일 서브레벨은 하나의 엔진 streaming 객체를 공유한다.
- 성공한 시네마틱 preload는 그 Session의 다음 전환에서 재사용한다. 정상 Session Release/취소는 그 Receiver가 소유한 미사용 preload를 해제한다. 완료된 공간 교체 상태는 요청과 별도이며 월드 리셋까지 유지한다.
- Transition Receiver는 단계·이동·연출 액터를 소유하며 gameplay 입력은 차단하지 않는다. 정상 Release의 독립 Forget는 계속 실행한다. 순서/실패 분기가 필요하면 WaitForCompletion으로 저작한다.
- 기반 `ATerAreaTransitionPresenter`와 Receiver는 단계 계약을 담당한다. `ATerAreaTransitionEffectPresenter`는 단계 상태·완료 보고·타일 방·주변 숨김/복원·MPC 기록을 담당하고, 하위 BP는 에셋·수치·추가 연출 훅을 지정한다(D88). 패턴 설정은 [전환 연출 안내](AreaTransitionEffects.ko.md)를 따른다.
- 이번 R5는 임시 공간 교체 복구다. 영구 길/영역의 Save/WorldProgress 연결과 기존 초기 로딩 전면 이전은 후속 작업이다. 이벤트 완료 기록만으로 공간 결과가 저장되지는 않는다.

## 에디터 설정 순서

1. 호스트 BP에 **Event Transition Receiver**를 하나 추가한다. 기존 Event Receiver/Cinematic Receiver도 유지한다. `ATerEventHostActor`는 새 컴포넌트를 기본 포함한다. 중복은 금지하며 필요한 Script에 컴포넌트가 없으면 검증 오류다.
2. `TerEventTransitionDefinition` Data Asset을 만든다. Mode와 표시/숨김 대상을 지정한다. `RevealDelay`는 교체·이동 커밋 성공 뒤 공개 전 대기 시간(초)이며 기본 1.0, 최소 0이다. 0이면 즉시 공개하며 PresenterClass가 비어 있거나 이동 목표가 없어도 동일하게 적용한다. 기존 에셋은 새 기본값 1.0을 받으므로 전환마다 조절한다. 시네마틱 preload만 필요하면 `TerWorldStreamingDefinition`도 쓸 수 있다.
3. Sublevel 모드는 퍼시스턴트에 등록된 Blueprint streaming 레벨을 사용한다. **스트리밍 볼륨으로 관리하는 지역 간 이동은 ShowLevels/HideLevels를 비워도 된다.** 이동 목표 역할에서 도착 카메라 위치를 계산해 연결된 볼륨 레벨을 자동 준비한다. 두 목록은 볼륨으로 관리하지 않는 레벨의 표시/숨김이나 이동 없는 공간 교체에 사용한다. 초기 로드·표시 상태를 저작하고, 훈련 공간은 원래 맵과 겹치지 않는 위치에 둔다.
4. WP 모드는 Runtime Data Layer의 ShowDataLayers/HideDataLayers, **StreamingLocation(전환 목적지)**, **RestorationLocation(복구할 원래 영역)**, 두 영역을 덮을 StreamingRadius를 지정한다. 복구 영역의 필요한 기본 Data Layer는 초기 활성 상태로 저작한다.
5. 기존 패턴을 쓰면 `BP_TerAreaTransitionPresenter` 또는 패턴 자식을 PresenterClass에 지정한다. 새 연출을 직접 만들면 `TerAreaTransitionPresenter` 기반 BP에서 아래 단계 이벤트를 구현한다. PresenterClass는 soft class 참조다.
6. 이동 목표 역할은 하나의 유효한 액터에 바인딩한다. 항상 유지되는 TargetPoint를 사용하면 목적지 스트리밍 전에도 연결하기 쉽다. `TransitionArea`에서는 **연출 기준점이 옮겨 갈 지면 위치**이며, TargetPoint를 지면에 붙여 둔다. 두 이동 Action 모두 목표 Z에 플레이어 캡슐 반 높이를 한 번 더해 목표 캡슐 중심을 계산한다. 기준점은 연출 생성 때 Pawn의 캡슐 중심이다. **TransitionArea의 목표 회전은 무시하며, 단독 MovePlayer의 목표는 yaw만 회전(pitch·roll 0)**하도록 저작한다. 이동 시점 Pawn의 기준점 대비 상대 위치·높이를 유지하므로 점프 정점이나 당시 발 위치에 맞춰 목표를 옮기지 않는다. 기존 TargetPoint가 캡슐 중심 높이라면 지면 높이로 내린다.
7. Dialogue에서 `PlayCinematic(Wait+AllowSkip) → TransitionArea(Wait) → 다음 동작`을 저작한다. 앞 PlayCinematic의 **LoadingTargets**에 같은 전환 정의를 지정하면 명시적 대상을 미리 로드한다. 이 시네마틱 경로에는 이동 목표가 없으므로 볼륨 자동 프리로드는 하지 않는다. TransitionArea의 Definition과 선택 MoveTargetRole을 지정한다.
8. 실제 순서를 기다려야 하는 노드의 Action timeout은 시네마틱 길이/로드/공개 전 대기/단계 보고/카메라 복귀를 합친 시간보다 충분히 길게 둔다. Runner timeout에는 비동기 준비도 포함된다.

HideLevels는 기본적으로 숨김+resident 유지다. `bUnloadHiddenTargets`를 켜면 교체 확정 때 숨길 대상을 언로드한다. 취소·리셋은 다른 유효 요청이나 확정 상태가 필요로 하지 않는 초기 미로드 공간을 비동기로 언로드한다.

## 유지 배치 제약

- 시작 필수 지형과 AlwaysLoaded 레벨은 명시적 Hide 대상으로 지정하지 못한다. 스트리밍 볼륨이 제어하는 레벨은 ShowLevels/HideLevels 직접 지정을 계속 거부하며 아래 자동 경로로만 잠시 제어한다. 기존 시작 로딩 목록은 변경하지 않는다.
- **전환을 실행하는 자기 호스트 액터를 HideLevels에 둘 수 없다.** 정의 로드 직후 연출 생성 전에 실패·경고하며, 스트리밍 대상 해석에서도 재확인한다. Receiver 소유 액터의 레벨 패키지를 PIE 접두사 제거 후 HideLevels와 비교한다.
- 휴식처·스포너·다른 호스트는 Hide/Show 어느 쪽에도 둘 수 있다. 숨김 때 EndPlay·등록 해제가 발생하고 재표시 때 다시 등록된다. 스포너는 기존 적·AI를 정리하고, 재표시 때 처치·완료 기록을 확인한 뒤 자동 스포너만 한 번 재소환한다. 이벤트 대기 스포너는 새 Spawn 요청이 필요하다. WorldProgress 등록 해제는 전역 진행 기록을 지우지 않는다. 실제 맵 inventory/PIE 검증은 별도다.
- WP 전환 호스트는 streamed cell/Data Layer 밖의 persistent 액터여야 한다. WP의 참여 액터 Data Layer 배치는 저작자가 별도로 확인해야 한다. 이동 목표도 전환·복구 과정에서 유효해야 한다.
- 저장된 휴식처가 기본 복구 대상 밖의 언로드된 영역에 있는 기존 문제는 해결하지 않는다. 해당 레지스트리/세이브 연계는 후속 범위다.

## 도착 스트리밍 볼륨 자동 준비 (R5-fix8)

- Receiver는 Cover 완료 후 `BeginActivation`에서 이동 역할의 목표 지면+캡슐 반 높이와 연출 생성 기준점의 변위를 현재 `GetPlayerViewPoint`에 더한다. Pawn 중심 대신 이 도착 카메라 지점으로 볼륨을 판정한다. 목표 역할은 이때 해석 가능해야 하므로 persistent TargetPoint를 권장한다. 아직 언로드된 레벨 안의 목표 액터를 자동으로 찾아내지는 않는다.
- StreamingSubsystem은 `TryAcquireTransition`에서 월드의 기존 `StreamingVolumeUpdateDelay`를 보관하고 `INDEX_NONE`으로 볼륨 판정만 정지한다. 비동기 레벨 스트리밍 자체는 계속 진행한다. 공개/롤백 정리 후 Receiver `Cleanup → ReleaseTransition`에서 재개하며, 리셋·소유자 소멸·Deinitialize도 같은 해제 경로를 사용한다. 값이 외부에서 다른 값으로 바뀌었으면 덮어쓰지 않는다. 외부의 동일한 `INDEX_NONE` 재설정은 엔진 API로 식별할 수 없다.
- `VolumeStates`는 기존 명시적 `States`와 분리한 전환 수명의 임시 목록이다. disabled/editor previs 볼륨을 제외하고 `StreamingUsage`를 엔진처럼 합성한다. 다른 유효 PlayerController의 현재 시점도 합쳐 필요한 공통 레벨을 보존하며, 엔진의 client-side volume 설정·controller 사용 여부 조건을 따른다. 네트워크 지원 범위를 확장하지 않는다.
- 프리로드는 새 도착 레벨을 비표시·비동기로 로드한다. 이미 표시 중인 공통/상주 레벨은 숨기지 않는다. 활성화는 볼륨 설정에 따른 표시 목표를 적용하고 기존 레벨 준비 판정과 동일한 loaded/visible/pending 조건을 기다린다. Loading/BlockingOnLoad는 기존 표시 플래그를 유지하고, LoadingNotVisible은 비표시, LoadingAndVisibility/VisibilityBlockingOnLoad는 표시한다. 준비 중 blocking load/unload는 끈다.
- 활성화 Ready 콜백에서는 락온 해제 후 최신 도착 카메라 지점을 재판정한다. 추가 레벨이 있으면 원래 activation 제한 시간 안에서 준비를 더 기다린 뒤 다시 확인한다. 이동 프레임에 미준비 볼륨 레벨의 로드를 시작하며 진행하지 않는다.
- 이동 뒤 커밋은 출발 볼륨에만 속한 일반 로딩 레벨을 숨기고 언로드한다. `ShouldBeAlwaysLoaded()` 레벨은 모든 단계에서 로드 목표를 true로 유지하고 표시만 바꾼다. `Transition volume always loaded (visibility only)`로 볼륨 연결 Always Loaded 목록을 수집하며, 커밋은 `commit hide (always loaded)`와 `commit unload`로 구분한다. 엔진의 볼륨 언로드 cooldown을 기다리지 않고 명시적 비동기 요청을 낸다. BlockingOnLoad 전용 레벨의 바깥 상태는 엔진 규칙대로 유지한다. 자기 호스트가 자동 숨김/언로드 대상이면 이동 전 실패시켜 자기 EndPlay를 방지한다.
- 이동 전 취소는 출발 볼륨 상태로 복구한다. 이동 후 사망·수동 취소·Session 중지·Dialogue 취소는 도착 상태를 유지하고 실제 카메라에서 엔진 판정을 재개한다. 이동 표식은 teleport의 동기 취소 콜백 전에 설정한다. 기술 실패는 Receiver가 역이동에 성공한 뒤에만 출발 상태 복구를 허용하고 준비를 기다린다. 역이동 실패는 도착 상태와 loading failure를 유지하며 정상 롤백으로 보고하지 않는다. 리셋은 볼륨에 초기 `States` 기본값을 적용하지 않고 임시 소유권을 버린다. 재개 첫 판정에서 로드/표시 플래그가 달라지면 `Volume resume changed` 경고를 남긴다. 이전 지연 값이 양수면 지연이 끝난 뒤 검사하고, 기존 값이 `INDEX_NONE`이면 정지를 그대로 유지한다.
- `LogTer` Log의 `Transition volume preload`는 실제 레벨 패키지·볼륨·usage를, `Transition volume commit unload`는 내리는 레벨을 기록한다. Insights scope는 `TerStreaming_CaptureVolumeStates`, `TerStreaming_ResolveDestinationVolumes`, `TerStreaming_ApplyVolumeTargets`다. 이동 역할 없는 전환·시네마틱 preload·WorldPartition의 기존 대상 경로에는 볼륨 레벨을 추가하지 않는다.

### 실패 기한과 격리 중 GC (R5-fix9 / D103)

- 이동 역할이 있는 Sublevel 전환만 새 시간·GC 정책을 사용한다. 정의의 `StreamingWaitTimeout` 기본 20초는 Action 수신부터 준비·Cover·preload·activation·commit을 함께 제한하며, activation/commit/카메라 재확인에서 기한을 연장하지 않는다. `GarbageCollectionTimeout` 기본 3초는 커밋 뒤 GC 실제 시작과 증분 정리 완료의 최대 대기다. D96과 GC는 병렬 대기하므로 공개 전 예산은 기본 23초다. 긴 `RevealDelay`는 스트리밍 기한을 앞당겨 그대로 보장하고, 준비 단계에서 예산이 이미 소진됐으면 이동 전에 거부한다. 정의 로드 전의 moving Sublevel 준비 상한은 기본 20초다.
- 엔진이 loading 목표를 거부하거나 FailedToLoad이면 즉시 기술 실패로 보낸다. 나머지는 절대기한에 실패하며 Warning과 오류에 막힌 레벨 이름·목표 loaded/visible·실제 loaded/visible·pending/state·요청 플래그를 담는다. 정상적인 느린 로드를 오판할 수 있는 별도 진전 없음 감지는 사용하지 않는다.
- 이동 역할이 있는 전환의 Dialogue Action 제한은 **`StreamingWaitTimeout + max(RevealDelay, GarbageCollectionTimeout) + PhaseTimeout + 여유`보다 길게**, 기본값 기준 **45초 이상**으로 저작한다. Receiver가 실제 Action 시간 제한을 조회하는 공개 API는 없으며 자동 동기화하지 않는다. 정의의 시간 값을 늘리면 Action 값도 함께 늘려야 한다. 기존 롤백 복구 상한 60초와 역이동 정착 대기는 별도이므로 45초가 모든 실패 복구 완료를 보장하지는 않는다. 타이머·프레임 정지에 따른 초과도 실측으로 확인한다.
- 전환 획득부터 해제까지 `s.ForceGCAfterLevelStreamedOut`과 `s.ContinuouslyIncrementalGCWhileLevelsPendingPurge`를 전용 태그 `TerTransitionGC`의 `ECVF_SetByTemp`로 임시 0으로 둔다. 프로세스 공용 참조 수로 겹친 PIE 월드를 보호하며 마지막 해제 시 `Unset`으로 우리 태그만 제거한다. 정상·취소·실패·롤백·리셋·사망·EndPlay·Deinitialize가 같은 해제 경로를 사용한다. 남은 이력의 최고 우선순위 값으로 복귀하므로 Constructor 값·우선순위, 전환 중 하위 설정 변경, 다른 Temp 태그와 Console 값이 보존된다. Temp는 Commandline·Hotfix보다 높아 전환 중에는 이를 덮어쓰고 해제 뒤 복귀한다. Console 비0 때문에 억제할 수 없으면 전환 획득을 거부한다(Console 0은 그대로 허용). 획득·복원 로그에 값과 우선순위를 남긴다. 이전 결함으로 이미 0이 남은 에디터는 재시작 후 확인한다.
- 커밋 Completed 뒤 Subsystem이 `ForceGarbageCollection(false)`를 한 번 예약한다. 기존 GC가 남았으면 먼저 끝나기를 기다린다. 이 API는 동기 실행이 아니며 async loading 중 엔진이 GC를 보류할 수 있다. 새 GC의 started 이벤트와 `GarbageCollectComplete`를 관측하고 reachability/unhash/purge pending이 모두 false인 뒤 Receiver가 공개를 허용한다. `GetPostGarbageCollect`는 증분 purge 이전에도 오므로 완료 기준이 아니다. `RevealDelay=0`도 GC를 기다리고, GC 상한 초과는 Warning 후 공개한다. 롤백 공개는 D96·GC 대기를 우회한다.
- `gc.IncrementalBeginDestroyEnabled` 등 기존 설정을 따르고 `gc.AllowIncrementalReachability`는 변경하지 않는다. 이번 단계는 purge를 분산하며 도달성 분석의 한 프레임 비용은 남을 수 있다. 저메모리·다른 월드·외부 코드·ActorsPendingPurge 설정으로 별도 GC가 발생할 수 있으므로 전체 프로세스 GC 횟수의 절대 보장은 없다. 순차 언로드는 별도 정책이며 이번 변경에는 포함하지 않는다.

PIE에서는 `trace.start default,loadtime`로 이동 프레임의 추가 로드, `TerStreaming_DeferredGC` → `TerStreaming_DeferredGCStarted` → `TerStreaming_DeferredGCComplete`(또는 Timeout) → `TerTransition_StartReveal` 순서, 공개 전 언로드/GC, 도착 팝인, 사망·리셋·롤백 후 볼륨 동작을 확인한다. Always Loaded 볼륨 레벨은 계속 상주해야 하면 유지하고, 지역 이탈 시 메모리에서 내려야 하는 레벨만 사용자가 Blueprint 스트리밍으로 변경한다. Editor Preferences → Level Editor → Play의 **Stream Sub-Levels**도 켜고 비교한다. 에디터에 열린 레벨은 이 설정을 켜도 dirty/강제 blocking이면 PIE 복제가 발생할 수 있다. 이 변경은 PIE 복제 비용을 프리로드로 옮기는 것이며 제거하지 않는다. 전환 중 두 지역이 함께 상주하므로 메모리가 늘고, 실제 개선 수치는 별도 측정이 필요하다.

## 연출 BP 계약

다음 표는 기반 `ATerAreaTransitionPresenter`를 직접 상속해 새 연출을 만들 때의 계약이다. `ATerAreaTransitionEffectPresenter` 하위 BP는 C++이 ID 보관·타이머·완료 보고·중단 정리를 처리하므로 `StartCover`·`StartReveal`·`Abort`를 오버라이드하지 않는다. 추가 연출은 `On*` 훅에 연결한다. 계약 이벤트를 부모 호출 없이 덮어쓰면 C++ 연출이 실행되지 않는다.

| 이벤트/함수 | BP 동작 |
|---|---|
| `StartCover(RequestId, PhaseId)` | 플레이어 둘레 가리기 시작. 이 호출의 두 ID를 Cover용으로 보관 |
| `StartReveal(RequestId, PhaseId)` | 공개 시작. 이 호출의 두 ID를 Reveal용으로 따로 보관 |
| `ReportPhaseComplete(RequestId, PhaseId)` | 해당 단계가 끝났을 때 받은 ID를 그대로 반환 |
| `Abort(RequestId)` | 즉시 중단. 공개 완료 보고를 기다리지 않음 |
| `EndPlay` | MPC 중립화, 오버레이 해제, 시작한 화면 효과/타임라인 정리. 외부 파괴에서도 반드시 실행 |

Cover의 늦은 콜백이 현재 Reveal ID를 조회해 반환하면 안 된다. 호출 당시 ID를 보존한다. 연출 액터는 (목표 위치 + 캡슐 반 높이) − 연출 생성 기준점만큼 평행 이동하며 회전·레벨은 바꾸지 않는다. Cancel은 Abort를 보낸 같은 경로에서 액터를 Destroy한다.

목적지 활성화가 끝나면 Receiver가 `ApplySpatialOffset`을 먼저 호출한다. 기존 완성된 방을 목적지로 옮기고 EffectPresenter가 MPC 원점을 즉시 갱신한 뒤 주변 오브젝트·바닥을 기존 격리 규칙으로 숨긴다. 이 동기 호출이 끝난 뒤 같은 호출 스택에서 Pawn·카메라·속도를 이동하므로 목적지 가림을 0.5초 재탐색이나 다음 Tick까지 미루지 않는다. 방을 복제하거나 Cover를 다시 재생하지 않으며 방 스크롤·타일 진행 상태를 유지한다. 기본 Presenter는 평행 이동만 하고, 별도 C++ 연출은 이 virtual 함수를 오버라이드해 필요한 목적지 준비를 동기로 처리한다.

플레이어 이동 실패 시 방 위치와 MPC에 역변위를 즉시 적용한다. 커밋 실패 롤백도 같은 경로를 사용한다. 숨김·스텐실 복원 기록은 출발지와 도착지를 함께 보관하며 기존 Reveal/Abort/EndPlay 정리 경로에서 복원한다.

`TransitionArea`는 캡슐 중심 기준점 A → 목표 캡슐 중심 T′(목표 지면 위치 + 캡슐 반 높이)의 평행 이동만 적용한다. 새 위치는 T′ + (현재 Pawn 위치 − A)이며 목표 역할의 회전은 사용하지 않는다. 방은 월드 회전 `(0,0,0)`을 유지한다. Pawn·컨트롤·카메라의 현재 월드 방향과 속도·가속도·이동 입력 기준 방향을 그대로 유지하고, 걷기/공중 이동 상태를 초기화하지 않는다. 기준점 Z가 a, 목표 지면 Z가 g, 반 높이가 h일 때 현재 Z가 a + dz이면 결과 Z는 g + h + dz다. 대시·점프 공격·상호작용 접근 방향은 유지하며 점프 공격 시작 위치·상승 기준 높이는 같은 변위로 옮긴다. 카메라 시점·모드별 월드 좌표 보간값·PCM 캐시도 같은 변위로 옮기고 블렌드 가중치·충돌 거리·줌 상태를 초기화하지 않는다. 이동 프레임의 camera cut 플래그는 유지한다. 월드 고정 Focus anchor나 이전 공간의 외부 대상은 옮기지 않으므로 이후 재평가 결과는 별도 확인한다. 단독 `MovePlayer`는 기존 목표 yaw 적용·정지·카메라 초기화를 유지한다.

EffectPresenter의 방 바닥은 걷는 중에는 이동 컴포넌트의 walkable CurrentFloor 높이(없으면 발 높이)를 사용한다. 공중에서는 캡슐과 서로 Block하는 충돌만 아래로 선 검사하며, 최종 방 바닥에 FloorLift를 더한다. 겹침 전용 볼륨은 바닥으로 쓰지 않는다.

저작 팁: `TransitionArea`의 목표 yaw는 무시된다. 플레이어가 덮기 중 카메라를 돌렸더라도 이동 순간에는 그 방향을 유지하므로 방의 같은 벽·모서리를 계속 본다. 단독 `MovePlayer`의 목표는 기존처럼 yaw만 회전(pitch·roll 0)하도록 저작한다.

```mermaid
flowchart LR
    A["정의·클래스 비동기 준비"] --> C["Cover 보고 대기"]
    C --> L["숨김 preload 완료"]
    L --> V["표시·목적지 준비 완료"]
    V --> P["기존 방 이동·MPC 갱신·도착지 가림"]
    P --> M["같은 호출에서 선택 연속 이동·카메라 상태 변환"]
    M --> S["이전 공간 숨김·교체 확정"]
    S --> W["RevealDelay와 GC 정리 완료 대기 (상한 있음)"]
    W --> R["Reveal 시작"]
    R --> F["공개 보고·연출 정리·완료"]
```

## 입력·오류·취소·리셋

- 기본값: 최소 격리 0초, Cover/Reveal 보고 각각 10초, 로드/활성화 각각 60초. 정의/클래스 사전 준비와 공간 복구에도 제한 시간이 있다. 빈 PresenterClass는 경고 후 연출 없이 진행하고, 지정 클래스의 로드/생성 실패는 Action 실패다.
- 현재 기다리는 단계 ID만 수락한다. 보고 timeout 또는 연출 파괴는 경고 후 다음 단계로 진행하며 재생성하지 않는다. 늦은 보고는 로그 후 무시한다.
- 공개 전 대기에는 연출 보고 timeout을 적용하지 않고 늦은 보고도 무시한다. 로드 실패·롤백의 원래 환경 공개에는 이 대기를 적용하지 않는다. 대기 중 Cancel·Pawn/Controller EndPlay·Receiver EndPlay는 기존 정리 경로에서 대기 타이머도 해제하고 연출을 중단한다. Cancel은 완료를 보내지 않으며 커밋된 공간은 기존 월드 리셋 복구가 되돌린다.
- 시네마틱 LoadingTargets가 비면 이전 동작이다. 준비 전 스킵 안내/요청을 막고, 영상이 먼저 끝나면 마지막 화면을 유지한다. 로드 실패면 스킵을 열고 영상 종료 시 Failed를 보낸다.
- 이동 전 실패는 기존 복구를 유지한다. 이동 뒤 출발 레벨 숨김·언로드 요청이 아직 없으면 **현재 Pawn·컨트롤 회전·속도·카메라에 이동의 역변환**을 적용한 뒤 출발 복구를 기다리고 원래 환경 Reveal 후 Failed를 보낸다. 이동 뒤 움직인 상대 위치를 보존하며 시작 transform으로 고정 복원하지 않는다. 복구 자체가 실패하면 loading failure 표시와 gameplay 차단으로 이관한다.
- 출발 레벨 숨김·언로드 요청이 하나라도 나간 뒤 커밋 Completed 전 실패하면 **역이동하지 않고 도착지에 남는다(D106)**. Subsystem이 실제 setter 직전 시작 신호와 명시 레벨에 적용한 목표를 보관한다. 실패 상태 변경·취소 전에 도착 Show/출발 Hide 목표를 보존해 출발 snapshot을 재적용하지 않는다. Receiver는 취소 전 신호를 읽고 요청 취소 → GC delegate·대기 해제 → GC lease 반환 → 볼륨 판정 재개 → 기존 공개 → Action Failed 순서로 끝낸다. `RestoreTransitionSource`, GC/D96 대기, loading failure 화면은 거치지 않는다. 볼륨은 실제 도착 위치로 판정하고 부분 언로드된 출발 레벨을 계속 내린다. 이미 예약한 엔진 GC는 취소할 수 없어 공개 중 1회 실행될 수 있다. 커밋 Completed 뒤 실패는 기존 위치 유지 정책을 따른다. 전환 Receiver는 정상 공개와 마찬가지로 새 입력 차단을 추가하지 않는다.
- Cover~교체~Reveal 동안 이동·공격·대시·락온 입력을 전환 Receiver가 차단하지 않는다. 방 안 제자리 이동은 기존 EffectPresenter가 담당한다. 전환 전용 PC 차단 API는 제거했으며 리스폰·로딩·시네마틱·복구 실패 차단은 유지된다.
- `TransitionArea`가 실제 이동하기 직전에 기존 락온을 해제한다. 이전 공간의 대상과 카메라 요청을 함께 정리하며, 기술 실패 롤백 때 자동 재락온하지 않는다. 이동 목표가 없는 전환과 단독 `MovePlayer`에는 이 정책을 적용하지 않는다.
- **이동 직후~교체 확정 전 취소 시 플레이어 위치는 되돌리지 않음(리스폰이 정함).** `BeginRollback`의 기술 실패 복원과 달리 Cancel은 위치 복원을 하지 않는다. 사망·리셋이 아닌 수동 취소를 저작할 때도 이 차이를 고려한다.
- **단독 MovePlayer Action**은 목표 지면 위치 + 캡슐 반 높이(Z = g + h)/목표 회전으로 TeleportPhysics 이동, 컨트롤 목표 yaw/기존 pitch/roll 0, 속도 정지와 카메라 보간 초기화를 수행한다(D83 유지). 별도 스트리밍 대기는 하지 않으므로 필요한 공간을 앞 Action에서 준비한다.
- 사망·월드 리셋에 따른 Cancel과 월드 종료는 완료 ACK 없이 Action을 정리한다. 리셋은 이전 요청을 폐기하고 저작 기본 상태를 복구하며 늦은 엔진 로드가 표시 목표를 되살리지 못한다.
- 호스트가 사망/리셋으로 취소한 경우와 달리, 실행 중인 플레이어 Pawn/Controller가 Destroyed·RemovedFromWorld로 사라지면 연출을 중단·정리한 뒤 Action을 실패로 완료한다. 월드 종료 등 다른 EndPlay는 완료 없이 정리한다.
- 요청 실패·취소 후 정리 폴링은 마지막 요청 수명 변화(`Wake`: 시작/commit 요청·실패·취소·준비/commit 완료)부터 최대 60초다. 그 안에는 기본 목표를 계속 적용하고, 상한에 닿으면 경고 후 폴링만 멈춘다. 다음 요청/리셋이 다시 시작하며, 정리 상한만으로 복구 실패 래치를 켜지 않는다. 리셋 복구 제한 시간 초과만 `HasRestorationFailed()`를 설정한다.
- 리스폰은 공간 복구 완료 뒤 목적지/Pawn을 준비한다. 휴식은 복구 완료 뒤 기록·저장·공개를 진행한다. 복구 ID가 다르면 오래된 알림을 무시한다. 호스트 auto-start 기회는 재표시 때 새로 부여하지 않는다.

## 사용자/Claude 런타임 확인과 성능 측정

정상/스킵/영상 선종료, 잘못된 레벨·클래스·timeout, Cover/Reveal 보고 누락·늦은 보고·외부 Destroy, 각 단계 사망/취소, 전환 완료 뒤 사망/휴식 복구를 확인한다. 두 Receiver 및 EventActiveActor의 숨김→재표시 후 재사용도 확인한다.

성능은 **미측정**이다. 실제 대상 맵에서 Unreal Insights의 Frame/CPU/Loading 구간을 기록하고 콜드 첫 진입과 재진입을 분리한다. 해상도·그래픽 설정·빌드 종류·저장장치·대상 레벨과 Actor 수를 함께 기록한다. Cover 시작~Reveal 완료의 프레임 시간, 최대/p95 프레임, 로드와 표시 단계의 긴 프레임을 비교한다. 컴파일 성공은 스트리밍 히치·PIE·Cook 검증이 아니다.
