# 2026년 12월 3일 초반 전투 CPU GPU 성능 분석

로드 이후 초반 전투에서 가장 큰 GPU 변화는 Skin Cache 구간의 증가다. 저프레임 구간의 한 프레임을 메시별로 확인하면 OracleGate와 MULE 메시의 큰 Skin Cache 이벤트가 관측된다. CPU에서는 Ellie 헤어와 캐릭터 이동·메시 처리가 반복 비용에 기여한다. 메시별 GPU 수치는 단일 프레임 표본이며 구간 전체 평균이나 액터 전체 렌더 비용은 아니다.

## 분석 범위

- 원본: `C:\Users\y8268\AppData\Local\UnrealEngine\Common\UnrealTrace\Store\001\20261203_172431.utrace`
- 분석 구간: 트레이스 시간 1:50~3:30, 총 100초. 사용자가 지정한 로딩 종료부터 초반 전투 종료까지다.
- 반복 연산 비교: 2:10~2:30과 2:50~3:10.
- 제외 대상: 에셋 로딩, FlushAsyncLoading, PostLoad, 에셋 컴파일 완료 대기. 2:05.95의 날개 BP 동기 로딩 끊김도 반복 연산 평가에서 제외한다.
- 로드 완료 이벤트로 모든 에셋의 준비 시점을 확인한 것은 아니다. 아래 비교는 지정한 두 시간 구간의 반복 처리 기준이다.
- 체크아웃: `E:\Projects\ue5\TeamProject\Ter`, 브랜치 `develop`. 트레이스 분석과 관련 소스·에셋 이름 대조만 수행했다.

## 기록 길이와 프레임 상태

전체 트레이스 길이는 **17분 57.3초**이며 마지막 Game Frame은 **17분 23.4초**에 끝난다. 1:50부터 마지막 Game Frame까지는 약 15분 33초다. 기록 길이가 실제 조작 가능한 플레이 시간과 같다는 의미는 아니다.

| 구간 | 평균 FPS |
|---|---:|
| 1:50~2:10 | 25.0 |
| 2:10~2:30 | 31.5 |
| 2:30~2:50 | 17.2 |
| 2:50~3:10 | 12.9 |
| 3:10~3:30 | 14.6 |

1:50~3:30 전체는 Game Frame 2,024개, 평균 20.2 FPS, 평균 프레임 시간 49.4ms다. 이 전체 통계에는 구간 중 발생한 로딩 끊김이 포함된다. 아래의 반복 연산 비용과 구분해서 해석한다.

## 로드 이후 CPU 반복 처리

시간은 해당 구간에 걸친 스코프의 누적 Inclusive 시간을 같은 구간의 `FEngineLoop::Tick` 수로 나눈 **프레임당 평균 작업량**이다. 분모는 각각 631회와 258회다. 경계에 걸친 이벤트가 포함되므로 프레임 시작 시각으로 집계한 FPS 표의 프레임 수와 약간 다르다.

| 대상과 측정 경로 | 2:10~2:30 | 2:50~3:10 | 해석 |
|---|---:|---:|---|
| Ellie 헤어 `PA_Ellie_Hair` · Foreground Worker | 3.46ms | 7.74ms | 헤어 처리의 반복 비용이 증가 |
| 캐릭터 이동 `UCharacterMovementComponent_TickComponent` · GameThread | 6.90ms | 10.67ms | 전체 캐릭터 합산이며 특정 액터 비용은 아님 |
| Walker 메시 `SK_Walker_Base` · GameThread | 2.38ms | 3.12ms | 여러 Walker가 공유하는 메시 처리 합산 |
| `Cable` · Foreground Worker | 1.51ms | 1.90ms | 소유 액터가 구분되지 않은 반복 처리 |
| `ProceduralRig` · GameThread | 1.30ms | 1.09ms | 비교 구간에서 증가하지 않음 |
| 소총 Walker `ABP_AssaultRifleWalker_C` · GameThread | 0.53ms | 0.60ms | AnimBP 실행 비용의 일부 |
| 검 Walker `ABP_SwordEnemy_C` · GameThread | 0.37ms | 0.42ms | AnimBP 실행 비용의 일부 |
| Muriel 날개 `BP_EllieWing_Muriel_C` · GameThread | 0.015ms | 0.031ms | 로딩 제외 시 이 BP 스코프의 반복 비용은 작음 |

각 행은 액터 전체 비용이 아니다. Foreground Worker 수치는 해당 작업자 그룹에서 관측된 부분이며 다른 스레드까지 합친 총량이 아니다. Inclusive 시간에는 하위 작업이 들어가고 스레드가 병렬 실행되므로 행들을 더해 프레임 시간을 계산하지 않는다. CPU 스코프 경과 시간에는 스케줄링·내부 대기가 포함될 수 있다.

### 액터와 컴포넌트 연결

- **Ellie 헤어:** 세부 이벤트에서 `EllieHair → PA_Ellie_Hair`를 확인했다. 현재 외형 소스도 `EllieHair`를 헤어 파츠로 사용한다. CPU 반복 비용의 우선 확인 대상이다.
- **Walker 계열:** `SK_Walker_Base` 아래에서 소총·검 Walker AnimBP가 실행되는 것을 확인했다. 개별 적 인스턴스 수나 한 개체의 비용은 이 합산 통계로 산출하지 않는다.
- **Cable:** `FActorComponentTickFunction::ExecuteTick → Cable`을 확인했다. 현재 `ATerSplineActor::AddCable`에도 UCableComponent 생성 경로가 있지만 이번 트레이스의 케이블 소유자를 모두 이 액터로 확정할 수는 없다.
- **ProceduralRig:** 컴포넌트 Tick 아래에서 실행되며 소유 액터는 미확인이다.
- **Muriel 날개:** BP 스코프 자체의 비용이 작다는 뜻이며, 날개 메시·애니메이션·GPU 렌더 비용까지 작다는 의미는 아니다.

## 로드 이후 GPU 처리

GPU 항목 전체를 큐별 이벤트로 비교했다. 아래 기본 단위는 **호출당 평균 경과 시간**이며, 여러 번 호출되는 ParallelDraw만 **해당 큐의 구간 누적 시간을 프레임 수로 나눈 값**을 사용한다. 서로 다른 큐와 중첩 스코프의 값을 더해 전체 GPU 프레임 시간을 계산하지 않는다.

| GPU 작업 | 큐와 집계 기준 | 2:10~2:30 | 2:50~3:10 | 해석 |
|---|---|---:|---:|---|
| `GPUSkinCache_UpdateSkinningBatches` | Graphics · 호출당 | 0.83ms | 41.69ms | 가장 큰 증가 지점 |
| Temporal Super Resolution | Compute · 호출당 | 13.16ms | 20.32ms | 업스케일링 구간 증가 |
| Temporal Super Resolution | Graphics · 호출당 | 0.64ms | 0.82ms | 같은 이름이지만 Compute와 분리해서 해석 |
| Contrast Adaptive Shading | Compute · 호출당 | 3.13ms | 5.18ms | 대비 기반 VRS 이미지 처리 구간 증가 |
| `Nanite::BasePass` | Graphics · 호출당 | 4.66ms | 3.24ms | 비교 구간에서 감소 |
| `ParallelDraw` | Graphics · 프레임당 누적 | 9.79ms | 17.01ms | 여러 패스의 병렬 드로 이벤트 합산 증가 |
| `Batched` | Graphics · 호출당 | 1.74ms | 0.59ms | 확인한 세부 구간에서는 가상 섀도맵 배치 처리 |

이전 TSR 수치인 6.89ms와 10.57ms는 Graphics와 Compute의 이벤트를 섞은 호출 평균이었다. 위 표는 큐별 Timing Events를 다시 집계한 값이며 프레임 비용 판단에는 이 구분을 사용한다. 나머지 패스도 이벤트 시작 시각 기준으로 구간을 선택했고, 경계 이벤트 처리에 따라 기존 Timer Statistics 값과 작은 차이가 있다.

Skin Cache 값은 Graphics 큐 이벤트의 시작 시각으로 구간을 선택한 집계다. 같은 구간의 Insights 집계 CSV는 경계 이벤트를 포함하여 41.62ms를 반환한다.

| 구간 | Skin Cache 평균 경과 시간 |
|---|---:|
| 1:50~2:10 | 0.60ms |
| 2:10~2:30 | 0.83ms |
| 2:30~2:50 | 22.37ms |
| 2:50~3:10 | 41.69ms |
| 3:10~3:30 | 33.97ms |

Skin Cache는 스켈레탈 메시 변형 처리다. 기본 CSV에는 메시 메타데이터가 빠져 있지만 Insights 화면의 이벤트 세부 정보에서는 메시 이름을 확인할 수 있다. 아래에 해당 정보를 추가했다. TSR과 Contrast Adaptive Shading은 화면 전체 처리여서 액터별 비용으로 직접 나눌 수 없다.

GPU 스코프에는 큐 동기화와 대기가 포함될 수 있다. 타임스탬프 경고도 기록돼 있으므로 41.69ms 전체를 순수 셰이더 연산 시간 또는 최적화로 제거 가능한 시간으로 간주하지 않는다.

### GPU 항목 전체의 액터 연결 여부

| 항목 | 확인한 세부 정보 | 액터별 기여도 판단 |
|---|---|---|
| Skin Cache | `SkinCacheDispatch`에 메시 이름·LOD·Chunk·처리 정점 수가 있음 | 메시별 표본 기여도를 아래 표에서 제시. 월드 액터 인스턴스는 미확인 |
| TSR | 화면 표본의 설정은 `sg.AntiAliasingQuality=1`, 입력 1364×709 → 출력 1920×998. 이벤트에는 액터 식별자가 없음 | 화면 단위 업스케일링이므로 이번 트레이스에서 액터별 ms나 비율 산출 불가 |
| Contrast Adaptive Shading | `PrepareImageBasedVRS → ContrastAdaptiveShading`. 이벤트에 액터·메시 필드가 없음 | 화면의 대비를 이용한 VRS 이미지 생성·재투영 처리. 액터별 GPU 시간으로 분리 불가 |
| Nanite BasePass | `BasePass → NaniteBasePass → Nanite::BasePass → Nanite::ShadeBinning`. 확인한 기록에 메시·액터·머티리얼별 하위 이벤트가 없음 | 여러 Nanite 대상의 재질 셰이딩이 묶여 있어 이번 기록으로 액터별 배분 불가 |
| ParallelDraw | 메타데이터는 드로 작업의 Index와 Num. 실제 화면 표본에서도 1과 4처럼 작업 분할 정보만 확인됨 | 어느 렌더 패스에 속하는지는 구분 가능하지만 액터별 기여율은 산출 불가 |
| Batched | 세부 이벤트가 `RenderVirtualShadowMaps → Batched` 아래에 있음 | 그림자 대상들이 배치 처리되며 확인한 이벤트에는 액터 식별 정보가 없음 |

TSR과 VRS는 화면 전체 입력을 처리하므로 액터 수로 비용을 나누는 방식은 적절하지 않다. 특정 액터가 이 패스의 시간에 미치는 영향은 같은 카메라·해상도·설정에서 그 액터의 표시 여부만 바꾼 비교 측정이 필요하다. 이번 분석에서는 그런 비교 실행을 하지 않았다.

Nanite BasePass는 로컬 엔진 구현상 셰이딩 명령과 머티리얼 파이프라인을 모아서 처리한다. 구현에는 조건부 머티리얼 드로 이벤트 경로가 있지만, 확인한 트레이스 구간에는 해당 이름들이 없어 현재 액터나 머티리얼별 비용을 복원하지 않는다. 머티리얼 이벤트가 있어도 공유 머티리얼의 시간은 단일 액터 비용과 같지 않다.

### ParallelDraw와 Batched의 실행 경로

2:54~2:54.3과 겹치는 세부 이벤트를 부모 스코프로 묶으면 다음과 같다. 경계에 걸친 이벤트의 전체 시간이 포함되며 구간 평균이나 전투 전체 비율은 아니다.

| 이벤트와 부모 패스 | 확인한 이벤트 수 | 누적 경과 시간 |
|---|---:|---:|
| ParallelDraw · BasePass | 27 | 50.89ms |
| ParallelDraw · RenderVelocities | 4 | 12.16ms |
| ParallelDraw · RenderTranslucency | 15 | 1.02ms |
| ParallelDraw · PrePass | 18 | 0.14ms |
| ParallelDraw · DeferredDecals | 9 | 0.10ms |
| Batched · RenderVirtualShadowMaps | 5 | 0.86ms |

따라서 ParallelDraw를 하나의 액터나 하나의 렌더 기능으로 간주하지 않는다. 이 표본에서는 BasePass와 속도 버퍼 패스의 기여가 크다. 또한 Nanite BasePass 시간이 감소했다고 해서 일반 메시 BasePass나 다른 렌더 비용까지 감소한 것은 아니다.

## GPU 액터와 메시별 기여도 표본

**2:53.951424~2:53.989086의 Graphics 큐 Skin Cache 구간 37.6627ms**에서 Insights의 `SkinCacheDispatch` 메타데이터를 확인했다. GPU Frame 표시 번호는 2040이며 프레임 경과 시간은 약 64.04ms다. 다음 비율의 분모는 전체 GPU 프레임이 아닌 **이 Skin Cache 구간**이다.

| 액터 계열 또는 연결 후보 | 확인된 메시 | 확인한 이벤트 시간 | Skin Cache 내 확인분 | 해석 |
|---|---|---:|---:|---|
| OracleGate 계열 · `BP_OracleGate_Assembly` 연결 후보 | `SK_OracleGate_Assembly` | 8.7450ms · 1개 이벤트 | 23.2% | 큰 단일 이벤트. LOD 0, Chunk 0, Vert 602,304 |
| MULE 계열 · `BP_MuleCarrier` 연결 후보 | `SK_MULE_Reviewed` | 6.8188 + 2.0521 = 8.8709ms · 2개 이벤트 | 최소 23.6% | Chunk 0과 2에서 확인한 부분 합계. 메시 전체 합계는 아님 |
| Ellie 몸통 | `SKM_Ellie_Torso` | 1.4511ms · 1개 이벤트 | 최소 3.9% | LOD 0, Chunk 0, Vert 24,214 |
| Ellie 머리 | `SKM_Ellie_Head` | 0.4547ms · 1개 이벤트 | 최소 1.2% | LOD 0, Chunk 0, Vert 27,447 |
| Walker 계열 | `SK_Walker_Base` | 0.4782ms · 1개 이벤트 | 최소 1.3% | LOD 0, Chunk 0, Vert 33,651. 다른 Walker 이벤트는 포함하지 않음 |

OracleGate와 MULE의 확인분만 합쳐도 해당 Skin Cache 구간의 **약 46.8%**다. CPU에서 헤어 비용이 크게 보였다는 사실과 별개로, GPU에서는 게이트와 MULE을 우선 확인 대상에 포함해야 한다. 헤어·날개를 포함해 확인하지 않은 이벤트의 기여도를 0으로 간주하지 않는다.

MULE의 두 이벤트는 각각 LOD 0의 Chunk 0과 2이며 Vert 값은 93,523과 59,814다. Vert는 각 dispatch의 처리 정점 수이며 고유 메시 정점 수나 액터 전체 정점 수가 아니다.

메시 이름과 관련 BP 에셋은 현재 체크아웃에 존재하며 두 BP 바이너리에서도 해당 메시 이름 참조를 확인했다. 이 확인은 연결 후보를 뒷받침하지만, 트레이스의 정확한 월드 액터 인스턴스와 메시 컴포넌트 소유자를 확정하는 Blueprint 구조 검사는 아니다.

- OracleGate 메시: `Content/MapAssets/EliHouse/NUX/OracleGateAssembly/SK_OracleGate_Assembly.uasset`
- OracleGate BP: `Content/MapAssets/EliHouse/NUX/OracleGateAssembly/BP_OracleGate_Assembly.uasset`
- MULE 메시: `Content/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.uasset`
- MULE BP: `Content/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.uasset`

### 표본 이벤트 대조 위치

메시 이름은 Insights 화면의 메타데이터에서 읽고, 시각과 시간은 `skin_events.csv`의 같은 프레임 이벤트와 대조했다. 기본 CSV 자체에는 메시 이름이 없다.

| 메시 | 이벤트 시작 시각 초 | 이벤트 경과 시간 ms |
|---|---:|---:|
| `SK_OracleGate_Assembly` | 173.951424 | 8.7450 |
| `SK_MULE_Reviewed` Chunk 0 | 173.964203 | 6.8188 |
| `SK_MULE_Reviewed` Chunk 2 | 173.973580 | 2.0521 |
| `SK_Walker_Base` | 173.977958 | 0.4782 |
| `SKM_Ellie_Torso` | 173.981697 | 1.4511 |
| `SKM_Ellie_Head` | 173.986300 | 0.4547 |

이 표본은 전투 중 반복 처리의 실측 예이며 로딩 이벤트가 아니다. 전체 구간의 액터별 GPU 순위나 평균 기여율을 산출한 결과는 아니다. 측정된 GPU 이벤트 경과 시간에 동기화 지연이 포함될 가능성도 동일하게 적용한다.

## GPU 지연과 CPU 대기 연결

2:50~3:10의 RenderThread `WaitForVisibilityTasks` 평균은 58.76ms로, 2:10~2:30의 8.79ms보다 길다. 세부 이벤트에는 실제 GPU 가림 판정 결과를 기다리는 `GPUBound_WaitingForGPUForOcclusionQueries_SeeGPUTrack`도 있다.

2:54 부근의 한 예에서는 다음 이벤트가 겹친다.

| 이벤트 | 경과 시간 |
|---|---:|
| GPU Skin Cache | 41.51ms |
| GPU 가림 판정 결과 대기 | 56.24ms |
| RenderThread 가시성 작업 대기 | 56.77ms |
| GameThread 작업 대기 | 39.20ms |

이 겹침은 GPU 결과 지연이 렌더 작업과 GameThread 대기로 이어지는 해석을 뒷받침한다. 위 시간은 합산하지 않으며, 기다린 시간을 별도의 CPU 연산 부하로 분류하지 않는다.

## 후속 확인 우선순위

1. **OracleGate와 MULE의 GPU Skin Cache:** 같은 장면의 여러 프레임에서 두 메시의 모든 dispatch를 집계하고 실제 소유 액터를 확인한다. 표본에서 큰 이벤트가 확인된 LOD 0의 정점·스키닝 설정을 우선 비교한다. 단일 표본 비율을 전투 전체 기여율로 확대하지 않는다.
2. **Ellie 헤어 CPU 처리:** 동일한 전투 조건에서 헤어 처리 활성 여부를 바꿔 CPU 스코프와 프레임 시간을 비교한다. CPU 헤어 비용 증가만으로 GPU Skin Cache 증가도 헤어 때문이라고 결론 내리지 않는다.
3. **Walker 메시와 이동 처리:** 활성 개체 수를 함께 기록해 개체 증가와 개체당 비용 증가를 구분한다.
4. **Cable 소유자:** 비용이 잡힌 컴포넌트의 실제 액터와 활성 개수를 확인한 뒤 반복 처리 필요성을 판단한다.
5. **TSR과 VRS:** 동일 카메라·입출력 해상도·품질에서 Compute 큐의 해당 패스를 비교한다. 화면 표본의 TSR 해상도만으로 두 비교 구간의 설정이 같았다고 가정하지 않는다.
6. **Nanite와 일반 드로:** 다음 캡처에서 필요한 머티리얼·드로 상세 이벤트를 확보하고 BasePass·속도 버퍼·섀도맵을 구분한다. 현재 기록에서 액터별 기여율이 없는 항목을 0으로 처리하지 않는다.

## 측정 자료

자료는 로컬 `Saved/Profiling/InsightsReview_20261203_172431`에 있다. Saved 정리 시 삭제될 수 있으며 이 문서와 함께 버전 관리된 자료는 아니다.

- [Game Frame 내보내기](../../Saved/Profiling/InsightsReview_20261203_172431/frames.csv)
- [기준 구간 GameThread](../../Saved/Profiling/InsightsReview_20261203_172431/baseline_game.csv), [Foreground Worker](../../Saved/Profiling/InsightsReview_20261203_172431/baseline_workers.csv), [GPU](../../Saved/Profiling/InsightsReview_20261203_172431/baseline_gpu.csv)
- [저프레임 구간 GameThread](../../Saved/Profiling/InsightsReview_20261203_172431/slow_game.csv), [Foreground Worker](../../Saved/Profiling/InsightsReview_20261203_172431/slow_workers.csv), [GPU](../../Saved/Profiling/InsightsReview_20261203_172431/slow_gpu.csv)
- [저프레임 구간 세부 이벤트](../../Saved/Profiling/InsightsReview_20261203_172431/slow_events.csv), [GPU Skin Cache 이벤트](../../Saved/Profiling/InsightsReview_20261203_172431/skin_events.csv)
- [GPU 패스 큐별 이벤트](../../Saved/Profiling/InsightsReview_20261203_172431/gpu_passes.csv), [GPU 패스 비교 집계](../../Saved/Profiling/InsightsReview_20261203_172431/gpu_pass_comparison.csv)

Insights의 Timer Statistics 내보내기는 CPU 스레드 필터를 지정해도 GPU 항목을 함께 포함한다. CPU 표는 해당 CPU 스코프만 선택하고, GPU 표는 GPU 집계와 큐별 Timing Events로 구분했다. 코드·에셋 수정, 빌드, 최적화 적용 전후 검증은 수행하지 않았다.
