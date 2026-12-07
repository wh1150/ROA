# CPU 프로파일링 결과 — 트레이스 `20261208_034848`

> 분석일: 2026-12-08 · 코드 수정 없음 (분석만)

## 요약

- **평소 프레임은 30~45ms(22~33fps)이고, 전투 구간에서는 게임스레드가 병목입니다.**
- 게임스레드 비용의 약 1/3은 **에디터 Slate 비용**(약 15ms)이라 PIE라서 생긴 몫입니다. 실제 게임 비용을 확정하려면 Standalone으로 다시 측정해야 합니다.
- 게임 쪽 상위 비용은 **Mule 컨트롤 릭(3.4ms)**, **FluidNinjaLive(3~4ms)**, 적 약 93마리의 이동과 애니메이션(약 6ms)입니다.
- 스파이크는 **WP 셀 로드 때 집 BP의 Construction Script 재실행**(96회, 합계 9.7초)과 **휴식 후 적 일괄 리스폰(966ms)** 이 가장 큽니다.

---

## 1. 측정 정보

| 항목 | 값 |
|---|---|
| 트레이스 | `%LOCALAPPDATA%\UnrealEngine\Common\UnrealTrace\Store\001\20261208_034848.utrace` (255MB) |
| 환경 | UE 5.8 에디터 **PIE**, M1_OldCity |
| 길이 | 약 101초, 게임 프레임 2028개 |
| 분석 방법 | `UnrealInsights.exe`를 헤드리스로 실행해 CSV로 내보낸 뒤 파이썬으로 집계 |

> NarshaMCP `ue_analyze_insights`는 이 트레이스에서 프레임을 50ms 고정값으로 추정하는 등 결과가 틀려서 사용하지 않았습니다.

## 2. 프레임 시간

| 중간값 | p95 | p99 | 70ms 넘는 프레임 |
|---|---|---|---|
| 44ms | 87ms | 130ms | 210개 |

### 구간별 병목

| 구간 | 상황 | 평균 프레임 | 병목 |
|---|---|---|---|
| **A** 3596~3631s | 맵 진입, WP 스트리밍 | 61ms | 게임스레드 (스트리밍 12.5ms + 월드 틱 18ms) |
| **B** 3631~3651s | 적 적음 | 34ms | **GPU** 약 31ms (게임스레드는 여유 있음) |
| **C** 3651~3692s | 걷는 적 약 93마리 + Mule + 드론 | 45ms | **게임스레드** (대기 시간이 거의 없음) |

---

## 3. 평소 프레임의 게임스레드 구성 (C 구간, 약 42ms/프레임)

```
게임스레드 약 42ms
├─ 에디터 쪽, 약 15ms   ← Standalone에서는 대부분 사라질 것으로 예상
│   ├─ Slate Prepass ................. 6.1ms
│   ├─ Slate Paint ................... 5.1ms   (우리 HUD Paint는 이 중 약 0.6ms)
│   ├─ ProcessLocalPlayerSlateOperations 3.6ms (위젯 트리 전체 탐색, 에디터 UI가 클수록 느림)
│   ├─ UMassEntityEditorSubsystem .... 약 2ms
│   └─ 셰이더 컴파일 결과 처리 ....... 일시적
└─ 월드 틱, 약 19ms
    ├─ Mule ProceduralRig ............ 3.4ms
    ├─ FluidNinjaLive ................ 3~4ms
    ├─ 적 CharacterMovement .......... 3.2ms
    ├─ 스켈레탈 메시 틱 + 애님 마무리 . 약 3ms
    ├─ Cable 컴포넌트(약 80개) ........ 0.5ms
    ├─ Ultra Dynamic Sky ............. 0.5ms
    └─ 컴패니언 Awareness 오버랩 ..... 0.3ms (A 구간에서는 1.3ms)
```

### 게임 쪽 핫스팟 상세

| # | 항목 | ms/프레임 | 위치 | 내용 |
|---|---|---|---|---|
| 1 | **Mule 컨트롤 릭** | **3.4** | [TerMuleControlRigComponent.cpp](../../Source/TerEnemy/Animation/TerMuleControlRigComponent.cpp), [TerMuleCarrier.cpp](../../Source/TerEnemy/Character/TerMuleCarrier.cpp) `UpdateRigPresentation` | 릭 평가 1회에 약 2.4ms, `UpdateRigPresentation` 0.5ms. 불도저 동작 중에는 60Hz 서브스텝 때문에 한 프레임에 여러 번 평가되고, 최대 7.6ms까지 나옴 |
| 2 | **FluidNinjaLive** | **3~4** | `BP_DroneCarrierSphere`의 유체 컴포넌트 3개 (`FluidGroundExhaust` 등) | 컴포넌트 틱 1.2ms, Niagara 콜백 `ReceiveParticleData`의 BP 처리 1.5ms(프레임당 7.5회), VectorVM |
| 3 | 적 CharacterMovement | 3.2 | 걷는 적 약 93마리 | 한 마리당은 싼 편이지만 숫자 때문에 커짐 |
| 4 | 스켈레탈 메시 틱 / 애님 | 약 3 | `SK_Walker_Base` 93개 | `CompleteParallelAnimationEvaluation` 1.5ms 포함 |
| 5 | 컴패니언 Awareness | 0.3~1.3 | [TerCompanion.cpp:38](../../Source/TerGame/Suget/TerCompanion.cpp) | 반경 20m 구가 **WorldStatic과 WorldDynamic 전체**와 오버랩함. 건물이 많은 곳에서 움직일 때마다 오버랩 갱신이 비쌈 |

---

## 4. 스파이크 분류 (70ms 넘는 프레임 210개)

| 원인 | 횟수 | 합계 | 최대 | 비고 |
|---|---|---|---|---|
| **WP 셀 로드 때 Construction Script 재실행** | 96 | **9.7s** | 257ms | PIE에서만 생기는지 확인 필요 |
| 셰이더 컴파일 처리 | 39 | 3.4s | 119ms | 에디터, 일시적 |
| **휴식 후 적 일괄 리스폰** | 1 | — | **966ms** | `UTerGameplayAbility_Rest::HandleMontageCompleted` |
| 적 대량 스폰과 GC가 같은 프레임에 겹침 | 1 | — | 937ms | GC 248ms 포함 |
| 타이머 안의 TerSplineActor | 1 | — | 191ms | |
| 타이머 안의 BP_PowerLine_Random | 1 | — | 120ms | |
| 시퀀스 종료 때 Niagara 액터 정리 | 2 | — | 73ms | `HandleSequenceFinished` |
| 에디터 창 이벤트 / PIE 종료 | 2 | — | 1810 / 4155ms | 게임과 무관 |

### 4-1. Construction Script 재실행 (`AActor::RerunConstructionScripts`)

- 재실행되는 액터 하나에 **SM 컴포넌트가 120~170개** 붙어 있습니다(`SM_Wall_Basic_01` 50~80개 등).
- 컴포넌트 이름으로 찾아보면 아래 집 BP로 보입니다.
  - `Content/Ter/Map/M1_OldCity/Shanty/Houses/BP_Slum_Combine_1~9`
  - `Content/Ter/Map/M1_OldCity/Shanty/Houses/BP_Slum_Eli_House`
- 비용 대부분은 스크립트 실행 자체(`UserConstructionScript`는 미미함)가 아니라 **컴포넌트 재등록과 물리 상태 생성/파괴**입니다.
- 쿠킹 빌드에서는 재실행되지 않을 가능성이 큽니다. 다만 컴포넌트 수가 많은 건 그대로라, 셀이 로드될 때의 등록 비용은 남습니다.

### 4-2. 휴식 리스폰 966ms

한 프레임에서 아래 작업이 전부 일어났습니다.

| 작업 | 비용 |
|---|---|
| 적 액터 생성/파괴 (SwordWalker 102, AssaultRifleWalker 90, Spear, Armor 등) | 수백 ms |
| `FStateTreeExecutionContext::Start` 98회 | 74ms |
| `CreatePhysicsState` 2795회 | 59ms |
| AI 컨트롤러 생성 | 약 130ms |
| `BP_DroneCarrierSphere` 3개 (NinjaLive 포함) | 66ms |
| Mass 옵저버 (`OnPreEntityDestroyed` 2655회 등) | 약 50ms |

화면이 가려진 Covering 단계에서 일어나서 체감은 덜하지만, 1초 동안 멈추는 건 마찬가지입니다.

---

## 5. 개선 후보 (아직 측정 전인 정적 추정)

| 우선순위 | 대상 | 방향 | 예상 효과 |
|---|---|---|---|
| ★★★ | **Mule 릭** | 릭 그래프 내부 프로파일링(지면 IK 트레이스 등), 불도저 서브스텝 횟수에 상한 두기 | 최대 약 3ms/프레임 |
| ★★★ | **FluidNinjaLive** | 화면 밖이나 멀리 있을 때 틱 끄기, 컴포넌트 수 줄이기, `ReceiveParticleData` BP 처리 줄이기 | 최대 약 3ms/프레임 |
| ★★☆ | **적 스폰/리스폰** | 여러 프레임에 나눠 스폰하기, GC가 스폰 프레임과 겹치지 않게 하기 | 1초 스파이크를 여러 프레임으로 분산 |
| ★★☆ | **BP_Slum 집** | Packed Level Actor 또는 ISM으로 합치기 | 셀 로드 스파이크 감소 |
| ★☆☆ | **컴패니언 Awareness** | 관심 대상(`UTerCompanionInterestComponent`) 전용 콜리전 채널을 쓰거나 주기적으로 쿼리하기 | 0.3~1.3ms/프레임 |
| ★☆☆ | 적 수 | 먼 적은 틱 간격이나 애님 업데이트 빈도 낮추기(URO, Significance) | 이동·애님 약 6ms의 일부 |

---

## 6. 한계와 다음 측정

**한계**
- 에디터 비용과 게임 비용은 이름을 보고 추정해서 나눈 것입니다. Slate 위젯 수 카운터가 기록되지 않아(값이 0) 수치로 확인하지는 못했습니다.
- GPU 패스별 타이밍이 대부분 이름 없는 구간이라, B 구간의 GPU 병목이 어느 패스에 있는지는 밝히지 못했습니다.
- 개선 후보의 효과는 측정하지 않았습니다.

**다음 측정 권장**
1. **Standalone(`-game`)** 으로 실행하고, 셰이더 컴파일이 끝난 뒤에 찍기
2. 채널: `-trace=default,gpu` (GPU 세부 패스가 필요하면 `r.GPUStatsEnabled 1`)
3. 시나리오를 나눠 찍기: ① 맵 진입·스트리밍 ② 전투(적 다수 + Mule + 드론) ③ 휴식 리스폰

---

## 부록: 분석 방법 재현

```powershell
# cmd.rsp에 내보낼 명령을 적고 헤드리스로 실행
& "E:\DevEngine\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealInsights.exe" `
  -OpenTraceFile="<trace>.utrace" -ExecOnAnalysisCompleteCmd="@=<cmd.rsp>" -NoUI -AutoQuit
```

`cmd.rsp` 예시:
```
TimingInsights.ExportTimerStatistics stats_game.csv -threads=GameThread
TimingInsights.ExportTimingEvents gt_all.csv -threads=GameThread -columns=ThreadId,TimerName,StartTime,Duration,Depth
TimingInsights.ExportTimingEvents ev.csv -threads=GameThread -startTime=3670 -endTime=3675 -columns=ThreadId,TimerName,StartTime,Duration,Depth
```
