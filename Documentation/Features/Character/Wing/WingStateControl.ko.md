# 뮤리엘 날개 상태 제어

> 현재 구조는 [뮤리엘 날개 (현재 구조)](MurielWing.ko.md)에 정리되어 있다. 이 문서는 이전 구조 기록이다.

기준일: 2026-12-01 · `develop` · 상태: 소스 반영, 사용자 빌드·PIE 검증 대기.

태그 구독 기반 상태 머신으로 바꾸는 후속 설계는 [날개 태그 기반 상태 머신](WingTagStateMachine.ko.md)에 정리한다. 그 1차 구현으로 이 문서의 이동 자세(`PoseState`의 Run·Air·Dash, `EvaluatePoseState` 규칙, `bOpenOnRun`·`MinRunSpeed`, 공격 입력 `bAttacking`·`bStrongAttack`, ABP의 클립·시간 속성) 설명은 더 이상 맞지 않는다. 현재 구조는 그 문서 9장을 따른다.

## 역할과 상태층

`ATerWingActor`가 장착 캐릭터의 이동·공격·차지를 읽고 상태를 관리한다. `UTerWingMurielAnimInstance`는 결정된 상태의 애니메이션·VFX·검 페이드를 표현한다. 외부 요청 없이 기존 조건으로 자동 동작하며 외부 요청도 받을 수 있다.

이 상태 제어는 뮤리엘 AnimInstance에 연결했다. 기본형과 메카닉의 자동 제어는 기존 AnimInstance에 유지한다. 공통 enum은 `TerWingTypes.h`로 옮겼으며 이름과 값 순서를 유지했다.

| Actor 속성 | 값 | 역할 |
|---|---|---|
| `PoseState` | Folded, Run, Air, Dash, Sprint | 기본 이동 자세의 목표 |
| `BodyState` | Idle, Transform, Return, Dash | 기본 자세 위에 겹치는 몸 클립 |
| `ChargePhase` | None, Charging, Charged | 차지 연출 단계 |

Run과 Air는 뮤리엘의 펼친 호버 자세를 사용하고 Sprint는 질주 자세로 보간한다. Folded는 접힘 목표이며 실제 접힘은 기존 CloseDelay·CloseTime을 따른다. Actor의 Idle 복귀 후에도 이전 몸 클립의 페이드가 남아 있을 수 있다.

약공·강공 여부는 `bAttacking`, `bStrongAttack`으로 읽는다. 약공은 접힘과 닫힘 지연 제거, 강공은 펼침과 준비된 발사 VFX를 유도한다. 공격 입력은 몸 클립과 동시에 존재할 수 있어 별도 단일 상태로 합치지 않았다.

## 자동 전환

### 이동 자세

`EvaluatePoseState`의 기본 규칙은 다음 순서다.

1. Dash 태그 또는 Movement의 대시 중: Dash.
2. 공격 중: 강공이면 Run, 약공이면 Folded.
3. 공중: Air.
4. 지상에서 Walk가 아니고 MinRunSpeed 초과: 질주이면 Sprint, 일반 달리기는 bOpenOnRun에 따라 Run 또는 Folded.
5. 그 외: Folded.

`MinRunSpeed`, `bOpenOnRun`, 펼침·접힘 시간, 블렌딩, VFX 설정은 기존 뮤리엘 ABP의 AnimInstance 기본값을 사용한다.

### 몸 동작과 차지

`EvaluateBodyState`는 Charge 입력 유지 시 Transform, Transform 중 Charge 해제 시 Return을 선택한다. Idle에서 Dash 태그가 새로 들어오면 Dash다. Return·Dash는 클립 종료 통지 후 Idle로 돌아간다. 이동 자세의 대시 판정과 달리 몸 클립은 태그의 새 진입을 사용하며 대시 요청을 자동 큐에 쌓지 않는다.

차지 취소도 기존처럼 Return을 재생하며 발사 VFX 경로를 사용한다. 이번 작업에서는 취소와 발사의 연출을 새로 구분하지 않았다.

Transform 진입 시 Charging으로 시작한다. ChargeCombo가 있으면 이번 차지에서 완료 플래그가 false였다가 true가 된 뒤 Charged로 전환한다. ChargeCombo가 없으면 Transform 끝에 도달한 애니메이션 통지를 완료 기준으로 사용한다. Transform을 벗어나면 None이다.

기존 AnimInstance 디버그 입력도 Actor가 읽는다. 외부 자세 요청이 없으면 `bDebugForceState`가 자동 자세 판단보다 우선한다.

## BP에서 수정하기

빌드·재시작 후 PIE에서 생성된 `BP_EllieWing_Muriel` Actor를 선택하면 Details의 `Wing > State`에서 현재 PoseState·BodyState·ChargePhase, 공격 여부와 외부 요청 여부를 볼 수 있다. `Wing > Input`에는 차지·대시 입력과 대시 시작 여부를 표시한다. BP에서도 같은 값을 읽을 수 있다. Actor 상태는 애니메이션 목표이므로 실제 펼침 정도나 남은 블렌딩은 WingMesh의 뮤리엘 AnimInstance 디버그 값을 함께 확인한다. 플레이어 디버그 컴포넌트(`BPC_PlayerDebug`)의 `Debug Mode`를 `Wing`으로 두면 Actor 상태·입력과 AnimInstance의 열림 정도·몸 클립·검 페이드·VFX 수를 머리 위에 함께 표시한다.

### 상태별 애니메이션

애니메이션은 `/Game/Ter/Ellie/Wing/Anim` 아래의 다음 시퀀스를 사용한다.

| 상태·전환 | 시퀀스 | 설정 속성 |
|---|---|---|
| Folded | `A_Ellie_WingMuriel_Fold` 반복 | FoldAnim |
| Run·Air·강공의 기본 펼침 | `A_Ellie_WingMuriel_Hover` 반복 | HoverAnim |
| Sprint | `A_Ellie_WingMuriel_Sprint` 반복, 호버와 보간 | SprintAnim |
| 접힘 ↔ 펼침 | `A_Ellie_WingMuriel_Unfold` 정방향·역방향 샘플링 | UnfoldAnim |
| 몸 Transform | `A_Ellie_WingMuriel_Transform`, 끝 자세 유지 | TransformAnim |
| 몸 Return | `A_Ellie_WingMuriel_ReturnTransform`, 종료 후 Idle | ReturnAnim |
| 몸 Dash | `A_Ellie_WingMuriel_Dash`, 종료 후 Idle | DashAnim |

Idle은 별도 시퀀스가 아니라 몸 클립이 기본 자세로 페이드하는 상태다. Charged는 추가 애니메이션 없이 Transform 끝 자세를 유지하며 VFX 단계가 바뀐다. 약공·강공 전용 날개 시퀀스도 따로 지정하지 않는다.

이 경로들은 C++ 기본값이며 모두 `EditDefaultsOnly` 속성이다. `ABP_Ellie_WingMuriel`의 Class Defaults에서 `Wing`과 `Wing > Muriel` 아래의 위 속성을 변경할 수 있다. 상태가 어떤 속성을 사용할지와 합성 방식은 C++ 로직으로 정해져 있고, `BP_EllieWing`의 Evaluate Override는 상태 선택을 바꾼다. 시퀀스만 교체하려면 ABP 기본값을 수정한다.

### 전환 규칙과 이벤트

사용자 빌드·에디터 재시작 후 `/Game/Ter/Ellie/Wing/Blueprint/BP_EllieWing_Muriel`에서 다음 항목을 사용할 수 있다.

| 항목 | 사용 방법 |
|---|---|
| `EvaluatePoseState` | Override하여 자동 이동 자세 결정 규칙 수정 |
| `EvaluateBodyState` | Override하여 자동 몸 동작 결정 규칙 수정 |
| `OnPoseStateEntered` / `OnPoseStateExited` | 이동 자세 진입·이탈 시 추가 처리 |
| `OnBodyStateEntered` / `OnBodyStateExited` | 몸 동작 진입·이탈 시 추가 처리 |
| `OnChargePhaseChanged` | 이전·새 차지 단계에 따른 추가 처리 |

Evaluate 함수는 현재 자동 목표를 반환한다. 매 Actor 업데이트에서 호출되며 같은 상태이면 진입 이벤트를 반복하지 않는다. 기본 규칙을 일부 확장하려면 Override에서 부모 함수 결과를 이용한다. 입력 속성 `bCharging`, `bDashing`, `bDashStarted`, `bAttacking`, `bStrongAttack`과 현재 상태를 읽을 수 있다. 입력 속성은 외부 요청 전의 캐릭터·디버그 입력이다.

첫 상태 업데이트에서는 두 상태층의 초기 진입 이벤트를 한 번 보낸다. 전환은 이전 상태 이탈 → 상태 변경 → 새 상태 진입 순서다. Actor EndPlay에서는 현재 상태의 이탈 이벤트를 보낸다. 기존 애니메이션·VFX·검 페이드는 C++에서 계속 처리하므로 추가 연출이 필요할 때 이벤트를 구현한다.

## 외부 요청

요청은 다음 Actor 상태 업데이트에서 처리된다. 같은 층에 여러 번 요청하면 마지막 요청을 사용하며 요청자별 우선순위나 요청 큐는 두지 않는다.

| 함수 | 효과 |
|---|---|
| `RequestPoseState(State)` | 자동 판단보다 우선하는 이동 자세 목표 유지 |
| `ClearPoseStateRequest()` | 이동 자세의 자동 판단 복귀 |
| `RequestBodyState(State)` | 자동 판단보다 우선하는 몸 동작 요청 |
| `ClearBodyStateRequest()` | 몸 동작의 자동 판단 복귀 |
| `CompleteCharge()` | 현재 Transform 중인 날개를 Charged로 전환 |

자세 요청은 해제할 때까지 유지한다. 몸 동작의 Idle·Transform 요청도 명시적으로 해제할 때까지 유지한다. Return·Dash 요청은 클립이 끝나면 요청을 자동 해제하고 Idle로 돌아간다. 같은 상태 요청만으로 재생 중인 클립을 처음부터 다시 시작하지 않는다.

Transform의 차지 완료는 `CompleteCharge()`로 알린다. 완료시켜도 Transform 요청은 유지되며 발사하려면 `RequestBodyState(Return)`을 호출한다. 자동 차지 입력이 살아 있는 동안 요청을 해제하면 자동 규칙에 따라 다시 Transform으로 진입할 수 있다. `CompleteCharge()`는 Transform 활성 중에만 유효하므로 요청 직후 같은 실행 흐름 대신 `OnBodyStateEntered(Transform)` 또는 이후 시점에 호출한다.

두 상태층의 요청은 독립적이다. PoseState=Folded를 요청해도 몸 클립 Transform은 유지될 수 있다. 접힌 기본 상태를 유지하려면 PoseState=Folded와 BodyState=Idle을 함께 요청하고 복귀할 때 두 요청을 해제한다. 기존 블렌딩과 닫힘 지연은 계속 적용된다.

BP 외부에서는 캐릭터의 BodyPartComponent → `GetPartComponent(Back)` → GetOwner → `TerWingActor` 캐스트로 참조를 얻는다. 장비 교체·해제 시 Actor가 제거되므로 보관한 참조의 유효성을 확인한다.

이 Actor는 클라이언트에서 생성되는 비복제 외형 Actor다. 외부 요청은 호출한 인스턴스에 적용되며 RPC나 상태 요청 복제는 추가하지 않았다. 장비 장착 정보의 기존 복제 방식은 유지한다.

## 검증 상태와 확인 항목

소스 참조와 diff를 점검했다. 기존 코드와 함수 본문을 비교해 뮤리엘 포즈 합성·검 페이드, 메카닉 포즈 합성, 기본형 열고 닫기, 추출한 몸 클립 재생·페이드 계산이 유지됨을 확인했다. 에디터에서 BP_EllieWing의 AnimClass가 뮤리엘 ABP인 것도 다시 읽었다. 새 상태 제어 C++를 빌드하거나 실행한 결과는 아니다.

사용자 빌드·재시작 후 아래를 확인한다.

1. 일반 이동·질주·공중·대시·약공·강공의 상태와 펼침·검 페이드·VFX.
2. 차지 시작·완료·해제·취소, Return 중 재차지, Dash 태그 유지 중 클립 종료 시 재시작하지 않는지.
3. 자세 요청 유지·해제, Idle 요청으로 자동 몸 동작 억제, Transform 요청과 완료·Return 연결.
4. Return·Dash 요청의 클립 종료 시 요청 자동 해제, 같은 상태에서 진입 이벤트가 반복되지 않는지.
5. 차지·VFX 중 교체·해제 시 종료 이벤트, 검 표시 복원과 잔여 VFX 정리.
6. 일시정지·시간 배율, 화면 밖에서 복귀했을 때 상태와 실제 클립의 동기화.

기본형·메카닉은 입력 조회와 몸 클립 재생 코드를 일부 공유하므로 기존 동작을 함께 확인한다. BP에서 새 Override와 이벤트를 확인하려면 새 C++ 빌드가 필요하다.
