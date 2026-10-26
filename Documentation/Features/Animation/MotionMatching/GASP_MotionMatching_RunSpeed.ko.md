# GASP 모션 매칭과 Run 속도 맞추기

> 이동속도를 GASP 기본값보다 빠르게 바꿨더니 Run 중에 Sprint 같은 모션이 나온다.
> 이 문서는 **왜 그런지(개념)**와 **최종 적용한 보정 방식**을 정리한다.

**조절은 `DA_PlayerMovmentProfile` → Anim Speed Match의 값 3개로 한다.** (5장)

---

## 1. 모션 매칭 개념

### 상태 머신과의 차이

| 방식 | 애니메이션을 고르는 기준 |
|---|---|
| 상태 머신 (기존) | 사람이 정한 규칙. "Run 상태면 Run 루프 재생" |
| **모션 매칭 (GASP)** | 데이터 비교. "지금 캐릭터 움직임과 **가장 비슷한 프레임**을 찾아서 재생" |

모션 매칭은 애니메이션 이름이나 Gait를 보고 고르지 않는다. **숫자(속도·방향·발 위치)가 가장 비슷한 프레임**을 고른다.

### 동작 순서

```
① 캐릭터 이동(CMC)  →  ② 앞으로의 궤적 예측  →  ③ DB에서 비슷한 프레임 검색  →  ④ 재생
   (750cm/s로 이동)       ("1초 뒤 7.5m 앞")        (비용이 가장 낮은 프레임)
```

| 용어 | 뜻 |
|---|---|
| **궤적 (Trajectory)** | 캐릭터의 과거와 예측된 미래 위치. 속도 정보가 여기에 담긴다 |
| **쿼리 (Query)** | 지금 캐릭터 상태를 숫자로 만든 검색 조건 |
| **데이터베이스 (PSD_...)** | 검색 대상 애니메이션 묶음. Gait별로 나뉜다 (Run Loops, Run Starts...) |
| **비용 (Cost)** | 쿼리와 프레임의 차이. 낮을수록 비슷함 |
| **Chooser** | 지금 상태(Gait 등)에 맞는 DB를 고르는 단계 |

> 핵심: **Chooser가 "Run DB"를 골라도, 그 안에서 어떤 프레임이 선택될지는 속도 비교로 정해진다.**

### 관련 노드 (`SandboxCharacter_CMC_ABP`)

| 노드 | 역할 |
|---|---|
| **Pose History** | 궤적을 모아 쿼리를 만든다. `Trajectory Speed Multiplier`로 쿼리 속도를 조절할 수 있다 |
| **Motion Matching** | DB 검색, 재생, 블렌드. `PlayRate` 범위와 `Play Rate Multiplier`로 재생 속도를 조절한다 |
| Foot Placement / Leg IK | 재생된 포즈의 발을 바닥에 고정한다 |

---

## 2. 문제 원인

### 속도 비교

| | 속도 (cm/s) |
|---|---|
| 내 Run 설정 | **750** |
| `M_Neutral_Run_Loop_F` | 500 |
| `M_Neutral_Transition_Sprint_to_Run_Rfoot` (Run DB에 포함) | **시작 0.5초 700** → 이후 500으로 감속 |

- 쿼리는 750이고, Run DB에서 가장 가까운 건 **Sprint→Run 전환 모션의 시작부(700)**다.
- 그래서 Gait는 Run인데 **Sprint 같은 모션**이 선택된다.
- 속도를 낮추면 다른 모션이 나오는 것도 같은 이유다.

### PlayRate 범위로 안 되는 이유

- MM 노드의 `PlayRate`는 (0.85, 1.15)다. 선택된 모션을 최대 15% 빠르게 재생해 속도를 맞춘다.
- 하지만 이건 **선택이 끝난 뒤** 적용된다. 검색 때는 원래 속도로 비교한다.
- 그리고 750 / 500 = 1.5배라서 15%로는 부족하다.

---

## 3. 왜 보폭(Stride Warping)만으로는 안 되나

Stride Warping = 재생 중인 포즈의 **발을 더 멀리 뻗게** 해서 보폭을 늘리는 노드.

| 한계 | 설명 |
|---|---|
| 선택은 못 바꿈 | 이미 선택된 포즈를 변형할 뿐. Sprint 같은 모션이 선택되는 문제는 그대로 |
| 다리 길이 제한 | `Run_Loop_F` 기준 측정: 1.15배는 거의 가능, **1.5배는 프레임의 30%에서 발이 닿지 않음** → 미끄러짐 |

`Run_Loop_F`에서 발을 S배 늘렸을 때 다리 길이(81.6cm)를 넘는 프레임 수 (골반 10cm 낮춤 포함, 근사):

| 배율 | 닿지 않는 프레임 |
|---|---|
| 1.15 | 2 / 120 |
| 1.25 | 18 / 120 |
| 1.5 | 36 / 120 |

---

## 4. 해결 구조

> **선택은 쿼리 스케일로, 미끄러짐은 보폭 + 재생 속도로.**

```
SpeedRatio = 설정 이동속도 / GASP 원본 속도
Stride     = min(SpeedRatio, MaxStrideScale)
PlayRate   = min(SpeedRatio / Stride, MaxPlayRateMultiplier)
Query      = 1 / SpeedRatio
```

| 값 | 넣는 곳 | 효과 |
|---|---|---|
| **Query** | Pose History `Trajectory Speed Multiplier` | 750을 500처럼 보이게 → Run 모션 선택. **Sprint처럼 보이는 문제 해결** |
| **Stride** | Stride Warping `Stride Scale` | 다리 한계 안에서 보폭 확대 |
| **PlayRate** | Motion Matching `Play Rate Multiplier` | 남은 차이를 다리 템포로 |

- Stride × PlayRate = SpeedRatio이면 발이 미끄러지지 않는다.
- PlayRate가 상한에 걸리면 모자란 만큼 **발이 미끄러진다.** 너무 빠른 템포와 미끄러짐 중 무엇을 우선할지 상한으로 고른다.
- 모든 Gait(Walk/Run/Sprint/Crouch)와 방향(전진/측면/후진)에 같은 규칙을 적용한다.
- 설정 속도가 원본보다 느리면 보폭은 1, 재생 속도로만 늦춘다.

### 비유

- Query: 검색할 때 "나 500으로 뛰고 있어"라고 말해서 **Run 모션을 고르게** 한다.
- Stride, PlayRate: 고른 모션을 **조금 크게, 조금 빨리** 뛰게 해서 실제 속도에 맞춘다.

### 예시 (Run 전진 750, Run 측면·후진 700/600, Sprint 1000, 기본 설정)

| 경우 | Ratio | Stride | PlayRate | 미끄러짐 |
|---|---|---|---|---|
| Run 전진 | 1.5 | 1.15 | 1.30 | 거의 없음 |
| Run 측면·후진 | 2.0 | 1.15 | 1.30 (상한) | 약 25% |
| Sprint | 1.43 | 1.15 | 1.24 | 없음 |
| Walk, Crouch | 1.0 | 1.0 | 1.0 | 없음 |

---

## 5. 조절 방법

`DA_PlayerMovmentProfile` → **Anim Speed Match**

| 항목 | 기본값 | 의미 |
|---|---|---|
| `MaxStrideScale` | 1.15 | 보폭 최대 배율 (1.0~1.3). 올리면 템포↓ 다리 벌어짐↑. 1.2 넘으면 다리가 닿지 않는 프레임이 늘어남 |
| `MaxPlayRateMultiplier` | 1.3 | 재생 속도 상한. 올리면 미끄러짐↓ 템포↑. 0이면 제한 없음 |
| `AnimSpeedMatchInterpSpeed` | 8 | Gait·방향이 바뀔 때 보정값이 따라가는 속도. 0이면 즉시 |

- **Preview** (읽기 전용): 위 값을 바꾸면 Run 전진/측면/후진, Sprint, Walk, Crouch별 보정 수치가 바로 갱신된다.
- **PIE 중 현재 값**: 플레이어 CharacterMovement 디테일 → `Anim Speed Match`.
- 증상별 조절

| 증상 | 조절 |
|---|---|
| 다리 템포가 너무 빠름 | `MaxPlayRateMultiplier`↓ 또는 `MaxStrideScale`↑ |
| 발이 미끄러짐 | `MaxPlayRateMultiplier`↑ |
| 다리가 너무 벌어짐 | `MaxStrideScale`↓ |
| 방향 전환 때 템포가 튐 | `AnimSpeedMatchInterpSpeed`↓ |

---

## 6. 구현 내용

### C++

| 파일 | 내용 |
|---|---|
| `Player/Data/TerAnimSpeedMatch.h/.cpp` | `FTerAnimSpeedMatch` (SpeedRatio, QuerySpeedMultiplier, PlayRateMultiplier, StrideScale, StrideDirection), Preview 행 구조체 |
| `Player/Data/TerCharacterMovementProfile` | 조절값 3개, Preview, `CalculateAnimSpeedMatch()`. GASP 원본 속도는 C++ 상수 (Walk 200/180/150, Run 500/350/300, Sprint 700, Crouch 225/200/180) |
| `Player/Component/TerCharacterMovementComponent` | 현재 Gait·방향의 목표 속도(`GetMaxSpeed()`, 이동 보정 포함)로 목표 보정값 계산 → 매 틱 보간. 이동 방향을 애니메이션 메시 컴포넌트 공간으로 변환해 StrideDirection으로 전달 (정지 시 마지막 방향 유지). 대시 중에는 보정 없음. `GetAnimSpeedMatch()` (Thread Safe) |

- 원본 속도는 각 애니메이션의 root 이동량 / 길이로 측정한 값이다 (Walk_Loop_F 200, Run_Loop_F 500, Sprint_Loop_F 700).

### ABP (`SandboxCharacter_CMC_ABP`)

```
Update_PropertiesFromCharacter
  └ (기존 CharacterProperties 저장 후) GetComponentByClass(TerCharacterMovementComponent)
       → IsValid → Cast → GetAnimSpeedMatch → 변수 AnimSpeedMatch

AnimGraph
  Pose History        Trajectory Speed Multiplier ← AnimSpeedMatch.QuerySpeedMultiplier
  Motion Matching     Play Rate Multiplier        ← AnimSpeedMatch.PlayRateMultiplier
  기본 이동·Idle 포즈 → LocalToComponent → [Stride Warping] → ComponentToLocal
                                               Stride Scale     ← AnimSpeedMatch.StrideScale
                                               Stride Direction ← AnimSpeedMatch.StrideDirection
       → DefaultSlot (공격 몽타주 합성) → 기존 후처리
       → LocalToComponent → Foot Placement → Leg IK
```

- Stride Warping: Manual 모드, Alpha 1, Clamp 0.8~1.3
  - 본: `pelvis`, `ik_foot_root`, `ik_foot_l / foot_l / thigh_l`, `ik_foot_r / foot_r / thigh_r`
- Stride Warping은 몽타주 합성 전에만 적용한다. 완성된 공격 포즈에는 보폭 보정을 적용하지 않는다.
- `GetAnimSpeedMatch()`는 수평 속도가 1cm/s 미만이면 반환값의 StrideScale만 1로 설정한다. 검색·재생 배율은 유지한다.
- 기존 MM `PlayRate` 범위 (0.85, 1.15)는 그대로 둔다. 쿼리 스케일 후에는 약 1.0으로 계산되어 미세 보정만 한다.

> **진행 상태:** `Stride Direction` 연결과 Clamp 상한 1.3은 최신 C++ 빌드 후 적용 예정. 그 전에는 방향 (0,1,0) 고정, Clamp 상한 1.2.

---

## 7. 확인 방법

1. Rewind Debugger → Pose Search 탭: Run 전진 중 `Run_Loop_F` 계열이 선택되는지
2. PIE 디테일의 `Anim Speed Match` 값이 Preview와 같은지
3. 전진·측면·후진·Sprint에서 발 미끄러짐과 템포
4. 출발·정지·방향 전환 (쿼리 스케일이 이 모션 선택에도 영향)

---

## 참고

| 확인한 사실 | 근거 |
|---|---|
| 쿼리 스케일이 선택에 적용됨 | `AnimNode_PoseSearchHistoryCollector.h` — "Input Trajectory velocity will be multiplied by TrajectorySpeedMultiplier" |
| PlayRate 범위는 선택 후 재생 속도 계산 | `PoseSearchLibrary.cpp` `CalculateWantedPlayRate` |
| Play Rate Multiplier는 계산된 재생 속도에 곱해짐 | `AnimNode_MotionMatching.cpp` (`WantedPlayRate * PlayRateMultiplier`) |
| Stride Warping Manual은 루트 모션 불필요, Clamp/Interp 적용 | `AnimNode_StrideWarping.cpp` |
| 보폭 한계 | `Run_Loop_F` 다리 길이 측정 (3장) |
