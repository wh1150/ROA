# R5 — 공간 전환·시네마틱 로딩 게이트

소스 구현: `UTerWorldStreamingSubsystem`, 전용 Transition Receiver, 기반 연출 액터. 빌드·런타임 검증 결과는 shared handoff의 최신 R5 항목을 따른다. 에셋은 사용자가 에디터에서 저작한다.

## 책임과 수명

- WorldStreaming은 Game/PIE 월드별 로드·표시·숨김·언로드와 복구를 담당한다. 요청은 소유자/Session 흐름별로 분리하고 동일 서브레벨은 하나의 엔진 streaming 객체를 공유한다.
- 성공한 시네마틱 preload는 그 Session의 다음 전환에서 재사용한다. 정상 Session Release/취소는 그 Receiver가 소유한 미사용 preload를 해제한다. 완료된 공간 교체 상태는 요청과 별도이며 월드 리셋까지 유지한다.
- Transition Receiver는 단계·입력 차단·이동·연출 액터를 소유한다. 정상 Release의 독립 Forget는 계속 실행한다. 순서/실패 분기가 필요하면 WaitForCompletion으로 저작한다.
- 기반 `ATerAreaTransitionPresenter`와 Receiver는 단계 계약을 담당한다. `ATerAreaTransitionEffectPresenter`는 단계 상태·완료 보고·타일 방·주변 숨김/복원·MPC 기록을 담당하고, 하위 BP는 에셋·수치·추가 연출 훅을 지정한다(D88). 패턴 설정은 [전환 연출 안내](AreaTransitionEffects.ko.md)를 따른다.
- 이번 R5는 임시 공간 교체 복구다. 영구 길/영역의 Save/WorldProgress 연결과 기존 초기 로딩 전면 이전은 후속 작업이다. 이벤트 완료 기록만으로 공간 결과가 저장되지는 않는다.

## 에디터 설정 순서

1. 호스트 BP에 **Event Transition Receiver**를 하나 추가한다. 기존 Event Receiver/Cinematic Receiver도 유지한다. `ATerEventHostActor`는 새 컴포넌트를 기본 포함한다. 중복은 금지하며 필요한 Script에 컴포넌트가 없으면 검증 오류다.
2. `TerEventTransitionDefinition` Data Asset을 만든다. Mode와 표시/숨김 대상을 지정한다. 시네마틱 preload만 필요하면 `TerWorldStreamingDefinition`도 쓸 수 있다.
3. Sublevel 모드는 퍼시스턴트에 등록된 Blueprint streaming 레벨을 사용한다. ShowLevels/HideLevels를 지정하고 초기 로드·표시 상태를 저작한다. 훈련 공간은 원래 맵과 겹치지 않는 위치에 둔다.
4. WP 모드는 Runtime Data Layer의 ShowDataLayers/HideDataLayers, **StreamingLocation(전환 목적지)**, **RestorationLocation(복구할 원래 영역)**, 두 영역을 덮을 StreamingRadius를 지정한다. 복구 영역의 필요한 기본 Data Layer는 초기 활성 상태로 저작한다.
5. 기존 패턴을 쓰면 `BP_TerAreaTransitionPresenter` 또는 패턴 자식을 PresenterClass에 지정한다. 새 연출을 직접 만들면 `TerAreaTransitionPresenter` 기반 BP에서 아래 단계 이벤트를 구현한다. PresenterClass는 soft class 참조다.
6. 이동 목표 역할은 하나의 유효한 액터에 바인딩한다. 항상 유지되는 TargetPoint를 사용하면 목적지 스트리밍 전에도 연결하기 쉽다. 목표 위치는 캐릭터 캡슐 중심에 맞추고, **이동 목표 역할 액터는 yaw만 회전(pitch·roll 0)**하도록 저작한다. Pawn 액터 회전은 목표의 전체 회전을 사용하므로 기울어진 마커는 캡슐을 기울일 수 있다.
7. Dialogue에서 `PlayCinematic(Wait+AllowSkip) → TransitionArea(Wait) → 다음 동작`을 저작한다. 앞 PlayCinematic의 **LoadingTargets**에 같은 전환 정의를 지정하면 공간을 미리 로드한다. TransitionArea의 Definition과 선택 MoveTargetRole을 지정한다.
8. 실제 순서를 기다려야 하는 노드의 Action timeout은 시네마틱 길이/로드/단계 보고/카메라 복귀를 합친 시간보다 충분히 길게 둔다. Runner timeout에는 비동기 준비도 포함된다.

HideLevels는 기본적으로 숨김+resident 유지다. `bUnloadHiddenTargets`를 켜면 교체 확정 때 숨길 대상을 언로드한다. 취소·리셋은 다른 유효 요청이나 확정 상태가 필요로 하지 않는 초기 미로드 공간을 비동기로 언로드한다.

## 유지 배치 제약

- 시작 필수 지형과 AlwaysLoaded 레벨은 숨기지 못한다. 스트리밍 볼륨이 제어하는 레벨도 이 서비스와 동시 제어하지 않는다. 기존 시작 로딩 목록은 변경하지 않는다.
- 호스트·스포너·WorldProgress/휴식처 등 등록 참여 액터는 꺼지는 지형과 분리해 persistent/유지 공간에 둔다. 숨김만 사용해도 EndPlay·등록 해제가 발생할 수 있다.
- 서브레벨에 대해 이미 로드된 Hide 대상 및 새로 로드된 임시 Show 대상의 등록 참여 액터를 확인하며, 발견하면 실패시킨다. 실제 맵 inventory를 미리 검사한 것은 아니다.
- WP 전환 호스트는 streamed cell/Data Layer 밖의 persistent 액터여야 한다. WP의 참여 액터 Data Layer 배치는 저작자가 별도로 확인해야 한다. 이동 목표도 전환·복구 과정에서 유효해야 한다.
- 저장된 휴식처가 기본 복구 대상 밖의 언로드된 영역에 있는 기존 문제는 해결하지 않는다. 해당 레지스트리/세이브 연계는 후속 범위다.

## 연출 BP 계약

다음 표는 기반 `ATerAreaTransitionPresenter`를 직접 상속해 새 연출을 만들 때의 계약이다. `ATerAreaTransitionEffectPresenter` 하위 BP는 C++이 ID 보관·타이머·완료 보고·중단 정리를 처리하므로 `StartCover`·`StartReveal`·`Abort`를 오버라이드하지 않는다. 추가 연출은 `On*` 훅에 연결한다. 계약 이벤트를 부모 호출 없이 덮어쓰면 C++ 연출이 실행되지 않는다.

| 이벤트/함수 | BP 동작 |
|---|---|
| `StartCover(RequestId, PhaseId)` | 플레이어 둘레 가리기 시작. 이 호출의 두 ID를 Cover용으로 보관 |
| `StartReveal(RequestId, PhaseId)` | 공개 시작. 이 호출의 두 ID를 Reveal용으로 따로 보관 |
| `ReportPhaseComplete(RequestId, PhaseId)` | 해당 단계가 끝났을 때 받은 ID를 그대로 반환 |
| `Abort(RequestId)` | 즉시 중단. 공개 완료 보고를 기다리지 않음 |
| `EndPlay` | MPC 중립화, 오버레이 해제, 시작한 화면 효과/타임라인 정리. 외부 파괴에서도 반드시 실행 |

Cover의 늦은 콜백이 현재 Reveal ID를 조회해 반환하면 안 된다. 호출 당시 ID를 보존한다. 코드가 플레이어 이동과 같은 변위로 연출을 이동하므로 원점은 액터 위치를 따른다. Cancel은 Abort를 보낸 같은 경로에서 액터를 Destroy한다.

```mermaid
flowchart LR
    A["정의·클래스 비동기 준비"] --> C["Cover 보고 대기"]
    C --> L["숨김 preload 완료"]
    L --> V["표시·목적지 준비 완료"]
    V --> M["선택 이동·카메라 reset"]
    M --> S["이전 공간 숨김·교체 확정"]
    S --> R["Reveal 시작·입력 해제"]
    R --> F["공개 보고·연출 정리·완료"]
```

## 입력·오류·취소·리셋

- 기본값: 최소 격리 0초, Cover/Reveal 보고 각각 10초, 로드/활성화 각각 60초. 정의/클래스 사전 준비와 공간 복구에도 제한 시간이 있다. 빈 PresenterClass는 경고 후 연출 없이 진행하고, 지정 클래스의 로드/생성 실패는 Action 실패다.
- 현재 기다리는 단계 ID만 수락한다. 보고 timeout 또는 연출 파괴는 경고 후 다음 단계로 진행하며 재생성하지 않는다. 늦은 보고는 로그 후 무시한다.
- 시네마틱 LoadingTargets가 비면 이전 동작이다. 준비 전 스킵 안내/요청을 막고, 영상이 먼저 끝나면 마지막 화면을 유지한다. 로드 실패면 스킵을 열고 영상 종료 시 Failed를 보낸다.
- 공간 실패는 이전 목표 상태가 다시 준비될 때까지 기다리고 원래 환경 Reveal 후 Failed를 보낸다. 이미 이동했다면 교체 확정 전 실패에서 이전 transform/시선을 복원한다. 복구 자체가 실패하면 loading failure 표시와 gameplay 차단으로 이관한다.
- Cover~교체 동안 별도 소유권으로 gameplay 입력을 차단한다. Reveal 시작/Cancel에서 자기 차단만 해제하므로 리스폰·로딩 차단은 유지된다.
- **이동 직후~교체 확정 전 취소 시 플레이어 위치는 되돌리지 않음(리스폰이 정함).** `BeginRollback`의 기술 실패 복원과 달리 Cancel은 위치 복원을 하지 않는다. 사망·리셋이 아닌 수동 취소를 저작할 때도 이 차이를 고려한다.
- MovePlayer는 목표 위치/회전으로 TeleportPhysics 이동, 목표 yaw/기존 pitch/roll 0, 속도 정지와 카메라 보간 초기화를 수행한다. 별도 스트리밍 대기는 하지 않으므로 필요한 공간을 앞 Action에서 준비한다.
- 사망·월드 리셋에 따른 Cancel과 월드 종료는 완료 ACK 없이 Action을 정리한다. 리셋은 이전 요청을 폐기하고 저작 기본 상태를 복구하며 늦은 엔진 로드가 표시 목표를 되살리지 못한다.
- 호스트가 사망/리셋으로 취소한 경우와 달리, 실행 중인 플레이어 Pawn/Controller가 Destroyed·RemovedFromWorld로 사라지면 연출을 중단·정리한 뒤 Action을 실패로 완료한다. 월드 종료 등 다른 EndPlay는 완료 없이 정리한다.
- 요청 실패·취소 후 정리 폴링은 마지막 요청 수명 변화(`Wake`: 시작/commit 요청·실패·취소·준비/commit 완료)부터 최대 60초다. 그 안에는 기본 목표를 계속 적용하고, 상한에 닿으면 경고 후 폴링만 멈춘다. 다음 요청/리셋이 다시 시작하며, 정리 상한만으로 복구 실패 래치를 켜지 않는다. 리셋 복구 제한 시간 초과만 `HasRestorationFailed()`를 설정한다.
- 리스폰은 공간 복구 완료 뒤 목적지/Pawn을 준비한다. 휴식은 복구 완료 뒤 기록·저장·공개를 진행한다. 복구 ID가 다르면 오래된 알림을 무시한다. 호스트 auto-start 기회는 재표시 때 새로 부여하지 않는다.

## 사용자/Claude 런타임 확인과 성능 측정

정상/스킵/영상 선종료, 잘못된 레벨·클래스·timeout, Cover/Reveal 보고 누락·늦은 보고·외부 Destroy, 각 단계 사망/취소, 전환 완료 뒤 사망/휴식 복구를 확인한다. 두 Receiver 및 EventActiveActor의 숨김→재표시 후 재사용도 확인한다.

성능은 **미측정**이다. 실제 대상 맵에서 Unreal Insights의 Frame/CPU/Loading 구간을 기록하고 콜드 첫 진입과 재진입을 분리한다. 해상도·그래픽 설정·빌드 종류·저장장치·대상 레벨과 Actor 수를 함께 기록한다. Cover 시작~Reveal 완료의 프레임 시간, 최대/p95 프레임, 로드와 표시 단계의 긴 프레임을 비교한다. 컴파일 성공은 스트리밍 히치·PIE·Cook 검증이 아니다.
