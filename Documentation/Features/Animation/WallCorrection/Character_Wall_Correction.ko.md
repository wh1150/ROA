# 캐릭터 상체 벽 관통 보정

## 동작

- 기존 CharacterMovement의 `OnMovementUpdated()`에서 모든 행동 상태를 대상으로 검사한다. 공격 태그, 공격 Ability 활성 여부, 대시 여부로 제한하지 않는다.
- 지정한 본의 높이·좌우 위치에서 캡슐 중심의 전방 기준면부터 본 앞쪽 여유 거리까지 Sphere Sweep을 수행한다.
- 선택한 Object Type 중 캐릭터 캡슐과 서로 Block하는 전방 장애물만 보정 대상으로 삼는다. 자기 캐릭터는 제외한다.
- 공간이 부족하면 `SafeMoveUpdatedComponent()`로 캐릭터 전체를 뒤로 이동한다. 후방 장애물을 통과하거나 표면을 따라 미끄러지는 추가 처리는 하지 않는다.
- 해당 업데이트의 전진 이동을 되돌리는 거리를 보정량에 포함하고, 추가 후퇴는 속도와 누적 거리 한도로 제한한다.
- 누적 보정 거리는 연속 벽 감지 구간에 적용하며, 대상 벽이 감지되지 않으면 초기화한다. 한도 도달 후에도 초기화를 위해 검사는 계속한다.
- 애니메이션 자세, Physics Asset, AnimBP, 몽타주·Notify는 변경하지 않는다.

## Blueprint 설정

캐릭터 Blueprint에서 **CharacterMovement → Ter | Attack Wall Correction**을 설정한다. 기존 설정을 유지하기 위해 항목 이름에는 Attack이 남아 있다.

| 항목 | 기본값 / 의미 |
|---|---|
| Enable Attack Wall Correction | 활성화 여부, 기본 활성화 |
| Attack Wall Probe Bones | 실제 스켈레톤의 머리·가슴 본 이름. 기본 목록은 비어 있으며 유효한 본만 검사 |
| Attack Wall Object Types | 검사 대상 목록. 기본 WorldStatic, WorldDynamic. 비어 있으면 검사 없음 |
| Attack Wall Probe Radius | Sphere 반경, 기본 15cm |
| Attack Wall Clearance | 본 앞쪽 여유 거리, 기본 5cm |
| Attack Wall Correction Speed | 추가 후퇴 속도, 기본 150cm/s |
| Attack Wall Max Correction Distance | 연속 벽 감지 구간의 최대 추가 후퇴 거리, 기본 60cm |

## 확인 방법

사용자가 C++을 컴파일한 뒤 본 목록을 설정한다.

1. 기능을 끄고 켜서 벽 앞의 대기·걷기·달리기·숙이는 공격·대시를 비교한다.
2. 벽에서 떨어지면 불필요하게 밀리지 않고, 벽 앞에서는 관통이 줄어드는지 확인한다.
3. 앞뒤가 모두 막힌 공간에서 후방 벽을 통과하지 않는지 확인한다.
4. 최대 보정 거리에 도달한 뒤 벽에서 벗어났다가 다시 접근하면 보정이 재개되는지 확인한다.
5. Object Type을 추가·제거하며 대상 필터가 적용되는지 확인한다. 양쪽 충돌 응답이 Block이어야 한다.
6. 대시·연속 공격 중 앞뒤 떨림, 큰 후퇴의 발 미끄러짐을 확인한다.

## 비용과 한계

유효한 본마다 이동 업데이트당 Sphere Sweep 1회, 보정 시 캡슐 이동 Sweep이 추가된다. 돌출 여부로 검사를 생략하는 최적화는 적용하지 않았다. 실제 비용은 측정하지 않았다.

현재 본 자세를 사용하므로 빠른 모션의 순간 관통은 남을 수 있다. 검사 시작 Sphere가 이미 겹친 결과는 제외한다. 후방 공간 부족, 보정 한도 도달, 측면·후방 관통은 완전히 해결하지 않는다. 멀티플레이 예측·동기화는 검증하지 않았다.
