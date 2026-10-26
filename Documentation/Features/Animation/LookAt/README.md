# GASP 주목 대상 시선 처리

## 목적과 현재 상태

플레이어가 주목 볼륨에 들어오면 해당 객체를 시선 후보로 등록한다. 거리·각도 조건을 만족하는 후보 중 하나를 선택하고, GASP의 기존 Aim Offset에 사용할 Yaw·Pitch를 C++에서 계산한다.

목만 약간 돌려 대상을 바라보는 것이 목표다. 별도 Look At 노드나 새로운 Aim Offset 애셋을 추가하는 방식은 사용하지 않는다.

현재 상태:

- C++의 후보 수집, 선택, Root 기준 각도 계산을 구현했다.
- 사용자가 제공한 Blueprint 텍스트에서 `Get_AOValue`와 `Enable_AO`의 수정 연결을 확인했다.
- 마지막으로 확인한 EventGraph에는 `UpdateTarget` 호출이 없어서 추가하도록 안내했다. 그 이후의 실제 연결은 확인하지 못했다.
- 사용자는 아직 작동하지 않는다고 보고했다. 실행 시 대상이 등록되는지, 어느 조건에서 탈락하는지, AO가 실제 포즈에 적용되는지는 확인되지 않았다.
- 빌드, Unreal Build Tool, Live Coding, PIE 검증은 실행하지 않았다.

## 관련 파일

| 파일 | 역할 |
| --- | --- |
| `Source/TerGame/Player/Component/TerLookAtComponent.h/.cpp` | 플레이어의 후보 관리, 대상 선택, 각도 계산 |
| `Source/TerGame/Player/Component/TerLookAtSourceComponent.h/.cpp` | 객체에 부착하는 구형 주목 볼륨 |
| `Source/TerGame/Character/TerCharacter.h/.cpp` | 시선 컴포넌트 기본 생성과 Getter |
| `/Game/GASP/Blueprints/SandboxCharacter_CMC_ABP` | 사용자가 연결 중인 GASP AnimBP |

`ATerCharacter` 생성자에서 `LookAtComponent`를 생성한다. 플레이어 Blueprint에 같은 컴포넌트를 별도로 추가할 필요는 없다.

## 1. 주목 객체 설정

주목시킬 Actor의 Blueprint에 `TerLookAtSourceComponent`를 추가한다. 선택되는 대상 Actor는 이 컴포넌트의 소유 Actor다.

| 설정 | 기본값 | 의미 |
| --- | --- | --- |
| Sphere Radius | 500cm | 플레이어 진입 감지 영역 |
| Priority | 0 | 숫자가 클수록 우선 |
| Target Offset | (0, 0, 0) | 컴포넌트 로컬 공간의 주목 지점 |

`Target Offset`은 얼굴이나 물체의 중심처럼 실제 바라볼 지점에 맞춘다. 볼륨 중심이 바닥에 있고 Offset이 0이면 상하 각도 제한으로 탈락할 수 있다. 월드 주목 위치는 컴포넌트 Transform에 Offset을 적용한 값이며, 컴포넌트 스케일의 영향도 받는다.

주목 볼륨은 기존 `Player` 오브젝트 채널만 Overlap한다. 코드는 `ATerCharacter`의 CapsuleComponent와 발생한 이벤트만 처리한다. 볼륨과 플레이어 캡슐 모두 Generate Overlap Events가 활성화되어 있어야 한다.

## 2. 플레이어 선택 조건

플레이어 `LookAtComponent`에서 다음 값을 설정한다.

| 설정 | 기본값 | 의미 |
| --- | --- | --- |
| Max Distance | 1000cm | 눈높이부터 주목 지점까지 최대 거리 |
| Max Yaw | 45도 | Root 기준 좌우 허용 각도 |
| Max Pitch | 30도 | Root 기준 상하 허용 각도 |

선택 규칙:

1. 볼륨 진입 시 후보를 등록하고 이탈 시 해당 볼륨의 후보를 해제한다. 시작 시 이미 겹친 볼륨도 수집한다.
2. 제거된 객체·컴포넌트와 더 이상 캡슐에 겹치지 않는 후보를 정리한다.
3. 거리, 절대 Yaw, 절대 Pitch가 각각 최대값 이내인 후보를 검사한다.
4. 높은 Priority를 우선하고, Priority가 같으면 가까운 주목 지점을 선택한다.
5. Priority와 거리가 모두 같으면 현재 후보를 유지한다.
6. 거리·각도를 초과한 후보도 볼륨 안에 있으면 목록에는 남는다. 다시 조건 안에 들어오면 재선택할 수 있다.

시선 방향은 플레이어의 `GetPawnViewLocation()`에서 주목 지점으로 계산한다. 기준 회전은 AnimBP에서 전달한 GASP의 월드 공간 `RootTransform.Rotation`이다.

```text
TargetRotation = (주목 위치 - 플레이어 눈높이).Rotation()
RelativeRotation = Normalize(TargetRotation - RootRotation)
AimOffset.X = RelativeRotation.Yaw
AimOffset.Y = RelativeRotation.Pitch
```

RotationMode를 강제로 바꾸거나, 카메라를 회전시키지는 않는다. 가려짐 검사, 거리 가중 점수, 대상 전환 히스테리시스는 구현하지 않았다.

## 3. AnimBP 변수

이 연결에 필요한 변수는 다음 세 개다. 별도 `LookAtRotation`, `LookAtLocation`, Float Alpha 변수는 필요 없다.

| 변수 | 타입 | 초기값 |
| --- | --- | --- |
| LookAtComponent | TerLookAtComponent Object Reference | None |
| bLookAtActive | Boolean | False |
| LookAtAimOffset | Vector2D | (0, 0) |

기존 캐릭터 초기화 흐름에서 `ATerCharacter.GetLookAtComponent()` 결과를 `LookAtComponent`에 저장한다. 이미 플레이어 참조로 Getter를 호출하고 있다면 그 결과를 사용할 수도 있다.

## 4. EventGraph 연결

컴포넌트는 자체 Tick으로 대상을 선택하지 않는다. 매 프레임 `UpdateTarget`을 호출해야 한다. Getter만 호출하면 대상 선택과 각도 계산은 실행되지 않는다.

일반 `Event Blueprint Update Animation`의 실행 흐름에서 다음 순서로 처리한다.

```text
유효한 LookAtComponent 확인
→ Update Target
→ Set bLookAtActive
→ Set LookAtAimOffset
```

| 노드 | 입력 또는 저장할 값 |
| --- | --- |
| Update Target의 Target | LookAtComponent |
| Update Target의 Root Rotation | RootTransform → Break Transform → Rotation |
| Set bLookAtActive | LookAtComponent → Is Look At Active |
| Set LookAtAimOffset | LookAtComponent → Get Look At Aim Offset |

컴포넌트 참조가 유효하지 않거나 캐릭터 Cast가 실패하면 `bLookAtActive`를 False로 만든다.

이 호출들은 게임 스레드의 일반 EventGraph에서 실행한다. Thread Safe 함수에서는 저장된 AnimBP 변수만 읽는다.

`RootTransform`이 준비된 뒤 호출해야 한다. 현재 제공된 EventGraph만으로는 RootTransform이 실제 어느 함수·스레드에서 갱신되는지 확인되지 않았다. `UseThreadSafeUpdateAnimation` 경로를 사용하는 경우 일반 EventGraph에서 읽는 RootTransform의 갱신 시점을 추가로 확인해야 한다.

## 5. Get_AOValue 연결

사용자가 마지막으로 제공한 연결은 Branch로 주목 경로와 기존 카메라 경로를 나눈 형태다. 이 구조를 유지한다.

```text
Get_AOValue
→ Branch(bLookAtActive)
  True  → 주목 각도 → Disable_AO 커브 처리 → Return
  False → 카메라 각도 → Disable_AO 커브 처리 → Return
```

True 경로:

| 입력 | 연결 |
| --- | --- |
| Lerp(Vector)의 A_X | LookAtAimOffset.X |
| Lerp(Vector)의 A_Y | LookAtAimOffset.Y |
| Lerp(Vector)의 A_Z | 0 |
| Lerp(Vector)의 B | (0, 0, 0) |
| Lerp(Vector)의 Alpha | Get Curve Value("Disable_AO") |
| Return의 X·Y | Lerp 결과의 X·Y |

False 경로는 기존 계산을 유지한다. `CharacterProperties.AimingRotation`과 `RootTransform.Rotation`의 정규화된 차이를 구해 Yaw를 X, Pitch를 Y로 사용하고 동일한 커브 처리를 적용한다.

`LookAtAimOffset`은 C++에서 Root 회전을 이미 뺀 상대 각도다. True 경로에서 다시 Root 회전을 빼거나 `Find Look At Rotation`을 호출하지 않는다.

`Disable_AO`가 0이면 각도가 유지되고, 1이면 반환 각도가 0이 된다. True 경로에서도 이 처리를 통과해야 한다.

## 6. Enable_AO 연결

기존 마지막 AND 노드의 입력 세 개를 기준으로 연결한다.

| AND 입력 | 연결 |
| --- | --- |
| A | 기존 각도 조건 OR bLookAtActive |
| B | 기존 RotationMode 조건 OR bLookAtActive |
| C | 기존 DefaultSlot Montage Local Weight < 0.5 |

```text
각도 조건 ───── OR ──→ AND의 A
bLookAtActive ─┘

RotationMode 조건 ─ OR ──→ AND의 B
bLookAtActive ─────┘

DefaultSlot Weight < 0.5 ──→ AND의 C

AND 출력 → Return Value
```

사용자가 제공한 텍스트에서 이 연결을 확인했다. 주목 중에는 각도·RotationMode 조건을 통과하지만 몽타주 제한은 유지된다. 대상이 없으면 기존 조건을 따른다.

## 7. AnimGraph 연결

기존 GASP 경로를 유지한다.

```text
BS_Neutral_AO_Stand
→ Blend Poses by Bool
→ Dead Blending
→ Apply Mesh Space Additive
```

- BlendSpace의 X·Y는 기존처럼 `Get_AOValue` 결과에 연결한다.
- Blend Poses by Bool의 Active Value는 기존처럼 `Enable_AO`에 연결한다.
- True Pose는 기존 AO BlendSpace, False Pose는 기존 Identity Pose를 유지한다.
- 별도 Look At 노드와 추가 Local/Component Space 변환은 이 방식에 필요 없다.
- 기존 Dead Blending과 AO 전환 설정을 유지한다.

목·머리에만 영향을 주는지는 아직 확인하지 않았다. 기존 BlendSpace 포즈가 상체까지 움직이면 현재 연결도 그 영향을 따른다. `FastHead_Weight` Blend Profile이 있다는 사실만으로 적용 범위가 목·머리로 제한된다고 볼 수 없다.

`Get_AO_Yaw`는 `Get_AOValue`를 호출해 Idle 선택에 사용한다. 현재 변경으로 주목 방향이 Idle 선택에도 전달될 수 있으며, 이 영향은 아직 분리하거나 검증하지 않았다.

## 8. 결과 조회 API

`UpdateTarget` 이후 읽는다.

| 함수 | 반환값 |
| --- | --- |
| IsLookAtActive | 선택된 유효 대상 유무 |
| GetLookAtTarget | 선택된 볼륨의 소유 Actor. 없으면 null |
| GetLookAtAimOffset | Root 기준 상대 각도. X=Yaw, Y=Pitch, 도 단위 |
| GetLookAtLocation | 선택된 주목 지점의 월드 위치. 없으면 ZeroVector |
| GetLookAtRotation | 눈높이에서 대상을 향하는 월드 회전 |

Aim Offset과 월드 회전은 대상이 없어도 마지막 값을 유지하며 초기값은 0이다. 값이 남아 있다고 활성 상태인 것은 아니다. GASP 연결에는 `IsLookAtActive`와 `GetLookAtAimOffset`을 사용한다.

## 9. 작동하지 않을 때 확인 순서

PIE에서 실제 플레이어의 AnimBP 인스턴스를 Debug Filter로 선택한 뒤 확인한다.

1. `ATerCharacter` Cast가 성공하고 LookAtComponent가 유효한지 확인한다.
2. `UpdateTarget` 노드에 실행이 도달하는지 확인한다.
3. 대상 Actor에 TerLookAtSourceComponent가 있고 플레이어 캡슐과 Overlap하는지 확인한다.
4. Target Offset, Max Distance, Max Yaw, Max Pitch와 전달한 Root Rotation을 확인한다.
5. `bLookAtActive`가 True인지 확인한다. False이면 후보 등록 또는 선택 조건부터 조사한다.
6. True이면 LookAtAimOffset의 X·Y와 Get_AOValue의 반환값을 비교한다. 정면 대상은 각도가 0에 가까울 수 있다.
7. 각도가 있는데 반환값이 0이면 Disable_AO 커브를 확인한다.
8. `Enable_AO` 결과를 확인한다. False이면 DefaultSlot Weight 제한과 실제 변수 연결을 확인한다.
9. 함수 반환값과 활성 조건이 정상인데 포즈가 바뀌지 않으면 실제 메시의 AnimBP, BlendSpace 바인딩과 이후 포즈 덮어쓰기를 확인한다.

후속 검증 항목은 볼륨 진입·이탈, 볼륨 안에서 시작, 거리·각도 초과 후 복귀, 우선순위 중첩, 동일 우선순위의 거리 비교, 대상 제거, 몽타주 중 제한, Root Offset 상태에서의 방향 일치다.
