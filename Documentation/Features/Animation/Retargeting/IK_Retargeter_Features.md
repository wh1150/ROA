# IK Retargeter 주요 기능 정리

UE 5.8 기준. 양손검 모션 작업에서 사용한 기능을 정리했다. 수치는 해당 모션의 예시이며, 다른 모션에서는 결과를 보며 조절한다.

## 1. Root Motion을 먼저 적용하기

Op Stack에서 **Root Motion을 FK Chains 위로 드래그**하면 먼저 처리된다.

```text
Pelvis Motion
Root Motion
FK Chains
```

이번 모션에서는 루트 이동을 먼저 반영한 뒤 무기 본을 전달해야 원본의 루트–무기 위치 관계가 유지됐다. 무기 궤도가 어긋나면 처리 순서를 확인한다.

> 📷 스크린샷: Op Stack의 Root Motion → FK Chains 순서

## 2. FK Chains의 Translation Mode

Source 본의 이동을 Target에 전달하는 방식을 체인별로 설정한다.

| 주요 모드 | 동작 |
| --- | --- |
| **None** | Source 이동을 복사하지 않고 Target Retarget Pose의 본 이동값을 유지 |
| **Globally Scaled** | 골격의 전역 비율을 적용해 Source 이동을 전달 |
| **Absolute** | Source 본 위치를 그대로 전달 |

이번에는 **FK Chains → IKHandR → Absolute**, Translation Alpha **1**을 사용해 독립적인 무기 본의 위치를 전달했다. 팔·다리에는 체인 역할에 맞는 모드를 선택한다.

> 📷 스크린샷: FK Chains의 IKHandR 선택과 Translation Mode 설정

## 3. Blend to Source

IK Goal을 Source 체인 끝 본의 위치·회전 쪽으로 보정한다. 리타겟 후 손이나 발 위치가 원본에서 벗어날 때 사용한다.

- **Run IK Rig의 자식 Op**으로 연결한다.
- 체인의 Blend to Source는 **0이면 보정 없음, 1이면 전체 보정**이다. 전체 Alpha와 Translation·Rotation Alpha도 결과에 영향을 준다.
- 이번에는 양팔의 Blend와 각 Alpha를 **1**로 설정했다. 캐릭터 비율과 팔 길이가 다르면 오차가 남을 수 있다.

> 📷 스크린샷: Run IK Rig의 자식 관계와 양팔 Blend 설정

## 4. Scale Goals

**Run IK Rig의 자식 Op**으로 추가해 체인별 IK Goal 위치를 세밀하게 조절한다. Blend to Source로 원본 쪽에 맞춘 뒤, 양손의 높이·수평 위치·뻗는 거리를 각각 보정할 때 사용한다.

| 설정 | 조절 대상 |
| --- | --- |
| **Scale Vertical** | Goal 위치의 수직(Z) 성분 |
| **Scale Horizontal** | Goal 위치의 수평(X·Y) 성분 |
| **Scale Along Chain** | 체인 시작 본에서 Goal까지의 거리. 팔은 어깨 쪽으로 당기거나 더 멀리 뻗게 조절 |
| **Alpha** | 전체 보정 강도. 0은 적용 없음, 1은 전체 적용 |

세 배율의 기본값은 **1**이다. LeftArm·RightArm을 따로 선택하고 **0.01씩** 조절하며 결과를 비교한다. Vertical·Horizontal은 컴포넌트 원점 기준 위치에 적용되므로, 어깨 기준 거리 조절에는 Along Chain을 사용한다. 회전은 이 Op에서 조절하지 않는다.

Blend to Source의 결과를 추가 보정하려면 자식 Op 순서를 **Blend to Source → Scale Goals**로 둔다. 실제 작업에서도 Scale Goals를 함께 사용했을 때 손 위치를 더 세밀하게 맞출 수 있었다. Scale Source가 입력 포즈 전체를 조절하는 것과 달리, Scale Goals는 선택한 체인의 IK 목표 위치를 조절한다.

> 📷 스크린샷: Run IK Rig 아래 Blend to Source → Scale Goals 순서와 양팔 Scale 설정

## 5. Scale Source

리타겟에 입력되는 **Source 포즈 전체와 IK 목표의 크기**를 조절한다. 캐릭터 간 체격 차이로 목표가 너무 멀거나 가까울 때 사용한다.

| Source Scale Factor | 의미 |
| --- | --- |
| **1** | 원래 크기 |
| **1 미만** | 축소 |
| **1 초과** | 확대 |

이번 작업에서는 **0.92**, Pivot은 **Component Origin**을 사용했다. 메시 자체의 크기 설정과는 다르며, 손·발 목표와 루트 움직임을 함께 확인한다.

> 📷 스크린샷: Scale Source의 배율과 Pivot 설정

## 6. Pin Bones 사용 시 IK 본이 겹치는 현상

선택한 본의 Transform을 다른 본에 복사해 위치·회전 등을 맞추는 기능이다. **Copy From은 기준 본, Copy To는 덮어쓸 본**이다.

예를 들어 `hand_r → ik_hand_r`로 복사하면 IK 본이 실제 손에 붙으면서, 원래 갖고 있던 독립적인 무기 궤도가 덮어씌워질 수 있다. 본 표시가 겹쳐 IK 본이 묻힌 것처럼 보이기도 한다.

이때는 복사 방향, Translation·Rotation 복사 옵션, Offset과 Op 처리 순서를 확인한다. 독립적인 IK 본 애니메이션을 유지해야 했던 이번 모션에서는 **Pin Bones를 껐다**.

> 📷 스크린샷: Pin Bones의 Copy From / Copy To 설정과 활성화 전후 IK 본 위치
