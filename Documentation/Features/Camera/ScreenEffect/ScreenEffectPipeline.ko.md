# 화면 연출 파이프라인 (ScreenEffect)

- 기준일: 2026-11-02
- 기준 상태: `refac/camera-system` 브랜치, R7(옛 화면 연출 경로 삭제) 적용·리뷰 완료 시점
- 옛 `UTerCameraEffectSet`, `TerCameraModifier_Effects`, `TerAnimNotify_CameraDistortion`은 삭제됐다.

플레이어 카메라의 일시적인 화면 연출은 모두 이 파이프라인으로 재생한다. 대상은 FOV 변화, 줌, 카메라 흔들림, 카메라 위치·방향 보정, 포스트 프로세스, 화면 머티리얼이다.

연출 수치는 코드에 두지 않는다. 연출을 재생하는 코드나 에셋은 **상황 태그 하나만 넘기고**, 수치는 그 태그를 소유한 라이브러리 에셋에서 관리한다.

카메라 모드 전환(락온, 조준, 사망 카메라 등)은 이 파이프라인이 아니라 카메라 요청 시스템이 담당한다. 연출을 만들기 전에 "카메라 모드가 바뀌는가, 지금 모드 위에 잠깐 덧씌우는가"를 먼저 구분한다. 잠깐 덧씌우는 쪽이 이 문서의 대상이다.

## 1. 한눈에 보기

```mermaid
flowchart LR
    subgraph Callers["재생 요청"]
        Code["C++/BP<br/>PlayScreenEffect(Request)"]
        Notify["AnimNotify<br/>Ter Screen Effect"]
        Radius["PlayScreenEffectInRadius<br/>(위치 + 반경)"]
        Hit["PlayHitScreenEffect<br/>(공격 단계 → 엔트리)"]
        Attack["PlayAttackScreenEffect<br/>(내 공격 단계 → 엔트리)"]
    end

    subgraph Data["데이터 (에셋)"]
        Settings["UTerCameraSettings<br/>ScreenEffectLibrary"]
        Library["DA_ScreenEffect_Library<br/>태그 → 엔트리"]
        Entry["엔트리<br/>Elements[]"]
    end

    subgraph Runtime["카메라 런타임 (로컬 플레이어)"]
        PCM["ATerPlayerCameraManager<br/>대상·시네마틱 판정"]
        Mod["UTerCameraModifier_ScreenEffect<br/>재생 목록·시간·합성"]
        Generic["범용 요소<br/>Apply()"]
        Channel["전용 채널<br/>Start/Update/Stop/Submit"]
    end

    Code --> PCM
    Notify --> Code
    Notify --> Radius
    Radius --> PCM
    Hit --> PCM
    Attack --> PCM
    Settings --> Library --> Entry
    PCM -->|엔트리 조회| Library
    PCM --> Mod
    Mod --> Generic
    Mod --> Channel
    Generic --> POV["카메라 POV / PP 블렌드"]
    Channel --> POV
```

| 계층 | 하는 일 | 위치 |
|---|---|---|
| 상황 태그 | 연출이 필요한 상황의 이름이다(`Ter.ScreenEffect.*`). 코드가 고르는 값은 이것뿐이다. | `Source/TerGame/Camera/TerCameraTags.h/.cpp` |
| 라이브러리 | 소유 태그 루트와 태그 → 엔트리 맵. 플레이어·보스 등 작업 단위로 여러 에셋을 둔다. | Project Settings `Game > Ter Camera > Screen Effects > Screen Effect Libraries` 목록 |
| 엔트리 | 한 상황에서 동시에 재생할 요소 목록이다. 시네마틱 중 허용 여부도 엔트리에서 정한다. | `FTerScreenEffectEntry` (`Camera/ScreenEffect/TerScreenEffect.h`) |
| 요소 | 연출 한 가지(FOV, Shake, PP 머티리얼 등)와 그 시간 설정이다. | `UTerScreenEffectElement` 하위 클래스 |
| 카메라 매니저 | 요청 대상이 내 Pawn인지, 시네마틱 중인지 확인한 뒤 런타임에 넘긴다. | `Camera/TerPlayerCameraManager.cpp` |
| 런타임 | 재생 목록과 시간을 관리하고, 매 카메라 갱신마다 요소를 적용한다. 별도 Tick은 없다. | `UTerCameraModifier_ScreenEffect` (`Camera/ScreenEffect/TerScreenEffectRuntime.*`) |
| 전용 채널 | 화면에 하나만 있어야 하는 자원(대시 화면 타원, 월드 스캔 마스크 등)을 독점 관리한다. | `UTerScreenEffectChannel` 하위 클래스 |

## 2. 데이터 구조

### 2-1. 라이브러리와 엔트리

- `UTerCameraSettings::ScreenEffectLibraries`: Experience에서 함께 비동기 preload할 라이브러리 목록이다. 기존 단일 `ScreenEffectLibrary` 설정은 초기화 때 목록이 비어 있으면 목록으로 받아들인다. Project Settings를 저장하면 새 목록 형식으로 저장한다.
- 라이브러리의 `OwnedTagRoot`: 이 에셋이 소유하는 태그 범위다. 예: `Ter.ScreenEffect.Player`, `Ter.ScreenEffect.Boss`. 여러 영역을 의도적으로 한 에셋에 담을 때는 공통 상위 루트도 지정할 수 있다.
- `Entries`: `OwnedTagRoot`의 **하위** 태그 → 엔트리. 루트 자체를 엔트리로 쓰거나 루트 밖 태그를 넣으면 오류다. 여러 라이브러리에 동일한 엔트리 태그를 등록할 수 없다. 루트 범위가 겹치더라도 정확한 엔트리 태그는 하나의 에셋만 소유해야 한다.
- `EntryReference`: 목록에 등록한 다른 라이브러리의 엔트리도 태그로 참조할 수 있다. 누락 참조와 라이브러리를 넘는 순환은 통합 검증 오류다.
- `UTerCameraSettings::MinimumFOV`·`MaximumFOV`: 모든 라이브러리에 공통인 FOV 클램프 범위다. 기존 라이브러리의 `Migration > Legacy Minimum/Maximum FOV (unused)`는 이전값 확인용 읽기 전용 필드이며 런타임에는 사용하지 않는다. 기존 수치를 Project Settings로 옮긴다.
- 로컬 카메라 매니저가 preload 완료 후 `FTerScreenEffectLibrarySet` 인덱스를 소유한다. 재생 요청·피격/공격 폴백·참조 확장·재생 중 엔트리 재조회는 같은 인덱스를 사용한다. 엔트리 주소는 캐시하지 않는다. 공격 매핑은 기존 피격 매핑과 분리된 고정 단계 표를 쓰며, Build 때 등록된 반응 단계별 최종 태그를 계산한다. 적중 시에는 map만 조회한다.
- Experience를 쓰는 맵에서만 재생된다. Experience가 없는 월드에서 상주한 라이브러리로 대신 준비하는 경로는 없다.
- PIE 중 목록·루트·태그·참조 연결 등 구조를 바꾸면 **PIE를 재시작**한다. 인덱스는 자동 재구축하지 않는다. 기존 요소 수치 편집은 재조회 경로를 유지하지만 새로운 머티리얼·커브의 preload·워밍업 보장을 위해 재시작하는 것이 안전하다. Experience 로드 시작·종료와 카메라 EndPlay는 이전 재생·인덱스를 정리한다.
- 엔트리
  - `bEnabled`: 기본값 true. 끄면 이 태그의 다음 요청을 거절하고 핸들 Id 0을 돌려준다. 피격/공격 매핑에서 꺼진 엔트리는 명시적 무음이며 다른 단계로 폴백하지 않는다. 참조된 엔트리가 꺼져 있으면 해당 참조만 빠지고 부모의 다른 요소는 재생된다.
  - `Elements`: 인라인 요소 배열이다. 요소는 동시에 시작하며, 각자의 `StartDelay`로 시작을 늦춘다.
  - `bAllowDuringCinematic`: 기본값은 false다. 시네마틱 중에는 false인 엔트리 요청이 거부되고, 재생 중이던 것도 정리된다. 사망 화면처럼 시네마틱과 겹쳐도 보여야 하는 엔트리만 true로 둔다.

공격 데이터의 `UTerAttackMotionData::HitScreenEffectOverride`는 선택 항목 `FGameplayTag`다(`Ter.ScreenEffect` 범위). `DamageSettings` 밖에 있으며 기본값은 빈 태그다. 적중 시 Dispatch 파라미터 → `FTerCombatHitData`에 복사하고 NetSerialize에도 포함한다. 결과 콜백은 현재 공격 데이터를 다시 조회하지 않으므로 여러 히트 구간·다중 대상에서도 해당 적중의 태그를 사용한다. `CreateRuntimeCopy`의 기존 `DuplicateObject`가 이 필드를 복사하며, 실제 차지 타격 데이터인 `ChargeData->ChargeAttack`에서도 지정할 수 있다. `ChargeMotion`은 준비·유지 몽타주 데이터이므로 지정 대상이 아니다.

`UTerAttackMotionData::StartScreenEffectOverride`는 같은 범위의 선택 태그이며 기본값은 비어 있다. `PlayAttackMontage`가 몽타주 시작 성공과 활성 상태를 확인한 뒤 `NotifyAttackStarted` 직전에 한 번 요청한다. 일반·후속·차지 릴리스에 공통 적용되며 차지는 `ChargeAttack` 값을 사용한다. 준비·유지 차지 시작에는 호출하지 않는다. 적중 전이므로 피격 대상 초점은 없으며 Target·Instigator는 공격자다. 기본 시작 엔트리로의 폴백이나 적중 결과 추가는 없다. 기존 로컬 카메라·preload 규칙을 사용하고 히트 데이터/NetSerialize에는 추가하지 않는다. 기존 `DuplicateObject`와 시트 개별 필드 갱신도 이 필드를 보존한다.

### 2-2. 요소 공통 Timing

| 필드 | 의미 |
|---|---|
| `bEnabled` | 기본값 true. 끄면 다음 요청에서 이 요소를 제외한다. EntryReference 요소를 끄면 자식도 펼치지 않는다. 재생 중인 요소는 유지한다. |
| `StartDelay` | 재생 요청 후 시작까지 대기하는 시간 |
| `LengthMode` | `Fixed`: `FixedDuration` 동안 재생한다.<br>`Request`: 요청에 담긴 길이(`PlaybackDuration`)를 쓰고, 요청 길이가 없으면 `FixedDuration`으로 대신한다.<br>`Persistent`: `StopScreenEffect`가 올 때까지 계속한다. |
| `FixedDuration` | 고정 길이, 또는 Request 모드에서 요청 길이가 없을 때 쓰는 길이(양수) |
| `StartDuration`, `StartCurve`, `LoopPeriod` | Persistent 전용. 시작 구간의 길이·커브, 본체 반복 주기 |
| `StopBlendTime` | 중간에 정지할 때 사라지는 데 걸리는 시간. 0이면 즉시 사라진다. |
| `Clock` | `GameTime`: 슬로 모션의 영향을 받는다.<br>`RealTime`: 슬로 모션 중에도 실제 시간으로 진행한다. |
| `StrengthMultiplier` | 출력 세기 배율 |
| `bApplyRadiusAttenuation` | 반경 재생일 때 거리에 따라 세기를 줄일지 여부 |

엔트리·요소 실행 여부는 요청을 펼칠 때만 판정한다. 실제 출력 요소가 하나도 남지 않으면 요청을 거절한다. PIE 중 플래그를 바꾸면 다음 요청부터 반영하며 이미 재생 중인 연출은 정지시키지 않는다. 꺼진 엔트리·요소도 Data Validation은 그대로 수행한다. 실행 여부는 에셋에서만 바꾸며 코드 토글 API는 없다.

**커브와 길이**
- 길이는 항상 위 필드로 정한다. 커브 길이에서 재생 길이를 유도하지 않는다.
- 커브는 첫 키부터 끝 키까지를 요소 길이에 맞춰 늘려 샘플한다. 그래서 커브의 시간축 범위는 자유롭게 잡아도 되고, 세로축 값만 의미가 있다.

### 2-3. 요소 종류

| 요소 | 용도 | 주요 필드 | 합성 규칙 |
|---|---|---|---|
| FOV | 시야각 변화 | `Curve`, `Strength` | FOV 요소 적용 결과를 Project Settings의 공통 범위로 클램프 |
| Zoom | 돌리 줌·회전 | `DistanceMode`, `DollyDistance` / `DollyRatio`·`MinimumFocusDistance`, `RotationTarget`, `FocusSource`, `bSkipRotationWhileLockedOn`, 두 커브, `MaxRotationAngle` | 순서대로 합성. 전진·후진 모두 기존 Camera 채널 sweep 적용 |
| Shake | 엔진 카메라 셰이크 | `ShakeClass`, `Scale` | 핸들마다 독립 인스턴스. 흔들림 파형과 길이는 Shake 클래스 설정을 따른다. |
| Offset | 카메라 위치 보정 | Additive: `Offset`<br>Absolute: `ArmLength`·피벗·좌우·상하 오프셋<br>공통: `Curve`, `BlendTime`, `CollisionSweepRadius` | 가장 최근에 시작한 하나만 적용. 새 Offset은 이전 값을 이어받아 `BlendTime`으로 섞는다. |
| Align | 카메라 방향 정렬 | `YawSource`, `YawOffset`, `Pitch`, `Curve`, `bBlockLookInput` | 가장 최근 하나만 적용. 정렬 중에는 시점 입력을 막을 수 있다. |
| PostProcess | PP 설정값 덧씌우기 | `Settings`(필요한 항목만 override 체크), `WeightCurve` | 오래된 재생부터 최신 순으로 가중 블렌드. 머티리얼(`WeightedBlendables`)은 넣지 않는다. |
| PostProcessMaterial | PP 머티리얼 | `Material`, `Parameters`(scalar 이름 + 값 커브), `WeightCurve`, 선택 `FocusParameterName`(vector), `FocusSource` | 머티리얼 에셋마다 MID 하나를 재사용하고, 마지막 활성 요소가 파라미터 값을 정한다. 초점 vector는 R=U, G=V, B=A=0 |
| EntryReference | 다른 엔트리 재사용 | `EntryTag` | 자식 엔트리를 그 자리에서 펼친다. 세기·정지는 부모를 따른다. 순환 참조는 Validation 오류다. |
| DashScreen (전용) | 대시 방향 타원 화면 | `Material`, 두 Ellipse, `Profile`(Blur·Chromatic), `bPerfect` | 대시 화면 채널이 독점한다. 길이는 Profile의 긴 Duration으로 정해진다. |
| DodgeWorldScan (전용) | 저스트 회피 월드 스캔 | `Settings`(Material, 반경, Expand/FadeOut, 커브, 색) | 월드 스캔 채널이 독점한다(스텐실 마스크 포함). 전체 길이에서 Expand·FadeOut을 뺀 나머지가 Hold다. Persistent는 쓸 수 없다. |

**카메라 모드 제한**
- 카메라 모드는 Offset·Align 요소를 받을지 스스로 정한다(`UTerCameraMode::AcceptedEffectTypes`, `Ter.Camera.EffectType.*`).
- 예를 들어 락온 모드는 Offset만 받고, 조준 모드는 둘 다 받지 않는다.
- 받지 않는 모드에서는 요소가 재생 중이어도 카메라에 적용되지 않는다.

**초점 Zoom·PP (R2)**

- Zoom·PP 머티리얼 요소는 각각 `FocusSource=BodyCenter`(기본) / `ImpactPoint`를 고른다. 공격의 BodyCenter는 피격 대상이 `ITerLockOnTarget`을 구현하면 `GetDefaultLockOnPivotLocation()`의 기본 락온 pivot을 쓴다. Walker·Boss는 기존 `LockOnSocketName` 소켓 또는 `캡슐 중심 + 캡슐 반높이 × LockOnHeightRatio`를 사용한다. 인터페이스 미구현 Character에만 기존 `ScreenEffectFocus` 소켓 → 캡슐 중심을 적용한다. ImpactPoint는 실제 타격 위치다. Zoom은 선택한 한 초점을 비율 거리와 Focus 회전에 함께 사용한다. 예: Zoom=BodyCenter, PP=ImpactPoint이면 카메라는 몸통을 바라보고 블러는 타격 부위를 강조한다.
- 두 좌표는 모두 요청 순간에 복사하며 피격 액터를 따라가지 않는다. 선택한 좌표가 없으면 다른 종류로 대체하지 않고 기존 초점 없음 규칙을 적용한다. 유효한 피격 대상의 기본 pivot 또는 Character fallback을 얻을 수 없으면 몸통 초점은 생략하고, HitResult가 있으면 ImpactPoint만 전달한다. 일반 효과의 BodyCenter는 호출자가 직접 넣은 기본 `FocusLocation`을 사용하며 액터를 자동 탐색하지 않는다.
- 기본 pivot 좌표 계산은 사망·락온 가능 여부와 독립이다. 기존 `TryGetLockOnLocation()`은 사망 가드를 유지한 채 같은 좌표 함수를 사용하므로, 사망한 적을 새로 락온할 수 있게 되지는 않는다. BodyCenter는 현재 선택된 추가 락온 부위가 아닌 기본 pivot이며, 처치 연출도 대상이 유효한 동안 같은 위치 계산을 사용한다.
- `DistanceMode=Absolute`와 `RotationTarget=Instigator`가 기존 기본값이다. `FocusRatio`는 현재 카메라–초점 거리 × `DollyRatio` × 돌리 커브 × 요소 가중치만큼 현재 시선 방향으로 이동한다. 초점이 없으면 비율 이동만 생략한다.
- 비율 모드의 전진량은 `현재 거리 - MinimumFocusDistance` 이하로 제한한다(최소 0). 최소 잔여 거리 기본값은 30cm이고 엔트리에서 조절한다. 커브가 1이고 충돌·거리 제한이 없으면 거리 300/600cm, 비율 0.2에서 각각 60/120cm 이동한다.
- `RotationTarget=Focus`는 이동 후 카메라에서 초점을 향한다. 초점이 없으면 회전만 생략한다. 두 회전 방식 모두 기존 `MaxRotationAngle` 제한을 유지한다.
- `Skip Rotation While Locked On`(`bSkipRotationWhileLockedOn`) 기본값은 켜짐이다. 요청 Target인 플레이어 Character가 락온 중이면 Instigator/Focus 회전만 생략한다. 돌리 이동·충돌·다른 요소와 PP는 유지하며 락온 시작/해제는 매 프레임 즉시 반영한다. 끄면 락온 중에도 기존 회전을 적용한다. 전체 상황에서 회전을 끄려면 `RotationWeightCurve`를 비우거나 `MaxRotationAngle=0`으로 설정한다. 판정은 카메라 모드 블렌드 가중치가 아닌 `UTerLockOnComponent::IsLockedOn()` 상태를 사용한다.
- 전진도 기존 `ECC_Camera` sphere sweep을 사용한다. Target·Instigator는 제외하고 다른 액터의 Camera 충돌 응답을 따른다. `CollisionSweepRadius=0`이면 기존 helper 규칙대로 sweep을 생략한다.
- `FocusParameterName=None`이면 초점과 무관한 기존 PP다. 이름이 있으면 초점 UV를 매 프레임 전달한다. 초점 없음·투영 실패·카메라 뒤·화면 밖이면 그 PP 요소는 해당 프레임에 제출하지 않는다(가중치 0). 같은 머티리얼의 이전 요소로 대체하지 않는다.
- UV는 현재 카메라의 constrained view rect 기준 0~1이다. aspect를 별도 파라미터로 넘기지 않으며 모양의 aspect 보정은 머티리얼이 담당한다. 선택 요소나 파라미터 이름이 바뀌면 이전 vector override도 기본값으로 복원한다.

## 3. 실행 흐름

1. 호출자가 `FTerScreenEffectRequest`를 만든다.
   - 필드: `EntryTag`, `Target`(화면을 볼 Pawn), `Instigator`(원인 Actor), 선택 항목인 `PlaybackDuration`, `bHasFocus`·`FocusLocation`(기본/몸통 초점), `bHasImpactPoint`·`ImpactPoint`(타격 초점). 좌표는 모두 월드 기준이다.
2. `UTerScreenEffectFunctions::PlayScreenEffect`가 `Target`을 조종하는 PlayerController의 카메라 매니저로 요청을 보낸다.
3. `ATerPlayerCameraManager`가 요청을 확인한다.
   - Target이 그 컨트롤러의 현재 Pawn이 아니거나, 엔트리가 없거나, 시네마틱 중인데 엔트리가 허용하지 않으면 거부한다. 거부된 요청의 핸들 Id는 0이다.
   - 라이브러리는 동기 로드하지 않는다. Experience 로딩 때 미리 로드되어 있어야 한다(`UTerCameraSettings::GetPreloadAssetPaths`).
   - 모든 등록 라이브러리를 preload하고 각 요소의 `GetMaterials`로 워밍업 머티리얼을 모은다. preload 후 카메라 인덱스를 준비하며, 뒤늦게 생성된 카메라는 Experience 로드 완료 후 첫 요청에서 준비한다. 미준비 요청은 거절한다. 루트·중복 오류가 있으면 임의의 라이브러리를 선택하지 않고 해당 인덱스의 재생을 거절한다.
4. 런타임(`UTerCameraModifier_ScreenEffect::Play`)이 재생을 등록하고 핸들을 돌려준다.
   - 같은 Target에 같은 엔트리를 다시 요청하면 새 재생을 만들지 않는다. 기존 핸들을 유지한 채 처음부터 다시 시작한다.
   - 수락된 같은 엔트리·Target 재요청은 재생 단위의 기본/몸통 초점과 타격 초점을 모두 새 값으로 교체한다(각 좌표가 없는 요청은 해당 기존 초점도 제거). `bRestartOnReplay=false`로 시간을 이어가는 요소도 새 초점을 쓴다.
   - 반경 재생에서 진행 중인 재생보다 약한 재요청은 무시한다. 활성 참조 그래프를 요소·Path 배열 생성 없이 검사해 출력이 없거나 참조가 무효이면 Id 0, 유효하면 기존 Id를 반환한다. 무시된 요청은 초점을 갱신하지 않는다. 정상 수락 요청은 기존 펼치기 1회만 수행한다.
   - 서로 다른 엔트리는 겹쳐서 재생된다.
5. 매 카메라 갱신(`ModifyCamera`)마다 다음을 한다.
   - 요소별 시계로 시간을 진행한다.
   - 이번 프레임에 적용할 Offset·Align을 고른다.
   - 범용 요소는 `Apply()`로 POV를 수정하거나 PP 설정값 블렌드를 제출한다. PP 머티리얼은 뒤로 미룬다.
   - 전용 요소는 해당 채널의 `Drive()`로 넘긴다.
   - 채널들이 `GetSubmissionOrder()` 순서대로 `Submit()`한 뒤, 범용 PP 머티리얼을 기존 재생·요소 순서대로 처리한다. 이 modifier의 당해 프레임 POV로 초점 UV를 계산하고 선택된 머티리얼만 제출한다. 이후 다른 modifier가 POV를 변경하는 경우까지 보장하지는 않는다.
6. 재생이 끝나는 경우는 세 가지다.
   - 길이가 다 되면 그 프레임에 마지막 값을 적용한 뒤 끝난다.
   - `StopScreenEffect(Handle)`를 받으면 `StopBlendTime` 동안 사라진다.
   - Target 파괴, Pawn 교체, 시네마틱 차단, 카메라 EndPlay 때 정리된다.

## 4. 재생하는 방법

### 4-1. C++ / Blueprint

```cpp
FTerScreenEffectRequest Request;
Request.EntryTag = TerCameraTags::ScreenEffect_Player_Dash_Start;
Request.Target = OwnerPawn;      // 화면을 볼 플레이어 Pawn
Request.Instigator = OwnerPawn;  // 원인
// Request.PlaybackDuration = RewardDuration;  // Request 모드 요소에 넘길 길이(선택)
// Request.bHasFocus = true;
// Request.FocusLocation = FocusWorldLocation; // 기본 초점: BodyCenter 요소에서 사용(선택)
// Request.bHasImpactPoint = true;
// Request.ImpactPoint = Hit.ImpactPoint;      // ImpactPoint 요소에서 사용(선택)
const FTerScreenEffectHandle Handle = UTerScreenEffectFunctions::PlayScreenEffect(Request);
// 중간에 끝내야 하는 연출이면 Handle을 보관했다가
UTerScreenEffectFunctions::StopScreenEffect(Handle);
```

- Blueprint에서는 `Play Screen Effect`, `Stop Screen Effect`, `Play Screen Effect In Radius` 노드를 쓴다(`Ter|Screen Effect` 카테고리).
- `PlaybackDuration`은 실제 게임플레이 길이(보상 시간, 밀림 시간 등)를 연출에 맞출 때만 쓴다.
- Blueprint의 요청 struct 핀을 분할하거나 `Make Ter Screen Effect Request`에서 `bHasFocus`·`FocusLocation`, `bHasImpactPoint`·`ImpactPoint`를 각각 지정할 수 있다. 좌표가 원점이어도 대응하는 bool이 true이면 유효하다. 유효로 표시한 좌표가 NaN/Inf이면 요청 전체를 거절한다.
- 연출 수치를 코드에서 넘기는 API는 일부러 만들지 않았다. 세기·색·커브 같은 값은 라이브러리에서 바꾼다.

### 4-2. 애니메이션 Notify

몽타주에 `Ter Screen Effect` Notify(`UTerAnimNotify_ScreenEffect`)를 추가하고 `EntryTag`를 고른다.

| Target | 동작 |
|---|---|
| `OwnerCamera` | 몽타주 주인 Pawn이 로컬 플레이어일 때 그 카메라에만 재생한다. |
| `Radius` | 소켓 위치(또는 Mesh 원점 + `LocationOffset`)를 중심으로, 반경 안의 모든 로컬 플레이어 카메라에 재생한다. `InnerRadius` 안은 세기 1, `OuterRadius` 밖은 재생하지 않는다. `bDrawDebugRadius`로 반경을 표시할 수 있다. |

### 4-3. 피격 연출

- 플레이어 피격은 `ATerPlayerCameraManager::PlayHitScreenEffect`가 공격 단계 태그(`Ter.Combat.Reaction.X`)를 `Ter.ScreenEffect.Player.Hit.X` 엔트리로 바꿔서 재생한다.
- 그 엔트리가 없으면 상위 태그 순서로 찾는다. 예: `Hit.Heavy.GuardKnockback` → `Hit.Heavy`.
- 하위 단계(Medium 등)로 내려가지는 않으므로, 단계별 엔트리를 빠짐없이 만든다.

### 4-3-1. 공격 연출

- `HandleAttackResolved`는 HitResult의 피격 대상에서 기본 락온 pivot(인터페이스 미구현 Character만 기존 소켓/캡슐 fallback)을 한 번 구해 `FocusLocation`에 넣고, 실제 `ImpactPoint`도 별도 필드에 넣는다. 강도(`PlayAttackScreenEffect`)와 모든 결과 요청이 두 좌표를 동일하게 받는다. HitResult가 없으면 둘 다 생략한다. 위치 조회는 요청 시점에만 수행하고 두 초점은 고정 월드 위치로 유지한다.

- `NotifyCombatResolved`는 원래 Instigator ASC Avatar의 `UTerCombatComponent`를 1회 찾아 `HandleAttackResolved(EffectContext, CombatHitData, Resolution)`로 결과를 전달한다. 기본 구현은 비어 있고 `UTerPlayerCombatComponent`가 로컬 공격 연출을 결정한다. 수신부는 카메라를 직접 호출하지 않는다.
- 검기·협동 공격·장비 효과도 원래 ASC Avatar를 기준으로 전달한다. 다른 Avatar를 쓰면 그 Avatar의 전투 컴포넌트가 받는다. ASC·Avatar·컴포넌트가 없으면 재생하지 않으며 실제 공격 주체를 따로 추적하지 않는다. 기존 피해 authority 가드는 유지하고 RPC는 추가하지 않는다.
- 회피(`Dodged`)는 강도·결과 모두 재생하지 않는다. 그 외 본 타격은 체력 피해가 0이어도 강도 연출 또는 지정한 override를 재생한다(장갑 흡수·포이즈만 준 경우 포함). 적 가드 전용 분기는 없다.
- `CombatHitData.HitScreenEffectOverride`가 있으면 강도 매핑 대신 해당 엔트리를 직접 요청한다. 몸통 `FocusLocation`과 `ImpactPoint`는 강도·결과 요청과 동일하다. override 엔트리가 없거나 꺼져 있어도 강도 연출로 폴백하지 않으며 결과 연출은 독립적으로 덧붙인다. 빈 태그 또는 공격 데이터가 없는 검기·협동 공격 등은 기존 D1 강도 규칙을 따른다. 장갑 전용 추가 판정은 override도 생략한다.
- `PlayAttackScreenEffect`는 반응 단계 `Light/Medium/Large/Falldown`을 같은 이름의 `Player.Attack.Hit.*`로 대응시킨다. 변형(`Falldown.GuardKnockback` 등)은 소속 기본 단계로 대응하고, None·빈 태그·알 수 없는 단계는 Light로 취급한다.
- 엔트리가 없으면 **Falldown → Large → Medium → Light → Attack.Hit** 순서에서 해당 단계부터 낮춰 찾는다. 예: Medium 없음 → Light → 부모. 어떤 단계도 없고 부모만 있으면 부모를 재생하며, 부모도 없으면 무음이다. 이 하위 단계 폴백은 R1 사용자 추가 결정이며 기존 피격 폴백은 바꾸지 않는다.
- 선택된 엔트리가 꺼져 있으면 명시적 무음이다. 그 아래 단계나 부모로 더 내려가지 않는다. 강도가 무음이어도 결과 연출은 독립적으로 판단한다.
- 결과는 강도에 덧붙인다: `bKilled && HealthDamage > 0` → `Attack.Kill`, `bPoiseBroken`(가드 브레이크 포함) → `Attack.PoiseBreak`, `bArmorDepleted` → `Attack.ArmorBreak`. 여러 결과가 참이면 모두 요청한다. 결과 엔트리가 없거나 꺼져 있으면 해당 결과만 생략하고 결과 간 폴백은 하지 않는다.
- 장갑 전용 추가 HurtBox 판정은 `FTerDamageResolution::bArmorOnly=true`로 전달해 강도 연출을 생략한다. 파괴 반응 요청과 실제 파괴는 구별한다. 반응 없는 실제 파괴는 `NotifyAttackResolved`만 호출하며 기존 VFX·피격자 반응·GameplayEvent 경로에 들어가지 않는다. 반응이 있으면 기존 `NotifyCombatResolved(..., false)` 경로를 유지한다.
- 여러 적 동시 적중은 각 결과를 그대로 요청한다. 같은 프레임 최고 단계 선택이나 별도 중복 억제는 하지 않는다. 요청의 Target·Instigator는 모두 공격자 Pawn이며, 카메라의 기존 로컬 Pawn·시네마틱·Enabled 판정을 따른다.

### 4-4. 현재 등록된 엔트리와 호출 위치

`Player.*`는 Player 루트 라이브러리로, `Boss.*`는 Boss 루트 라이브러리로 사용자가 엔트리를 작성한다. 아래는 코드/Notify의 요청 태그이며, 실제 에셋의 등록 여부는 단독·통합 Validate와 PIE로 확인한다.

| 엔트리 (`Ter.ScreenEffect.`) | 호출 위치 |
|---|---|
| `Player.Dash.Start` | `TerGameplayAbility_Dash.cpp` 대시 시작 |
| `Player.Dodge.Just` | `TerPlayerCombatComponent.cpp` 저스트 회피. 보상 시간을 `PlaybackDuration`으로 넘기고, 취소되면 핸들로 정지한다. |
| `Player.Guard.Perfect` / `Player.Guard.Blocked` | `TerPlayerCombatComponent.cpp` 방어 결과 |
| `Player.Guard.HeavyKnockback` | `TerGameplayAbility_Guard.cpp`. 태그는 GuardMotion 에셋의 `HeavyGuardScreenEffect`에서 읽는다. 밀림 시간을 넘기고, 가드 해제 때 정지한다. |
| `Player.Hit.Light` / `.Medium` / `.Large` / `.Falldown` (+ 선택 `.Falldown.GuardKnockback`, `Hit.RegenArmor.*`) | `TerPlayerCombatComponent.cpp` → `PlayHitScreenEffect`. 통합 인덱스에서 단계·장갑 폴백을 조회한다. |
| `Player.Attack.Hit.Light` / `.Medium` / `.Large` / `.Falldown` / 부모 `Player.Attack.Hit` | `TerPlayerCombatComponent::HandleAttackResolved` → `PlayAttackScreenEffect`. 반응 단계와 하위 단계 폴백은 카메라의 통합 인덱스가 결정한다. Target·Instigator는 공격자 Pawn이다. |
| `Player.Attack.Kill` / `.PoiseBreak` / `.ArmorBreak` | 같은 공격자 콜백에서 결과별로 덧붙인다. 장갑 전용 추가 판정은 결과만 재생한다. |
| `Player.Attack.Emphasis` | 강조 몽타주 6개의 `Ter Screen Effect` Notify |
| `Player.Burst.<공격>.Start` / `Player.Burst.<공격>.Hit` | `TerCameraTags.h/.cpp`의 네이티브 태그 12개. 공격 이름은 BladeFlurry, ChargedStringSlash, JumpSmash, Sting, SwingSmash, SwingSmashFollow다. Start/Hit override에서 각각 선택하며 실제 라이브러리 엔트리는 사용자 작성이다. |
| 공격 데이터 `StartScreenEffectOverride`에서 선택한 태그 | `TerGameplayAbility_Attack::PlayAttackMontage` → `PlayScreenEffect`. 몽타주 시작 성공 시 한 번, 피격 대상 초점 없이 요청한다. |
| 공격 데이터 `HitScreenEffectOverride`에서 선택한 태그 | Dispatch → `FTerCombatHitData` → `HandleAttackResolved` → `PlayScreenEffect`. 강도 엔트리를 대체하며 결과는 유지한다. |
| `Player.Death.ScreenShown` | `TerDeathScreenWidget.cpp`. 태그는 위젯의 `WorldNoiseEntry`에서 읽는다. 시네마틱 중에도 허용한다. |

## 5. 작업 절차

### 공격마다 다른 시작·적중 연출 지정

1. Burst 분류는 `Ter.ScreenEffect.Player.Burst.<공격>.Start`와 `.Hit`을 사용한다. 예: `Ter.ScreenEffect.Player.Burst.BladeFlurry.Start` / `Ter.ScreenEffect.Player.Burst.BladeFlurry.Hit`. 6개 공격 각각의 Start/Hit 총 12개가 네이티브로 등록돼 있다. 같은 연출을 쓰는 여러 공격은 태그를 공유할 수 있다. 새 데이터용 태그는 에디터에서 추가할 수 있다.
   - 이전 접미사 없는 6개 태그는 `DefaultGameplayTags.ini`에서 해당 `.Hit`으로 redirect한다. 에디터 재시작 후 기존 라이브러리 엔트리·참조·Hit override가 `.Hit`으로 연결되는지 확인하고 저장한다. 이전 태그를 Start override에 지정했다면 그 필드는 원하는 `.Start`로 직접 바꾸고, 라이브러리에도 별도의 `.Start` 엔트리를 작성한다. 바이너리 에셋은 코드 작업에서 직접 변경하지 않는다.
2. Player 라이브러리에 같은 태그의 엔트리와 연출 요소를 작성한다. 강도 연출도 함께 원하면 이 엔트리 안에 `EntryReference`로 포함한다.
3. 각 `UTerAttackMotionData`의 `Attack > Screen Effect`에서 `Start Screen Effect Override`와 `Hit Screen Effect Override`에 필요한 태그를 각각 지정한다. 시작을 비우면 시작 연출은 없고, 적중을 비우면 기존 강도 규칙을 사용한다. 완충 차지 타격은 `ChargeData->ChargeAttack` 에셋에 지정한다. 준비·유지용 `ChargeMotion`에는 지정하지 않는다. 시작은 피격 대상 초점이 없으므로 FocusRatio/Focus 회전이나 초점 필수 PP 대신 초점 없이 동작하는 요소를 사용한다.
4. AttackMotion 시트 열은 추가하지 않는다. 에셋에서만 지정하며 현재 시트 재임포트는 이 필드를 덮어쓰지 않는다.
5. 라이브러리와 설정 전체를 Validate하고 저장한 뒤 Experience PIE를 재시작한다. 일반·차지 공격, 여러 히트 구간·다중 대상에서 override만 재생되고 Kill/PoiseBreak/ArmorBreak가 덧붙는지 확인한다. 빈 태그의 강도 폴백, 회피 무음, 장갑 전용 추가 판정의 결과 전용 동작과 BodyCenter/ImpactPoint 초점도 확인한다.

### 5-0. 기존 라이브러리 이전 (PIE 시작 전)

**각 라이브러리의 `OwnedTagRoot` 지정이 먼저다.** 빈·잘못된 루트, 루트 밖 엔트리, 중복 엔트리 태그가 있으면 전체 인덱스가 무효화되어 모든 화면 연출이 꺼진다. 루트 범위 중첩 자체를 오류로 보지는 않는다.

1. 보스 라이브러리를 만들고 `OwnedTagRoot = Ter.ScreenEffect.Boss`로 지정한다. 기존 `Boss.*` 엔트리를 복사한 뒤 원본에서 제거한다.
2. 기존 플레이어 라이브러리는 `OwnedTagRoot = Ter.ScreenEffect.Player`로 지정한다. 분리 중 오류는 모든 이전을 마친 뒤 검사한다.
3. Project Settings의 `Screen Effect Libraries`에 두 에셋을 지정하고 기존 Legacy FOV 값을 공통 FOV 설정으로 옮긴다.
4. 각 라이브러리를 Validate한다. 모두 연 상태에서 에디터 콘솔 `Ter.Camera.ValidateScreenEffectLibraries`를 실행해 `Valid`를 확인하고 저장한다.
5. Experience를 쓰는 맵에서 PIE를 새로 시작하고 플레이어·보스 연출을 확인한다. 실패하면 `showdebug Camera`의 `Screen-effect libraries` 아래 오류 수와 첫 오류 최대 3줄을 확인한다.

### 5-1. 새 상황에 연출 붙이기 (가장 흔한 작업)

1. 태그를 정한다.
   - 코드에서 부를 태그는 `TerCameraTags.h/.cpp`에 네이티브로 선언한다(`Ter.ScreenEffect.<주체>.<상황>`).
   - Notify나 BP에서만 쓸 태그도 같은 `Ter.ScreenEffect.` 아래에 둔다.
2. 태그의 주체에 맞는 라이브러리에 엔트리를 추가하고 요소를 넣는다.
   - 새 라이브러리라면 `OwnedTagRoot`를 지정하고 Project Settings의 `Screen Effect Libraries` 목록에 추가한다. 엔트리는 소유 루트의 하위 태그로 작성한다.
   - 기존 공용 에셋을 나눌 때는 보스 엔트리를 새 보스 에셋으로 옮긴 뒤 각 루트를 지정한다. 호출부·Notify·태그 이름은 바꾸지 않는다. 이동 중 중복·루트 밖 오류가 생길 수 있으므로 두 에셋과 목록 설정을 마친 뒤 검사한다.
   - 길이 방식을 고른다. 게임플레이 길이를 따를 요소만 `Request`로 두고, 이때 `FixedDuration`에 대신 쓸 길이도 넣는다.
   - 중간에 정지할 수 있는 연출이면 `StopBlendTime`을 정한다.
   - 슬로 모션 중에도 정상 속도로 보여야 하면 `Clock`을 `RealTime`으로 둔다.
3. 재생 지점을 연결한다(4장의 세 가지 중 하나).
   - 연출이 게임플레이 상태(가드, 보상 시간 등)와 함께 끝나야 하면 핸들을 보관했다가 정지한다.
   - 데이터 에셋에서 태그를 고르게 하려면, 에셋에 `FGameplayTag` 필드(`meta=(Categories="Ter.ScreenEffect")`)를 둔다. GuardMotion과 사망 위젯이 이 방식이다.
4. 각 라이브러리를 Data Validation한다. 설정에 등록된 라이브러리를 모두 에디터에서 열어 상주시킨 뒤 에디터 Output Log 콘솔에서 `Ter.Camera.ValidateScreenEffectLibraries`를 실행한다. 결과는 Output Log의 `Ter Camera library validation`과 오류·경고에서 확인한다. 통합 검증은 중복 태그·누락/순환 참조·외부 참조 자식 길이·FOV 범위도 검사한다. 라이브러리가 미상주라면 `Incomplete`로 보고하며 동기 로드하지 않는다. 저장하고 PIE를 새로 시작한다.

### 5-1-1. 공격 연출 엔트리 작성 (R1)

1. 플레이어 라이브러리(`OwnedTagRoot = Ter.ScreenEffect.Player`)에 `Attack.Hit.Light/Medium/Large/Falldown`, `Attack.Kill`, `Attack.PoiseBreak`, `Attack.ArmorBreak` 엔트리를 작성한다. 기존 `Attack.Hit`은 부모 폴백으로 유지할 수 있다. Player 루트 변경은 필요 없다.
2. 세기·색·커브·재생 길이는 각 엔트리 요소에서 정한다. 사용하지 않을 단계는 엔트리를 생략하면 하위 단계로 폴백하고, 명시적 무음은 그 단계 엔트리를 만든 뒤 `Effect > Enabled`를 끈다.
3. 각 에셋 Validate 후 모든 설정 라이브러리를 연 상태에서 `Ter.Camera.ValidateScreenEffectLibraries`를 실행하고 저장한다. Experience preload로 상주시키며 코드에서 동기 로드하지 않는다.
4. PIE를 재시작해 단계별 적중·회피·체력 피해 0·처치·포이즈 붕괴/가드 브레이크·부위 장갑 파괴를 확인한다. 장갑 전용 추가 판정은 강도 재시작 없이 ArmorBreak만, 반응 없는 실제 파괴도 ArmorBreak가 나오는지 확인한다. 엔트리 누락 폴백과 disabled 무음, 기존 피격·히트스톱·GameplayEvent·VFX 보존도 확인한다.

### 5-1-2. 타격 지점 초점 연출 작성 (R2, 사용자 에디터 작업)

1. 블러·비네트 머티리얼에 초점 UV용 vector 파라미터를 연결한다. `M_RadialBlur`의 기존 `EllipseCenter`를 사용할 수 있고 `M_HitVignette`에는 중심 파라미터를 추가해야 한다. R/G를 UV 중심으로 사용하고 모양의 aspect 보정은 머티리얼에서 한다.
2. 버스트용 엔트리에 Zoom을 넣고 `DistanceMode=FocusRatio`, `DollyRatio`, `MinimumFocusDistance`, `RotationTarget=Focus`, 두 커브와 회전 제한을 설정한다. 초점 PP 요소의 `FocusParameterName`에는 실제 vector 파라미터 이름을 지정한다. Zoom·PP 각각의 `FocusSource` 기본값은 BodyCenter이며, 실제 타격 부위를 강조할 요소만 ImpactPoint로 바꾼다. 수치·색·커브는 모두 엔트리에 둔다.
3. 각 에셋 Validate → 모든 설정 라이브러리를 연 상태에서 `Ter.Camera.ValidateScreenEffectLibraries` → 저장 → Experience 맵 PIE 재시작 순으로 확인한다. 라이브러리·머티리얼·공격 데이터 에셋은 사용자 작업이며 코드 변경에서 수정하지 않는다.
4. 숄더·전투·락온에서 근거리/원거리 비율 줌, 전진 충돌, 초점 회전 제한, 화면 밖·뒤쪽 PP 무음, 재요청 초점 갱신과 종료 후 시점 복귀를 확인한다. `showdebug Camera`의 초점 유무·월드 좌표를 함께 본다.
   - 기본 `Skip Rotation While Locked On`이 켜져 있으면 락온 중에는 줌 이동·PP만 적용되고 Zoom 회전은 없어야 한다. 옵션을 끈 경우와 락온하지 않은 경우에는 기존 회전이 적용되는지 확인한다.
5. Walker·Boss는 기존 락온 설정(`LockOnSocketName` / `LockOnHeightRatio`)을 그대로 사용하므로 별도 `ScreenEffectFocus` 소켓이 필요 없다. 인터페이스 미구현 Character에만 이 소켓을 가슴 아래~명치에 두며, 없으면 캡슐 중심을 쓴다. 팔다리와 몸통을 번갈아 맞혀 기본 락온 pivot과 BodyCenter가 같은 기준점인지, ImpactPoint PP는 타격 부위를 따르는지 확인한다. 처치 순간에도 기본 pivot을 쓰되 시체는 락온되지 않아야 한다. 디버그 `focus`는 기본/몸통 위치, `impact`는 실제 타격 위치다. 애니메이션에 의한 소켓 이동은 다음 요청에만 반영된다.

### 5-2. 수치만 바꾸기

- 라이브러리 에셋만 수정한다. 코드는 건드리지 않는다.
- 연출 전체를 끄려면 엔트리의 `Effect > Enabled`를 끈다. 일부만 끄려면 해당 요소의 `Timing > Enabled`를 끈다(`bRestartOnReplay` 옆). 다시 켜면 다음 요청부터 포함된다. 플래그 변경만으로 재생 중인 연출이 멈추지는 않는다.
- 재생 중인 요소의 수치·커브 변경은 PIE 중에도 바로 반영된다.
- 요소 추가·삭제나 참조 연결 등 구조를 바꾸면 PIE를 재시작해서 확인한다.

### 5-3. 새 범용 요소 만들기 (C++)

다른 요소와 겹쳐도 되는 연출에 쓴다. 예: 새로운 카메라 값 보정.

1. `UTerScreenEffectElement`를 상속한다(`UCLASS(EditInlineNew)`).
2. `Apply(Context, State)`에서 출력한다.
   - 세기는 `GetOutputWeight(Context, State)`로 얻는다. envelope, `StrengthMultiplier`, 반경 감쇠가 모두 반영된 값이다.
   - 카메라 값은 `Context.POV`, PP는 `Context.SubmitPostProcess`로 제출한다.
3. 커브를 쓰면 `GetCurves`를 오버라이드한다. Validation과 에디터가 이 목록을 사용한다.
4. 머티리얼을 쓰면 `GetMaterials`를 오버라이드한다. 렌더 워밍업 대상이 된다(R7).
5. 제약
   - 매 프레임 컨테이너·문자열을 만들지 않는다.
   - MID는 재생마다 만들지 않는다.
   - 요소 정의(에셋)를 재생 상태로 복제하지 않는다.

### 5-4. 새 전용 채널 만들기 (C++)

화면에 하나만 있어야 하는 자원을 다룰 때 쓴다. 예: 전용 머티리얼 슬롯, 스텐실, 화면 투영 값.

1. 요소 클래스를 만들고 `GetChannelClass()`에서 채널 클래스를 반환한다.
   - 채널이 길이를 정하면 `bChannelDefinesDuration`을 켜고 `GetLengthMode`·`ResolveDuration`을 오버라이드한다(DashScreen 참고).
2. `UTerScreenEffectChannel`을 상속해 다음을 구현한다.
   - `Start`: 자원을 확보한다. 실패하면 false를 반환하고, 그 재생은 이 채널을 쓰지 않는다.
   - `Update`: 매 프레임 상태를 갱신한다.
   - `Stop`: 자원을 해제하고 원상 복구한다.
   - `Submit`: 최종 화면 제출이 필요하면 구현하고, `GetSubmissionOrder`로 순서를 정한다. 현재 DashScreen은 110, WorldScan은 112다.
3. 채널은 런타임이 클래스마다 하나씩 처음 쓸 때 만든다. 등록 코드는 따로 없다.
4. 재생이 넘어갈 때(같은 엔트리 재시작, 다른 재생의 요청)의 소유권은 기본 클래스의 claim/generation이 처리한다. 채널 안에서 Target이나 월드가 바뀌었는지는 직접 확인한다.
5. 기존 구현을 참고한다.
   - `TerScreenEffectChannel_DashScreen.*`: 퍼펙트 대시 보호, 머티리얼별 MID 캐시.
   - `TerScreenEffectChannel_DodgeWorldScan.*`: 스텐실 마스크 세션, 복구 조건.

## 6. 규칙과 하지 말아야 할 것

- **연출 수치는 데이터에 둔다.** 숫자를 넘겨 연출을 바꾸는 공개 API를 만들지 않는다. 예외는 게임플레이 길이(`PlaybackDuration`), 반경 감쇠, 게임플레이 사실인 초점 월드 위치(`bHasFocus`·`FocusLocation`, `bHasImpactPoint`·`ImpactPoint`, D7 및 후속 사용자 결정)뿐이다. 초점 선택·줌 비율·최소 거리·회전 제한·PP 파라미터 이름은 엔트리에 둔다.
- **같은 연출을 두 경로로 재생하지 않는다.** 옛 `UTerCameraEffectSet`·`TerCameraModifier_Effects`·`TerAnimNotify_CameraDistortion` 경로는 R7에서 삭제된다. 새 작업에 쓰지 않는다.
- **동기 로드하지 않는다.** 목록의 모든 라이브러리와 그 안의 머티리얼·커브는 Experience 로딩 때 상주시킨다. 목록·태그 구조를 바꾸면 PIE를 다시 시작한다.
- **로컬 카메라 전용이다.** 화면 연출은 RPC로 전파하지 않는다. 다른 플레이어에게 보여야 하면 각 클라이언트에서 같은 상황 이벤트로 재생한다.
- **Persistent 연출은 반드시 정지한다.** 핸들을 보관하고, 상태가 끝나는 모든 경로(취소·사망·EndAbility)에서 `StopScreenEffect`를 호출한다.
- **Offset·Align은 동시에 하나만 적용된다.** 여러 엔트리에 넣으면 가장 최근 것만 보인다.
- **PP 머티리얼의 기본값은 효과가 없는 값으로 만든다.** 가중치 블렌드 도중에도 자연스럽게 보이려면 필요하다.

## 7. 확인 방법

| 방법 | 내용 |
|---|---|
| Data Validation | 라이브러리 에셋 우클릭 → Validate로 루트·요소·내부 순환을 검사한다. 전체 연결은 모든 라이브러리를 연 뒤 에디터 콘솔 `Ter.Camera.ValidateScreenEffectLibraries`로 검사한다. 기존 길이·Persistent·PP 검사도 유지한다. 미상주 에셋이 있으면 통합 검증은 완료되지 않는다. |
| PIE 콘솔 | `ScreenEffectPlay <Tag> [Duration]`로 재생한다(결과 핸들은 로그에 표시). 꺼진 엔트리면 `disabled`와 handle 0을 한 줄로 표시한다. `ScreenEffectStop <Tag>`는 그 태그의 재생을 모두 정지한다. |
| 디버그 표시 | `showdebug Camera` → 인덱스 준비 상태와 Screen presentation 항목. 실패 시 오류 수와 첫 오류 최대 3줄을 표시한다(실패 시 저장한 문자열 재사용). 핸들, 엔트리, 소유 라이브러리, 초점 유무·월드 좌표, 요소, 상태, 시간, sample, weight가 나온다. |
| 자동화 테스트 | `Ter.Camera` 테스트(`Source/TerGame/Camera/Tests/`). 런타임 시간·합성, 채널 claim, DashScreen·WorldScan 동작을 검사한다. 실행: `UnrealEditor-Cmd.exe <uproject> "-ExecCmds=Automation RunTests Ter.Camera; Quit" -unattended -nullrhi -nosound -nopause` |

화면에 실제로 어떻게 보이는지(색, 블렌드, 타원 모양)는 자동화 테스트로 확인할 수 없다. PIE에서 직접 본다.

## 8. 관련 문서

- 값 이전 대조표(옛 EffectSet → 엔트리): `Docs/AI/R5ScreenEffectMigration.md`
- 런타임 세부 규칙(참조 합성, 재진입, PP 순서): `Docs/AI/ScreenEffectAuthoring.md`
- 설계 결정 기록: `Docs/AI/Claude/2026-10-31-design-camera-request-screen-effects.md`, `2026-11-01-design-screen-effect-specialized-integration.md`
- 예정된 작업: 라이브러리 전용 에셋 에디터(타임라인 편집). 기획은 `Docs/AI/Claude/2026-11-01-design-screen-effect-editor.md`. 완성되면 이 문서의 5-1, 5-2를 갱신한다.
- 이전 문서: [화면 디스토션 Notify](../CameraDistortionNotify.ko.md)는 R7 이후 쓰지 않는다. Distortion은 `Player.Attack.Emphasis` 엔트리로 대체됐다.
