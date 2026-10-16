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

## 3. PSO 프리캐시 대기

- `BeginExperiencePSOPhase`: Experience의 `PSOUsageMask`가 0보다 크면 `FShaderPipelineCache::SetGameUsageMaskWithComparison`으로 프로파일을 선택하고, 아니면 런타임 PSO 프리캐싱만 사용합니다(`Runtime PSO precaching enabled without a GameUsageMask.` 로그). 배치 모드는 `Fast`로 전환합니다.
- 모든 Experience에서 대기합니다. `UTerPSOPrecacheSubsystem`의 최초 완료 기록은 이후 대기를 생략하는 조건으로 사용하지 않습니다.
- UE 5.8의 `FShaderPipelineCache::NumPrecompilesRemaining()`은 번들 캐시와 런타임 프리캐시 요청을 함께 포함합니다. `PSOUsageMask=0`도 런타임 요청을 비활성화하지 않습니다.
- 현재 월드에 등록된 `UPrimitiveComponent::IsPSOPrecaching()`도 확인합니다. 기본 `ProxyCreationStrategy=1`에서 이 상태는 백그라운드 Material PSO 수집과 후속 컴파일 이벤트를 포함하므로, RHI 요청 큐가 아직 0이어도 완료로 통과하지 않습니다.
- 큐와 컴포넌트 작업이 모두 없고 마지막 작업 관측 이후 최소 3프레임이 지나야 통과합니다. 이미 캐시된 콘텐츠도 완료할 수 있도록 큐가 반드시 양수가 되어야 한다는 조건은 두지 않습니다.
- `PSO wait Ready` 로그는 현재 관측한 작업의 완료입니다. 이후 생성될 플레이어 컴포넌트나 아직 로드되지 않은 콘텐츠의 준비를 보장하지 않습니다. 렌더 전용 준비 경로는 후속 작업입니다.
- 대기 로그에는 Experience ID, 에디터 여부, 런타임 프리캐시 활성 여부, 잔여 작업과 최대 큐 크기를 남깁니다. 패키지에서 validation이 활성화된 경우 gate 시점의 누적 Full PSO Hit/Miss/TooLate/Untracked도 기록합니다.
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
EXPERIENCE: Texture streaming wait Stalled in 1.07 seconds (1 requests in flight, 0 textures compiling).
```

로그의 `Ready`는 현재 대기 작업량 0, `Stalled`는 정체 조건으로 탈출, `Timeout`은 제한 시간으로 탈출한 결과입니다. 정체/타임아웃도 기존 흐름처럼 로딩을 계속 진행합니다. 목표 mip 확인과 Texture residency 유지 정책은 아직 변경하지 않았습니다.

## 2026-10-16: 1~3단계 검증 범위

- `Ultra_Dynamic_Weather`의 `Static Properties - Rendering Cvars` 함수가 `fx.Niagara.Emitter.ComputePSOPrecacheMode=0`을 UDS의 `Apply Console Variable with Check`로 전달하는 것을 확인했습니다.
- UDS Blueprint 기본값의 `Disable Cvar Control` 배열에 위 이름을 추가했습니다. 기존 배열은 비어 있었습니다. 개별 맵 인스턴스에 별도 배열 override가 있으면 해당 값은 따로 확인해야 합니다. 기존 세션에서 이미 변경한 Console 값은 이 설정만으로 복원되지 않습니다.
- `PSOPrecacheFwd.h`의 `PSO_PRECACHING_VALIDATE`는 에디터에서 비활성화됩니다. Development 패키지에서 `r.PSOPrecache.Validation=2`를 시작 설정으로 적용하고 `stat PSOPrecache`, `r.PSOPrecache.DumpStats`를 사용합니다. DumpStats의 CSV에서 `Full/TooLate`를 확인합니다. 프레임 히치 외에 proxy 지연에 의한 팝인도 관측 대상입니다.
- 수정 전 보관 패키지(`Saved/PerfBuild/Windows`, 2026-10-15 빌드)로 실행했습니다. Matrix 원본 맵은 패키지에 없어 진입에 실패했고, 포함된 `/Game/Ter/Map/L_Main`에서 초기 로딩을 기록했습니다. 해당 패키지는 현재 작업 트리와 동일한 리비전이 아니므로 현재 Matrix의 전투/스캔 기준 측정으로 사용할 수 없습니다.
- L_Main 기록: Niagara 8개, 준비 불가 0개, 0.51초. Texture는 1.04초에 요청 1개가 남은 상태로 stalled 종료. 로딩 화면 표시 시간 11.68초. RHI 신규 PSO 로그 중 `PSOPrecacheState: Missed` 54회. 이 54회는 Full PSO validation의 Miss 카운터가 아니며 TooLate 수치도 대체하지 않습니다.
- 로그: `Saved/Logs/PSO_Baseline_LMain_20261016.log`. 프레임 기록: `Saved/Profiling/PSO_Baseline_LMain_20261016.utrace`. 드라이버 캐시를 지우지 않았고 에디터가 함께 실행 중이었으므로 독립적인 cold-cache 성능 측정이 아닙니다. 수정 전 baseline의 TooLate 카운터와 첫 전투/스캔 측정은 확보하지 못했습니다.
- 보관 패키지에서 `invalid ShaderMap` 및 `uncooked shader map ID` 오류도 발견했습니다. 이 실행은 초기 로딩 경로 확인용이며 개선율 산출용 정상 기준치로 사용하지 않습니다. 수정된 게임·에디터 Development 빌드는 모두 성공했습니다.
- 검증 패키지는 `Saved/PSOVerification`에 별도로 생성합니다. 기본 DX12/SM6 경로에 범위를 맞추기 위해 쿠커 명령줄에서만 `-ini:Engine:[/Script/WindowsTargetPlatform.WindowsTargetSettings]:-D3D11TargetedShaderFormats=PCD3D_SM5`를 적용합니다. 프로젝트의 RHI 설정은 변경하지 않습니다.
- 쿠킹 중 Zen 서비스 실행 실패는 권한 제한 없이 재실행하여 통과했습니다. 이후 `E:/UE/DDC`의 느린 파일 캐시 때문에 종료 단계가 대기하여, 최종 검증용 쿠커에는 엔진 기본 그래프 `-DDC=NoShared`도 적용합니다. 기존 캐시 데이터/영구 설정은 삭제하거나 변경하지 않습니다.
- 증가분 쿠킹 패키지는 기본 머티리얼 `WorldGridMaterial`의 SM6 셰이더 누락으로 Experience 진입 전 종료했습니다(`Saved/Logs/PSO_Verification_LMain_20261016.log`). 같은 옵션에서 증가분 사용을 해제한 전체 쿠킹·패키징은 성공했고 기본 머티리얼 초기화 실패 없이 Experience 로딩을 완료했습니다.

### 수정 후 패키지 실행 결과

`Saved/Logs/PSO_Verification_FullCook_20261016.log`에서 다음을 확인했습니다. 패키지는 Win64 Development, DX12/SM6, L_Main이며 validation=2를 엔진 시작 설정으로 적용했습니다.

| 항목 | 관측 결과 |
|---|---|
| Niagara Compute PSO | `1`, LastSetBy=Constructor |
| Niagara 워밍업 | 8개, 준비 불가 0개, 0.53초 |
| PSO 대기 | Editor=false, RuntimeEnabled=true, 17.19초 |
| 최대 관측 큐 | 4,358개 |
| PSO 완료 조건 | TotalRemaining=0, RuntimeRemaining=0, PendingComponents=0, QuietFrames=4 |
| gate 시점 Full PSO 누적 카운터 | Hit=3, Miss=1, TooLate=7, Untracked=0 |
| Texture 대기 | 1.07초, 요청 1개 남은 Stalled |
| 프로세스 | 30초 제한 후 정상 종료 |

이 수치는 초기 로딩 gate 시점의 프로세스 누적값이며 첫 전투/스캔 결과나 수정 전후 개선율이 아닙니다. 후속 렌더 전용 준비 경로에서 TooLate와 이후 생성 콘텐츠의 준비 범위를 다뤄야 합니다. `M_Flipbook_Pyro_Base` / `MI_Flipbook_Pyro_Grenade`의 uncooked/invalid shader map 오류는 전체 쿠킹 후에도 남아 있으며 이 작업에서는 해당 머티리얼을 수정하지 않았습니다.

같은 패키지의 재실행(`Saved/Logs/PSO_Verification_Complete_20261016.log`)에서는 PSO 대기 1.07초, 최대 큐 1,672개, QuietFrames=4, Full Hit=10/Miss=1/TooLate=0/Untracked=0을 기록했습니다. Texture는 1.06초, 요청 1개 남은 Stalled였습니다. 드라이버 캐시가 쌓인 별도 프로세스 재실행 결과이며, 같은 GameInstance에서 Experience를 전환한 테스트나 수정 전후 성능 비교를 대신하지 않습니다.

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
