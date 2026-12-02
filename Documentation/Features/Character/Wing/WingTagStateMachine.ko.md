# 날개 태그 기반 상태 머신 (설계 초안)

> 현재 구조는 [뮤리엘 날개 (현재 구조)](MurielWing.ko.md)에 정리되어 있다. 이 문서는 설계와 변경 기록이다.

기준일: 2026-12-01 · `develop` · 상태: 1차 구현 소스 반영, 사용자 빌드·PIE 검증 대기. 구현 내용은 9장.

현재 동작은 [뮤리엘 날개 상태 제어](WingStateControl.ko.md)에 정리되어 있다. 이 문서는 그 구조를 "플레이어가 상태에 진입하면 날개도 대응 상태로 진입"하는 형태로 바꾸기 위한 설계다.

## 1. 목표

- 날개는 플레이어 ASC의 게임플레이 태그 변화를 구독해 상태를 판정한다. 매 프레임 태그·이동 값을 조회하지 않는다.
- "태그 → 날개 상태 + 우선순위" 매핑과 상태별 연출 값(클립, 재생 속도, 블렌드 시간, VFX, 검 페이드)은 DA에서 관리한다.
- 상태 판정은 날개 Actor, 연출 값은 DA, 블렌드는 AnimInstance가 맡는다.
- 펼침·접힘 진행, 접힘 대기, 클립 종료 같은 날개 자체의 시간 경과는 계속 Tick·애니메이션으로 처리한다. 태그 구독으로 바뀌는 것은 상태 감지뿐이다.

## 2. 현재 구조와의 차이

| 항목 | 현재 | 변경 후 |
|---|---|---|
| 상태 감지 | 날개 Actor Tick에서 ASC 태그·이동 컴포넌트·콤보를 매번 조회 | 날개 Actor 생성 시 ASC 태그 이벤트 구독, 변화 시에만 판정 |
| 이동 자세 | 우선순위 조건으로 매 프레임 재선택(전환 제한 없음) | 태그 매핑 표의 최상위 항목이 목표 상태 |
| 펼침 진행 | AnimInstance 내부 열림 정도·타이머(숨은 상태) | 날개 상태 머신의 명시적 상태(Opening, HoldOpen, Closing 등) |
| 설정 위치 | ABP 기본값(`Wing`, `Wing|Body`, `Wing|Muriel`에 분산) | DA |

## 3. 태그 → 날개 상태 매핑 (초안)

우선순위가 높은 행부터 판정한다. 몸 동작 층(Transform·Return·Dash 클립)은 기본 층과 동시에 적용된다.

| 순위 | 플레이어 태그 | 날개 기본 층 목표 | 날개 몸 동작 | 비고(현재 동작 기준) |
|---|---|---|---|---|
| 0 | 접힘 고정 그룹(아래 표) | 접힘(대기 없이 즉시) | 진행 중 클립 종료, 새 클립 없음 | 2026-12-01 임시 결정. 이후 상태별로 다시 정한다 |
| 1 | `Ter.Player.State.Action.Dash` | 펼침(빠르게, 0.3초) | 진입 시 Dash 클립 | 반 이상 펴진 뒤 Dash 클립이 넘겨받음. 대시 오라·궤적 VFX |
| 2 | `Ter.Player.State.Action.Charge` | 현재 목표 유지 | Transform(끝 자세 유지) | 흡입 VFX. 태그 이탈 시 Return 클립 + Fire VFX |
| 2-1 | `Ter.Player.State.Action.Charge.Complete` (신규) | — | Transform 유지 | 충전 완료 오라 VFX로 교체 |
| 3 | `Ter.Player.State.Action.Attack.Strong` (신규) | 펼침(호버) | — | 다 펴지면 Fire VFX 1회 |
| 4 | `Ter.Player.State.Action.Attack` | 접힘(대기 없이 즉시) | — | 약공 |
| 5 | `Ter.Player.State.Movement.InAir` | 펼침(호버) | — | |
| 6 | `Ter.Player.State.Locomotion.Sprint` | 질주 | — | 궤적 VFX |
| 7 | `Ter.Player.State.Locomotion.Run` | 접힘 (`bOpenOnRun`이면 호버) | — | |
| 8 | `Locomotion.Walk` / `Locomotion.Idle` / 해당 없음 | 접힘 | — | 접힘 대기 후 접기 |

### 접힘 고정 그룹 (임시)

현재 날개가 반응하지 않던 상태는 우선 모두 접힘으로 고정한다(사용자 2026-12-01). 전용 동작이 필요해지면 상태별로 행을 분리한다.

| 플레이어 태그 | 상태 |
|---|---|
| `Ter.Player.State.Action.Guard` | 가드 |
| `Ter.Combat.State.Reacting`, `Ter.Combat.State.Staggered` | 피격 리액션·경직 |
| `Ter.Player.State.Action.Execution` | 처형 |
| `Ter.Player.State.Grabbed` | 잡힘 |
| `Ter.Player.State.Action.Rest`, `Interact`, `UseItem` | 휴식·상호작용·아이템 사용 |
| `Ter.Player.State.Action.Ride` | 탑승 |
| `Ter.Combat.State.Dead` | 사망 |

점프 시작·착지는 전용 동작을 두지 않는다. 공중은 5순위(`Movement.InAir` → 펼침) 규칙을 그대로 따른다.

피격 태그(`Reacting`, `Staggered`)는 플레이어에게 실제로 붙는지 구현 전에 확인한다. 순위 0이므로 대시·차지 중 피격되면 날개가 접힘으로 전환된다.

## 4. 추가가 필요한 태그와 조건 변경

| 조건 | 현재 출처 | 제안 |
|---|---|---|
| 약공·강공 구분 | 콤보 컴포넌트 `GetCurrentAttackInput()` | 공격 어빌리티가 강공일 때 `Ter.Player.State.Action.Attack.Strong` 부여 |
| 차지 완료 | 차지 콤보 `IsChargeComplete()` | 차지 콤보 컴포넌트가 완료 시 `Ter.Player.State.Action.Charge.Complete` 부여 |
| 대시 중 | Dash 태그 + 이동 컴포넌트 `IsDashing()` | Dash 태그(어빌리티 ActivationOwnedTags)만으로 대시 구간을 덮는지 확인 후 태그만 사용 |
| 달리기 속도 기준 | 속도 > `MinRunSpeed`(150) | `Locomotion.Run`·`Sprint` 태그로 대체. 이동 컴포넌트는 속도 1 미만이면 Idle 태그를 붙이므로 저속 달리기에서도 펼칠 수 있음(`bOpenOnRun`일 때만 차이) |

태그 추가는 플레이어 쪽 코드(공격 어빌리티, 차지 콤보 컴포넌트) 수정이 필요하다. 다른 시스템도 같은 상태를 쓸 수 있다.

위 태그 추가안은 확정했다(사용자 2026-12-01).

## 5. 멀티플레이 (현재 고려하지 않음)

현재 프로젝트는 멀티플레이를 고려하지 않으므로 이 설계는 로컬 플레이어 기준으로 진행한다. 이후 멀티플레이를 지원하려면 다음을 확인해야 한다.

- 이동 상태 태그(`Locomotion.*`, `Movement.InAir`)는 이동 컴포넌트가 loose tag로 붙인다. loose tag는 복제되지 않으므로, 다른 플레이어의 날개(시뮬레이티드 프록시)에서 해당 태그가 붙는지 확인이 필요하다.
- 어빌리티가 부여하는 태그(`Action.*`)가 다른 클라이언트에 복제되는지는 ASC 복제 모드(`Mixed`)와 어빌리티 설정에 따라 다르다.
- 날개 Actor는 각 클라이언트에서 생성되는 비복제 외형 Actor다. 외부 상태 요청도 호출한 인스턴스에만 적용된다.
- 기존 조회 방식도 같은 태그를 읽고 있어 이 설계로 새로 생기는 제약은 아니다.

## 6. 날개 상태 머신 (초안)

### 기본 층 상태

| 상태 | 화면 | 다음 상태 |
|---|---|---|
| Folded | 접힘 루프 | 목표가 펼침이면 Opening |
| Opening | Unfold 정방향 (OpenTime, 대시는 FastOpenTime) | 다 펴지면 Hover/Sprint, 목표가 접힘이면 Closing |
| Hover | 호버 루프 | 목표 Sprint면 Sprint, 목표 접힘이면 HoldOpen(즉시 접힘이면 Closing) |
| Sprint | 질주 루프 (호버와 StateBlendTime 블렌드) | 목표 Hover면 Hover, 목표 접힘이면 HoldOpen(즉시 접힘이면 Closing) |
| HoldOpen | 펼친 채 대기 | CloseDelay가 지나면 Closing, 목표가 다시 펼침이면 Hover/Sprint |
| Closing | Unfold 역방향 (CloseTime) | 다 접히면 Folded, 목표가 다시 펼침이면 Opening |

목표(Folded/Hover/Sprint)와 즉시 접힘·빠른 펼침 여부는 3장 매핑 표에서 가장 높은 순위로 활성화된 행이 정한다. 현재 AnimInstance의 열림 정도와 접힘 타이머로 처리하던 구간을 명시적 상태로 바꾼 것이다.

### 몸 동작 층

현재 전환(Idle·Transform·Return·Dash)을 유지하고 트리거만 태그 이벤트로 바꾼다.

- `Action.Charge` 진입 → Transform, 이탈 → Return. `Action.Charge.Complete` 진입 → ChargePhase Charged.
- `Action.Dash` 진입 → Idle이면 Dash.
- 접힘 고정 그룹 진입 → 진행 중 클립을 Idle로 페이드, 그룹이 활성인 동안 새 클립을 시작하지 않는다.

## 7. DA 구조 (초안): `UTerWingMotionData`

뮤리엘 AnimInstance의 `MotionData` 속성(ABP 기본값)으로 참조한다. 날개 Actor는 AnimInstance를 통해 같은 DA를 읽는다. 수치는 매 프레임 DA에서 읽어 PIE 중 수정이 바로 반영되며, 클립 교체는 장착할 때 뼈 표를 다시 만들기 때문에 재장착이 필요하다.

| 영역 | 필드 |
|---|---|
| 매핑 규칙 | 행 배열(11장에서 요청 방식·정확 일치·Default로 변경). 행마다 태그(하나라도 있으면 활성), 목표(Folded/Hover/Sprint), 즉시 접힘, 빠른 펼침, 몸 클립 차단 |
| 몸 동작 트리거 | Dash 태그, Charge 태그, Charge.Complete 태그 |
| 기본 층 클립 | Fold·Hover·Sprint(각 클립과 재생 속도), Unfold 클립 |
| 펼침·접힘 시간 | OpenTime, FastOpenTime, CloseTime, CloseDelay, StateBlendTime |
| 몸 클립 | Transform·Return·Dash(각 클립, 재생 속도, 페이드 시간) |
| 고급 블렌드 | EdgeBlend, UnfoldBlendTime, TransformOpenFallback |

- 매핑 규칙이 `bOpenOnRun`, `MinRunSpeed`를 대신한다. 달리기에서 펼치려면 `Locomotion.Run` 행의 목표를 Hover로 바꾼다.
- VFX·검 페이드 설정도 DA로 옮겼다(2026-12-01 후속). 뮤리엘 ABP에는 `Motion Data`와 디버그 입력만 남고, 쓰지 않는 부모 카테고리(`Wing`, `Wing|Body`, `Wing|Sway`, `Wing|IK`)는 숨긴다. 모든 DA·ABP 변수에 한국어 툴팁을 달았다.
- 1차 DA는 현재 ABP 값으로 채워 기존 동작과 비교한다.

## 8. 다음 단계

1. ~~3장의 매핑(접힘 고정 그룹 포함)과 4장의 태그 추가안을 확정한다.~~ 완료.
2. ~~6장 상태 머신과 7장 DA 구조를 확정한다.~~ 완료.
3. ~~플레이어 태그 추가 → DA·상태 머신 구현 순서로 진행한다.~~ 소스 반영(9장).
4. 구현 후 기존 동작과 같은 결과가 나오는지 DA를 현재 값으로 채워 비교한다.

## 9. 1차 구현 (2026-12-01, 빌드·PIE 검증 대기)

### 변경 파일

| 파일 | 내용 |
|---|---|
| `Player/TerPlayerTags.h/.cpp` | `Ter.Player.State.Action.Attack.Strong`, `Ter.Player.State.Action.Charge.Complete` 추가 |
| `Player/Combat/Combo/TerComboComponent.h/.cpp` | 행동 상태의 세부 태그(`GetActionDetailTags`)를 상태 변경 때 ASC loose tag로 갱신. 강공이면 `Attack.Strong` |
| `Player/Combat/Combo/TerChargeComboComponent.h/.cpp` | Charge 상태에서 충전 완료면 `Charge.Complete`. 완료 시점에 즉시 갱신 |
| `Character/BodyPart/TerWingMotionData.h/.cpp` (신규) | 7장 DA. C++ 기본값이 현재 ABP 값과 같고 기본 규칙(3장 표)을 채운다. Rules의 `Reset Rules To Default` 버튼으로 기본 규칙 복원 |
| `Character/BodyPart/TerWingTypes.h` | `ETerWingPoseTarget`(Folded/Hover/Sprint), `ETerWingBaseState`(6장 상태) 추가 |
| `Character/BodyPart/TerWingActor.h/.cpp` | 플레이어 ASC 관찰 태그에 이벤트 구독, 태그가 바뀐 프레임에만 규칙·몸 동작 입력 판정. `PoseState`는 `ETerWingPoseTarget` |
| `Character/BodyPart/TerWingAnimInstance.h/.cpp` | 몸 클립별 재생 속도·페이드 훅(`GetBodyPlayRate`, `GetBodyFadeTime`). 기본형·메카닉은 기존 값 그대로 |
| `Character/BodyPart/TerWingMurielAnimInstance.h/.cpp` | `MotionData` 참조, 기본 층 상태 머신(`BaseState`), 클립·속도·시간을 DA에서 읽음 |
| `Player/Component/TerPlayerDebugComponent.cpp` | Wing 모드에 활성 규칙·플래그, BaseState, HoldOpen 남은 시간, 사용 중인 DA 표시 |

### 사용 방법

- `ABP_Ellie_WingMuriel` Class Defaults의 `Wing|Muriel > Motion Data`에 `/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_WingMurielMotion`(기본값으로 생성)을 지정했다. 비우면 `UTerWingMotionData` 기본값(현재 동작과 같은 값)을 쓴다.
- DA는 콘텐츠 브라우저에서 Data Asset → `TerWingMotionData`로 만든다. 새 DA는 기본 규칙과 현재 클립·시간 값으로 채워진다.
- PIE 중 DA의 시간·재생 속도 수정은 다음 프레임부터 반영된다. 규칙 수정은 다음 태그 변화 때 판정되며, 규칙에 새 태그를 추가하면 재장착해야 구독된다. 클립 교체도 재장착해야 한다.
- 플레이어 디버그 컴포넌트 `Debug Mode = Wing`에서 활성 규칙과 BaseState를 확인한다.

### 기존 동작과 달라진 점

- 펼침 판정에서 이동 컴포넌트 값(`IsDashing`, `IsFalling`, 속도 > `MinRunSpeed`, `IsSprintStateActive`)을 더 읽지 않는다. 대시·공중·질주·달리기는 각 태그만으로 판정한다.
- `bOpenOnRun`, `MinRunSpeed`, `HoverPlayRate`와 뮤리엘 ABP의 클립·시간 속성을 제거하고 DA로 옮겼다. ABP에 저장돼 있던 값은 모두 C++ 기본값과 같았다.
- 기존 Run·Air·Dash 이동 자세는 기본 층 목표 Hover 하나로 합쳤다. 대시의 빠른 펼침은 규칙의 `bFastOpen`, 약공의 즉시 접힘은 `bCloseImmediately`, 강공 Fire VFX는 `bFireOnOpen`이다.
- 디버그 입력 `bDebugAttack`, `bDebugStrongAttack`을 제거했다. 공격 연출은 태그 규칙으로만 확인한다. `DebugState`는 `ETerWingPoseTarget`.
- `ATerWingActor`의 `RequestPoseState`·`OnPoseStateEntered/Exited`·`EvaluatePoseState`가 `ETerWingPoseTarget`을 쓴다. `bAttacking`·`bStrongAttack` 대신 `ActiveRule`·`ActiveRuleLabel`(11장에서 `ActiveRuleTitle`)과 규칙 플래그를 노출한다.
- 접힘 고정 그룹이 활성이면 몸 클립을 Idle로 끝내고 새로 시작하지 않는다.

### 확인 항목

1. DA 미지정 상태에서 이동·질주·공중·대시·약공·강공·차지(완료·해제)가 이전과 같은지.
2. `Attack.Strong`, `Charge.Complete` 태그가 각 상태 동안만 붙고 끝나면 떨어지는지(디버그 Full 모드 Tags 줄).
3. 가드·피격 등 접힘 고정 그룹에서 즉시 접히고 차지 클립이 끝나는지.
4. 피격 태그(`Ter.Combat.State.Reacting`, `Staggered`)가 플레이어에게 실제로 붙는지.
5. PIE 중 DA 수치 변경이 바로 반영되는지.

## 10. Half(반쯤 편) 상태와 Fold/Half/Full 이름 (2026-12-01, 빌드·검증 대기)

- 기본 층 목표 이름을 `Fold`·`Half`·`Full`·`Sprint`로 바꿨다(이전 Folded·Hover). DA의 `HoverLoop`는 `FullLoop`, 새 `HalfLoop`를 추가했다. 애니메이션 에셋도 `A_Ellie_WingMuriel_Full`(이전 Hover)·`A_Ellie_WingMuriel_Half`(이전 Half_Loop)로 바꾼다.
- Fold → Half: Transform 클립을 Half 진입 지점까지 재생하고 Half 루프로 넘어간다. 진입 지점은 Half 루프 첫 자세와 가장 가까운 Transform 프레임을 자동으로 찾는다(현재 클립 기준 약 32프레임, 1.07초에서 자세 차이 0). DA `Half Entry Time`으로 직접 지정할 수 있다.
- Half → Fold: Transform 클립을 진입 지점에서 거꾸로 재생한다(`Half Close Time`).
- Half ↔ Full·Sprint: 두 루프를 `Half Full Blend Time` 동안 크로스페이드한다(전용 클립 없음).
- Half에서 차지하면 Transform 클립이 지금 자세(진입 지점)부터 이어서 재생된다.
- Half를 쓰는 플레이어 상태는 정하지 않았다. DA Rules에서 원하는 행의 Target을 `Half`로 지정한다.
- BaseState: Fold / Opening / Full / Sprint / HalfOpening / Half / HoldOpen / Closing. 디버그 Wing 모드에 Half 진행도와 Half↔Full 가중치, 진입 시각을 표시한다.

## 11. 규칙 판정: 정확 일치 + 요청 방식 (2026-12-01, 빌드·검증 대기)

- 규칙 태그는 **정확히 일치할 때만** 걸린다. 하위 태그는 포함하지 않는다.
- 플레이어에게 어떤 태그의 하위 태그가 함께 붙어 있으면 그 상위 태그는 없는 것으로 본다. 강공 중에는 콤보가 `Attack`과 `Attack.Strong`을 둘 다 붙이지만, 날개는 `Attack.Strong`만 보고 강공 규칙만 건다. 콤보·어빌리티 쪽 태그는 바꾸지 않았다.
- 여러 규칙이 함께 걸리면 `항상 우선` 규칙, 그다음 가장 최근에 걸리기 시작한 규칙을 따른다. 같은 판정에서 동시에 걸리면 배열 앞쪽 규칙이 이긴다. 그 외에는 배열 순서를 쓰지 않는다.
- 걸린 규칙이 없으면 DA의 `Default`(기본 Fold)를 따른다.
- 규칙 이름(Label)을 없애고 목록 제목을 `태그 → 목표`로 자동 표시한다(태그가 여러 개면 `Guard 외 9 → Fold`). 규칙 옵션은 한국어 이름(항상 우선·즉시 접힘·빠른 펼침·몸 클립 차단·펼칠 때 Fire)으로 표시한다.
- 기본 규칙의 접힘 고정 그룹은 `항상 우선`을 켠다(이전에는 배열 맨 위라서 이겼다).
- 하위 태그가 붙고 떨어지는 것도 감지하도록 관찰 태그 이벤트를 `AnyCountChange`로 바꿨다.
- 디버그 Wing 모드 `Rule` 줄은 적용 중인 규칙 제목(없으면 `Default`)을 표시한다. Actor 속성 `ActiveRuleLabel`은 `ActiveRuleTitle`로 바꿨다.

## 12. AnimBP 상태 머신으로 전환 1단계 (2026-12-02, 빌드·검증 대기)

- 방향: 기본 자세는 `ABP_Ellie_WingMuriel`의 상태 머신(루프 + 전환)이, 1회성 동작은 몽타주(Slot)가 맡는다. 태그 → 목표 판정은 날개 Actor의 Rules가 그대로 한다.
- 상태 머신 `New State Machine`: Fold·Half·Full·Sprint 루프, Opening(Unfold 정방향, 끝나면 Full), Closing(Unfold 역재생, 끝나면 Fold). 전환 조건은 부모 C++ 속성 `PoseTarget` 비교.
- 전환 조건은 에디터 전용 `ATerWingActor::SetWingTransitionCondition`(AnimBP, 상태 머신, From, To, 값 목록)으로 채웠다. 값이 여러 개면 OR.
- 뮤리엘 ABP `Muriel > Use Anim Graph`를 켜면 프록시가 AnimGraph 결과를 날개 자세로 쓰고, 끄면 기존 C++ 합성 자세를 쓴다. 흔들림(IK)은 둘 다 적용한다.
- 1단계 한계: 켠 상태에서는 몸 클립(Transform·Return·Dash)이 보이지 않는다. VFX·검 페이드 시점은 아직 C++ 열림 정도(MurielOpenness)를 따르므로 그래프 전환과 조금 어긋날 수 있다. 2단계에서 몽타주 경로와 함께 정리한다.
- (12-02 후속) 전환 조건은 ABP 블루프린트 변수 `WingPose`(ETerWingPoseTarget)를 본다. Event Graph의 `Blueprint Update Animation`에서 `Get Owning Actor → Cast To TerWingActor → PoseState`를 `WingPose`에 넣고, 캐스트가 실패하면(Persona 미리보기) 값을 그대로 둔다. 미리보기에서는 Anim Preview Editor에서 `WingPose`를 바꿔 전환을 확인한다. 도우미는 `SetWingTransitionCondition(..., Variable, Values)`로 비교할 변수 이름을 받는다.

## 13. 규칙 몽타주 → 루프 (2026-12-02, 빌드·검증 대기)

- 자세는 항상 ABP AnimGraph가 만든다(`Use Anim Graph` 옵션 제거). 뮤리엘 C++의 자세 합성(클립 표, `ComposeMuriel`, 몸 클립 재생)을 없앴다. C++ 기본 층 상태(`BaseState`·열림 정도)는 VFX·검 페이드 시점에만 남는다.
- Rules 행에 `Montage`(1회 재생, 반복 없음)를 추가했다. 규칙이 새로 적용되면 그 몽타주를 Slot DefaultSlot에서 재생하고, 아래에서는 규칙의 Target 루프가 돈다. 몽타주가 끝나면 그 루프로 블렌드 아웃된다.
  - 몽타주 재생 중 다른 규칙이 적용되면, 새 규칙에 몽타주가 있을 때만 교체한다. 없으면 몽타주를 시작한 규칙의 태그가 플레이어에게 남아 있는 동안 계속 재생한다(하위 태그 포함: Charge.Complete가 붙어도 Charge 몽타주는 이어짐).
  - 그 태그가 모두 떨어지거나 몽타주 차단 규칙이 적용되면 몽타주의 Blend Out으로 멈추고, 이미 바뀌어 있는 아래 루프로 섞인다.
  - 몽타주는 반복 구간을 두지 않는다(사용자 결정). 차지는 Charge 몽타주 1회 뒤 Half 루프를 유지한다.
- `몸 클립 차단`은 `몽타주 차단`이 됐다(C++ 이름 `bBlockBodyClips` 유지). 적용 중이면 몽타주를 멈춘다.
- Body Triggers·Body Clips 제거. 임시로 규칙마다 `VFX 몸 동작`을 두어 기존 VFX를 유지한다: 그 규칙이 적용되는 동안의 몸 동작(Transform = 차지, Dash = 대시). Transform 규칙이 끝나는 갱신 한 번은 Return이라 Fire가 나온다. 충전 완료는 `Charge Complete Tag`로만 판단한다(차지 완료 규칙도 VFX 몸 동작 Transform이어야 Charged로 이어짐).
- `빠른 펼침`(규칙 옵션·FastOpenTime) 제거. 루프 클립·Unfold·Half 진입·Advanced 블렌드 항목 제거. `Open Time` 기본 0.633초, `Half Open Time` 기본 1.07초(C++ 시점 계산용).
- `펼칠 때 Fire`는 VFX 작업 때 다른 형태로 바뀔 예정이다.
- 디버그 Wing 모드 `Montage` 줄: 규칙이 재생 중인 몽타주와 충전 완료.

## 14. 태그 기반 날개 VFX (2026-12-02, 빌드·검증 대기)

- VFX 이름은 게임플레이 태그 `Ter.BodyParts.Wing.VFX.*`(C++ 네이티브: Charge.Up / Charge.Loop / Charge.Done / Fire / Dash / Trail). DA `Vfx` 표에서 태그마다 붙일 곳별 효과(맵: 전체 / 큰 블레이드 / 작은 블레이드, 키 중복 불가)를 연결한다. 블레이드 위치 하나에는 효과 하나: 그 크기의 효과가 있으면 그것, 없으면 전체 효과.
- 효과의 시간은 태그 안으로 한정한다(사용자 결정).
  - 규칙의 `Vfx` 칸: 그 규칙의 태그가 **정확히**(가장 하위 태그로) 있는 동안 켜 두고, 떨어지거나 더 하위 태그가 붙으면 끈다(Deactivate). 그래서 Charge → Charge.Complete로 넘어가면 Charge 행의 효과가 꺼지고 Complete 행의 효과가 켜진다. 활성 규칙(목표를 정하는 규칙)이 아니어도 태그가 있으면 켜진다.
  - 노티파이 `Ter Wing VFX`(VFX 태그 선택, 트랙에 `Wing VFX: Fire`로 표시): 몽타주 안에서 쓰면 그 몽타주가 끝나거나 끊길 때 끈다. 몽타주가 아닌 클립에서는 1회성 효과만 쓴다.
  - 몽타주 차단 규칙이 적용되면 모든 규칙 VFX를 끄고 노티파이 VFX도 새로 만들지 않는다.
  - 열림 정도 조건(VfxMinOpenness)과 접힐 때 전부 끄기는 없앴다.
- 차지 해제 시 Fire는 내지 않는다(종료 몽타주는 만들었다가 빼기로 함, 사용자 2026-12-02).
- VFX 처리는 뮤리엘 AnimInstance에서 날개 액터로 옮겼다. `VFX 몸 동작`, `펼칠 때 Fire`, 충전 단계(ChargePhase·Charge Complete Tag·CompleteCharge), 몸 상태(BodyState·RequestBodyState·OnBodyState*·OnChargePhaseChanged), VFX 개별 칸 9개와 VfxMinOpenness를 없앴다(블루프린트 사용처 없음 확인).
- 디버그 Wing 모드 `Montage` 줄에 살아 있는 VFX 수를 표시한다.

- (12-02 후속) 콤보가 지금 공격의 태그(`Ter.Item.Equipment.*`, 예: `GreatSword.Burst1`)를 공격 상태인 동안 세부 태그로 플레이어에게 붙인다(`UTerComboComponent::SetCurrentAttackTag`, 공격 어빌리티의 `SetActiveAttack`에서 설정). 그래서 Rules에 공격 태그를 넣어 공격별로 날개를 다르게 할 수 있다.
- (12-02 후속) `항상 우선` 체크를 `Priority`(정수, 기본 0)로 바꿨다. 판정: Priority 큰 규칙 → 같으면 가장 최근에 걸린 규칙 → 같은 순간이면 배열 앞쪽. 기존에 항상 우선이던 규칙은 불러올 때 Priority 50으로 옮긴다(`bAlwaysWin_DEPRECATED`). 행 제목에 0이 아닌 Priority를 `[N]`으로 표시한다.
- (12-02 후속) 버스트 추가타 동안에는 `<공격 태그>.FollowUp`도 붙는다(그 태그가 정의된 경우만, 지금은 `GreatSword.Burst2.FollowUp`). 가장 하위 태그 판정 때문에 추가타 동안 `Burst2` 규칙은 꺼지고(VFX도 꺼짐, 몽타주는 이어짐) `Burst2.FollowUp` 규칙이 이긴다. 그래서 추가타가 있는 버스트는 FollowUp 규칙도 함께 둔다. 추가타가 여러 번 이어져도 같은 태그라 다시 반응하지 않는다(필요하면 단계 번호 태그를 추가).
- (12-02 후속) `Ter Wing VFX` 노티파이 미리보기: Persona처럼 날개 액터가 없는 에디터 미리보기에서는 DA `Preview Wing Actor`(날개 BP)의 Fx Point(붙은 뼈·오프셋·큰/작은)를 읽어 미리보기 메시에 직접 효과를 만들고, 애니메이션이 끝나는 시점에 끈다. DA는 미리보기 메시의 뮤리엘 ABP에서, 없으면 Preview Wing Actor가 지정된 첫 TerWingMotionData에서 찾는다.
- (12-02 후속) VFX 태그를 `Loop.*`(꺼 줄 때까지 유지)과 `Once.*`(한 번, 끊지 않음)로 나누고 이름을 모양 기준으로 바꿨다: Once.Flare(기존 Charge.Up), Loop.Absorb(Charge.Loop), Loop.Glow(Charge.Done), Once.Burst(Fire), Loop.Aura(Dash), Loop.Trail(Trail). C++에는 상위 태그(VFX, VFX.Loop, VFX.Once)만 두고 하위 태그와 기존 이름 리다이렉트는 DefaultGameplayTags.ini에 둔다.
  - 규칙 VFX: Loop은 규칙 태그가 정확히 있는 동안 유지, Once는 걸릴 때 한 번(규칙이 끝나도 끊지 않음). 몽타주 차단 규칙은 Loop만 끈다.
  - 노티파이 `Ter Wing VFX` 하나로 Loop·Once를 모두 쓴다. Once는 한 번(끊지 않음). Loop는 노티파이 때의 적용 규칙(상태) 태그가 떨어지면 끄고, `몽타주 끝나면 끄기`(기본 켬)면 몽타주가 블렌드 아웃·끊길 때도 끈다(적용 규칙이 없으면 항상 몽타주와 함께). 몽타주 차단 규칙이면 끈다. Persona 미리보기의 Loop는 애니메이션 끝에서 끈다. (구간 노티파이는 만들었다가 뺐다.)
- (12-02 후속) 붙일 곳 이름을 위치 기준으로 바꿨다: `큰 블레이드` → `위쪽 블레이드`, `작은 블레이드` → `아래쪽 블레이드`(표시 이름만, 저장값·C++ 이름 LargeBlades/SmallBlades·bLargeBlade 유지). 뮤리엘 날개 BP는 위쪽 = A 2곳, 아래쪽 = B·C·D 6곳(펼친 자세에서 위에서부터 A→B→C→D).
- (12-02 후속) 규칙의 `즉시 접힘` 옵션과 DA `Close Delay`(C++ 접힘 대기·HoldOpen 상태)를 없앴다. 상태 머신이 원래 대기 없이 바로 접어서 자세에는 영향이 없었고, 검 페이드 시점만 늦추고 있었다. 이제 C++ 열림 정도도 목표를 바로 따른다.
- (12-02 후속) `Ter.BodyParts.Wing.VFX.Off`(C++ 태그) 추가. `Ter Wing VFX` 노티파이(또는 `PlayVfx`)에 이 태그를 쓰면 날개 Fx Point에 붙은 효과를 Loop·Once, 이미 꺼져 사그라드는 중인 것까지 모두 파티클째 바로 없앤다(DeactivateImmediate. 다른 끄기는 Deactivate라 파티클이 수명만큼 남음. 태그가 먼저 떨어져 꺼진 효과는 추적 목록에서 빠지므로 목록이 아니라 액터의 나이아가라 컴포넌트를 훑는다. 출력 로그에 "VFX.Off cleared N"). 몽타주가 아닌 상태 머신 클립(예: 접힘 DoFold)에도 달 수 있어 접히는 타이밍에 맞춰 끈다. 규칙 Loop는 그 태그가 떨어졌다가 다시 붙어야 다시 켜진다. Vfx 표 행은 필요 없다. Once 효과도 이 때문에 추적한다(디버그 VFX 수에 포함). Persona 미리보기에서는 미리보기 메시에 붙은 나이아가라를 모두 끈다.
- (12-02 후속, 시험용) 상태별 규칙 유지 시간: DA `Half Hold Time`(기본 0.25), `Full Hold Time`(기본 0.4). Fold·Sprint는 0. 이기던 규칙의 태그가 떨어지면 그 규칙을 목표의 유지 시간만큼 남겨 둔다. 남은 규칙은 새 승자의 Priority가 같거나 낮고, 새 목표의 유지 시간이 더 짧을 때(접는 방향)만 이긴다. 펼치는 방향과 Priority가 더 높은 규칙은 바로 넘어간다. 유지 중에는 그 규칙의 몽타주·Loop VFX·노티파이 Loop가 이어지고, 디버그 Rule 줄에 `(유지)`가 붙는다. 시간이 끝나면 다시 판정한다(`ATerWingActor::HeldRule`·`HeldUntil`). 제거할 수 있음.
- (12-02 후속) DA `Timing` 값 6개(Open/Close/State Blend/Half Open/Half Close/Half Full Blend Time)와 뮤리엘 AnimInstance의 C++ 열림 추정(BaseState·MurielOpenness·HalfProgress·HalfFullWeight·SprintWeight, 디버그 열림 고정, `ETerWingBaseState`)을 없앴다. 자세에는 쓰이지 않고 검 페이드 시점과 디버그 표시에만 쓰이던 값이다. 이제 검 페이드는 ABP 상태 머신(`Wing State Machine`)의 지금 상태(`WingState`)를 읽어, 목표가 펼침이거나 상태가 `Fold`가 아니거나 몽타주가 재생되는 동안 숨긴다. 디버그 Anim 줄은 상태 이름을 보여 준다.
