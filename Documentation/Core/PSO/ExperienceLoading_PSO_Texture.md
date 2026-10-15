# Experience 로딩: PSO / Niagara / Texture 웜업

Prototype 맵(`Matrix_XI_Demo_P`)을 기준으로 Experience 로딩 단계에서 PSO 프리캐싱, Niagara 웜업, 텍스처 스트리밍을 처리하도록 정리한 내용입니다.

## 배경

- PSO 프리캐싱은 셰이더/파이프라인 상태만 준비합니다. 텍스처 데이터(고해상도 mip)는 포함되지 않습니다.
- 텍스처는 텍스처 스트리머가 카메라 위치를 기준으로 mip을 불러옵니다. 그런데 로딩 화면이 떠 있는 동안 `CommonLoadingScreen`이 월드 렌더링을 끄기 때문에(`bDisableWorldRendering`) 스트리머가 뷰 정보를 받지 못합니다. 따라서 로딩 화면을 오래 띄워도 텍스처는 들어오지 않습니다.
- 기존에는 GameMode가 Experience 로딩과 무관하게 플레이어를 스폰했고, 에디터에서는 로딩 화면이 입력을 막지 않아(`CanEatInput() { return !GIsEditor; }`) 로딩 중에도 캐릭터를 조작할 수 있었습니다.
- 애니메이션 노티파이로 생성되는 Niagara는 웜업 목록에 없어서 처음 공격할 때 컴파일/준비가 일어났습니다.

## 로딩 흐름

```text
Experience 에셋 로드 → GameFeature 로드 → Action 실행
→ WarmingUp
   1. Niagara 웜업      (준비 완료까지 대기)
   2. PSO 프리캐시 대기  (기존)
   3. 텍스처 스트리밍 대기 (신규)
→ Loaded → OnExperienceLoaded → 플레이어 스폰 → 페이즈 시작 → 로딩 화면 해제
```

로딩 화면은 `UTerExperienceManagerComponent::ShouldShowLoadingScreen`이 `Loaded`가 될 때까지 유지합니다. 단계별 표시 문구는 다음과 같습니다.

- `Warming Niagara systems (N remaining)`
- `Precaching shader pipelines (N remaining)`
- `Streaming textures (N remaining)`

## 1. 플레이어 스폰 지연 (`ATerGameMode`)

- `PlayerCanRestart_Implementation`을 재정의해 Experience가 `Loaded`가 아니면 `false`를 반환합니다. 엔진 기본 `HandleStartingNewPlayer`가 이 값을 확인하므로 로그인 시점 스폰이 막힙니다.
- `OnExperienceLoaded`에서 폰이 없는 플레이어 컨트롤러를 `RestartPlayer`로 스폰한 뒤 `TryStartGameplayRuntime`(페이즈 시작)을 호출합니다.
- 로딩 중에도 플레이어 컨트롤러는 `InitStartSpot`으로 PlayerStart 위치에 있으므로, 텍스처 대기는 시작 지점 시점을 기준으로 동작합니다.

## 2. Niagara 웜업

### 대상 수집

1. Experience와 ActionSet의 `NiagaraWarmupSystems`(수동 목록)
2. **애니메이션 노티파이 자동 수집** (`CollectAnimationNiagaraSystems`)
   - 메모리에 로드된 `UAnimSequenceBase`(몽타주/시퀀스)의 `Notifies`를 순회합니다.
   - 노티파이 객체(`Notify` 또는 `NotifyStateClass`)의 `UNiagaraSystem` 타입 속성을 리플렉션으로 읽습니다. 엔진 노티파이와 프로젝트 커스텀 노티파이를 모두 처리합니다.
   - 플레이어 캐릭터가 몽타주/모션 데이터를 하드 참조하므로, 맵 로드 시점에 이미 메모리에 있습니다. 쿠킹 빌드에서도 동일하게 동작합니다.

블루프린트 그래프에서 직접 스폰하는 Niagara는 노티파이로 잡히지 않으므로 수동 목록에 추가합니다. `BP_PlayerCharacter2`의 경우 `NS_Slash_PowerUp_Burst_01` 하나이며, `B_PrototypeExperience.NiagaraWarmupSystems`에 등록했습니다.

### 대기 조건

- 수집한 시스템을 원점에 스폰한 뒤, 모든 시스템이 `IsReadyToRun()`이 될 때까지 폴링합니다(0.05초 간격).
- 에디터에서는 `HasOutstandingCompilationRequests(true)`로 GPU 셰이더를 포함한 컴파일 완료까지 확인하고, `PollForCompilationComplete()`로 대기 중인 컴파일을 진행시킵니다.
- 최소 `ter.Experience.NiagaraWarmupDuration`(0.5초), 최대 `ter.Experience.NiagaraWarmupTimeout`(10초)입니다.

### 로그

```text
EXPERIENCE: Starting Niagara warmup (5 systems: 1 listed, 4 from animation notifies).
EXPERIENCE:   Niagara warmup system NS_Slash_PowerUp_Burst_01
...
EXPERIENCE: Niagara warmup finished in 0.51 seconds (0 of 5 systems not ready).
```

## 3. PSO 프리캐시 대기 (기존 구조)

이번 작업에서 로직을 변경하지 않았습니다. 참고용 요약입니다.

- `BeginExperiencePSOPhase`: Experience의 `PSOUsageMask`가 0보다 크면 `FShaderPipelineCache::SetGameUsageMaskWithComparison`으로 프로파일을 선택하고, 아니면 런타임 PSO 프리캐싱만 사용합니다(`Runtime PSO precaching enabled without a GameUsageMask.` 로그). 배치 모드는 `Fast`로 전환합니다.
- `BeginExperiencePSOPrecacheWait`: `FShaderPipelineCache::NumPrecompilesRemaining()`이 0이 될 때까지 폴링합니다. 게임 인스턴스당 최초 1회 완료되면 `UTerPSOPrecacheSubsystem`에 기록하여 이후 Experience에서는 건너뜁니다.
- 완료 후 배치 모드를 `Background`로 되돌리고 텍스처 스트리밍 대기로 넘어갑니다.

## 4. 텍스처 스트리밍 대기 (신규)

### 동작

- 대기 중 0.05초마다 로컬 플레이어 시점(`GetPlayerViewPoint`)을 `IStreamingManager::AddViewLocation`으로 스트리머에 전달합니다. `AddViewLocation`은 렌더링이 꺼져 있어도 스트리머 Tick(`SetupViewInfos`)에서 반영됩니다.
- 남은 작업량은 다음 두 값의 합입니다.
  - `BlockTillAllRequestsFinished(0.001f)`: 진행 중인 mip 요청 수 (`RequestedMips != ResidentMips`). 1ms 제한이라 사실상 비차단 조회입니다.
  - (에디터 전용) `FTextureCompilingManager::GetNumRemainingTextures()`: DDC에 없어 빌드 중인 텍스처 수

`IStreamingManager::GetNumWantingResources()`는 사용하지 않습니다. 렌더 에셋 스트리머가 이 값을 갱신하지 않아 항상 0이고, 진행 ID도 여러 매니저의 최솟값이라 증가하지 않습니다.

### 종료 조건

| 조건 | 설명 |
|---|---|
| 완료 | 0.5초 경과 후 남은 작업량이 0 |
| 정체(stalled) | 0.5초 경과 후, 빌드 중인 텍스처가 없고 진행 중 요청 수의 **최솟값이 1초 동안 갱신되지 않음** |
| 타임아웃 | `ter.Experience.TextureStreamingTimeout`(5초) 경과. `0`이면 대기 생략 |

정체 판정이 필요한 이유는 예산/제한 때문에 끝나지 않는 요청이 1~4개 남아 값이 오르내리는 경우가 있기 때문입니다. "값이 그대로인지"가 아니라 "최솟값이 더 내려가는지"로 판정합니다.

데디케이티드 서버이거나 텍스처 스트리밍이 비활성화되어 있으면 대기를 건너뜁니다.

### 로그

```text
EXPERIENCE: Texture streaming wait finished in 1.07 seconds (1 requests in flight, 0 textures compiling, stalled).
```

## 5. Build Texture Streaming

텍스처 스트리밍 빌드 데이터(컴포넌트별 텍스처 사용 크기)가 없으면 스트리머가 화면 크기를 추정하여 필요 이상/이하의 mip을 요청합니다.

Python에 노출되지 않으므로 `ResavePackages` 커맨드렛으로 실행했습니다. 에디터 메뉴 `Build > Build Texture Streaming`과 같은 `FEditorBuildUtils::EditorBuildTextureStreaming`을 호출합니다. 에디터를 닫은 상태에서 실행합니다.

```bash
MSYS_NO_PATHCONV=1 "D:/Epic Library/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "G:/unreal_projects/Ter/TerGame.uproject" -run=ResavePackages -buildtexturestreaming -AllowCommandletRendering -map=/Game/Reconstruction/Maps/Art/BG/Demo/Matrix_XI_Demo_P -IgnoreChangelist -unattended -nopause
```

- Git Bash에서는 `MSYS_NO_PATHCONV=1`이 필요합니다. 없으면 `-map=/Game/...`이 Windows 경로로 변환되어 아무 맵도 처리하지 않습니다(`0/1 packages were considered`).
- 머티리얼 텍스처 좌표 크기 추출에 렌더링이 필요하므로 `-AllowCommandletRendering`을 사용합니다.
- 퍼시스턴트 맵과 서브레벨 15개가 다시 저장됩니다. 레벨에 메시를 추가/수정한 뒤에는 다시 실행해야 합니다.

## 측정 결과 (PIE, 1280×720)

| 항목 | 작업 전 | 작업 후 |
|---|---|---|
| 로딩 중 캐릭터 | 존재, 조작 가능 | 없음 (`pawn_exists: false`) |
| Niagara 웜업 | 수동 목록 0개, 공격 시 컴파일 | 5개, 로딩 중 컴파일 완료 |
| 텍스처 대기 | 없음 → 5.0초 고정(타임아웃) | 1.0~2.0초 (정체 판정) |
| 로딩 화면 | 5.4초 (텍스처 대기 첫 구현) | 1.8초 (에디터 첫 PIE 3.2초) |
| 필요 이상 해상도로 상주한 텍스처 | 322 / 652 | 58 / 652 (Build Texture Streaming 후) |
| 필요 해상도 미만 텍스처 | 3 | 8 (대부분 `Floor/008_B`, `008_D` 4K) |

측정 시 에디터가 백그라운드 상태여서 `bThrottleCPUWhenNotForeground`로 프레임이 제한되었습니다. 에디터를 전면에 둔 PIE나 패키징 빌드에서는 대기 시간이 더 짧을 수 있습니다.

## 에디터 전용 현상

다음은 쿠킹되지 않은 에디터 환경에서만 발생하며 패키징 빌드에는 해당하지 않습니다.

- `Preparing Textures (N)` / `Preparing Shaders` 표시와 플레이 중 멈춤: DDC에 없는 텍스처를 처음 보일 때 빌드합니다. 4K 텍스처는 빌드 메모리 추정치가 1GB를 넘습니다.
- `LogNiagara: Compiling System ...`: Niagara 시스템 스크립트 컴파일입니다.

에디터에서 줄이려면 대상 텍스처를 한 번 빌드해 DDC에 넣어 두면 됩니다. 이후 실행부터는 캐시를 사용합니다.

## 콘솔 변수

| CVar | 기본값 | 설명 |
|---|---|---|
| `ter.Experience.NiagaraWarmupDuration` | 0.5 | Niagara 웜업 최소 시간(초) |
| `ter.Experience.NiagaraWarmupTimeout` | 10.0 | Niagara 준비 완료 대기 최대 시간(초) |
| `ter.Experience.TextureStreamingTimeout` | 5.0 | 텍스처 스트리밍 대기 최대 시간(초). 0이면 생략 |

코드 상수: 폴링 간격 0.05초, 텍스처 최소 대기 0.5초, 정체 판정 1.0초.

## 변경 파일

- `Source/TerGame/GameModes/TerGameMode.h/.cpp`: 플레이어 스폰 지연
- `Source/TerGame/GameModes/TerExperienceManagerComponent.h/.cpp`: Niagara 자동 수집/준비 대기, 텍스처 스트리밍 대기
- `/Game/Ter/Experiences/B_PrototypeExperience`: Prototype 맵 전용 Experience (`B_MainExperience` 복제, `NS_Slash_PowerUp_Burst_01` 웜업 등록)
- `Matrix_XI_Demo_P` 및 서브레벨 15개: `DefaultGameplayExperience`, GameMode Override(`BP_MainGameMode_1`), 텍스처 스트리밍 빌드 데이터

## 남은 작업

- 패키징 빌드에서 로딩 시간과 플레이 중 텍스처 품질 측정
- 에디터용 텍스처 DDC 사전 빌드 (Reconstruction, 캐릭터, VFX 텍스처)
- 바닥 등 4K가 필요한 텍스처의 풀 예산 확인(`stat streaming`) 및 필요 시 2K 제한 또는 Virtual Texture 전환
- 블루프린트에서 직접 스폰하는 Niagara가 추가되면 `NiagaraWarmupSystems`에 등록
