# GASP 여성형 포즈 적용 가이드

## 포즈 몇 개로 이동하는 모습도 바뀌는 이유

여성형 포즈는 걷기·달리기를 통째로 교체하는 용도가 아니라, 기존 이동에 원하는 자세를 덧입히는 기준으로 사용됩니다.

```text
기존 이동 모션 - Neutral 기준 포즈 = 이동 중 자세 변화
여성형 기준 포즈 + 이동 중 자세 변화 = 보정된 이동 모습
```

위 식은 원리를 설명하기 위한 표현입니다. 실제 계산은 본의 회전·위치 차이와 블렌딩으로 처리합니다.

이 보정이 매 프레임 적용되므로 정적인 포즈 몇 개만 있어도 이동 중 어깨, 팔, 손목, 척추 등의 자세가 달라집니다. 걷기·달리기 클립을 새로 가져오지 않아도 움직임의 인상이 바뀌는 이유입니다.

예를 들어 달리는 동안 팔을 벌리는 움직임은 유지하면서, 기준 팔 자세를 몸 가까이 옮길 수 있습니다. 이 경우 다른 달리기 클립이 선택된 것이 아니라 기존 달리기에 자세 보정이 적용된 것입니다.

## 현재 프로젝트에서 확인한 구성

- 기본 이동은 GASP Motion Matching이 선택합니다.
- `SandboxCharacter_CMC_ABP`에는 `Make Dynamic Additive`, `Apply Additive`, `Apply Mesh Space Additive`, 본별 블렌딩 구성이 있습니다.
- `Content/Ter/Player/Animation/Feminine/`에는 아래 기준 포즈들이 있습니다.

| 여성형 포즈 | 대응하는 Neutral 기준 |
|---|---|
| `Pose_Feminine_Stand_Idle` | `Pose_Neutral_Stand_Idle` |
| `Pose_Feminine_Stand_Move` | `Pose_Neutral_Stand_Move` |
| `Pose_Feminine_Crouch` | `Pose_Neutral_Crouch_Idle`, `Pose_Neutral_Crouch_Move` |

따라서 가져온 에셋 수가 적어도 이상한 것은 아닙니다. 여러 이동 모션에 공통으로 적용할 기준 자세를 가져온 구성입니다. 적용 범위와 강도는 AnimBP의 상태 선택, Alpha, 본별 블렌딩에 따라 달라집니다.

## 직접 준비하려면

우선 기존 여성형 포즈를 복제해서 **서 있는 Idle과 Move 포즈 두 개**부터 수정하는 것이 간단합니다. 앉기를 사용한다면 Crouch 포즈도 준비합니다.

- 현재 GASP의 UEFN Mannequin 스켈레톤에 맞는 `AnimSequence`로 준비합니다. 다른 스켈레톤이면 먼저 리타게팅합니다.
- 기준 자세 하나를 담은 짧은 클립으로 시작할 수 있습니다.
- 루트의 불필요한 이동·회전과 발 위치의 큰 변화를 피하고, 우선 상체 자세부터 조절합니다.
- 기존 에셋의 Additive 설정과 AnimBP 연결을 따릅니다. 그래프에서 차이를 계산하므로 임의로 Additive 설정을 켜지 않습니다.
- 새 포즈를 만들거나 가져오기만 해서는 적용되지 않습니다. 해당 상태의 포즈 입력에 연결해야 합니다.

## 포즈 보정으로 바뀌지 않는 것

발걸음의 리듬, 보폭, 골반의 주기적인 움직임까지 완전히 새로 만들려면 실제 이동 애니메이션이 필요합니다. 자세 보정과 Motion Matching의 클립 선택, 재생 배속, Stride Warping은 각각 다른 처리입니다.

## 참고

- [GASP-ALS 원본 프로젝트](https://github.com/PolygonHive/GASPALS): GASP에 ALS Overlay Layering을 결합한 시스템입니다. 위 프로젝트별 설명은 현재 Ter 프로젝트에서 확인한 구성을 기준으로 합니다.
