# HUD 포인트 이동 효과

## 설정

- `WBP_TerUIHUDScreen`의 Class Defaults → `HUD / Motion`에서 조절한다.
- `Points`: BP Designer에 놓은 `Motion_*` Retainer 이름, 화면상 방향, 포인트 강도 배율.
- `Dash`: Forward/Backward/Left/Right 각각 이동량, 회전, 쉬어, 원근, 좌우 이동량 차이와 Timing.
- `Movement`: 일반 이동의 이동량과 추적 속도. 회전·쉬어·원근은 없다.
- `Attack`: 공격마다 짧게 바깥으로 튕기는 이동량과 Timing. 기본 1.5×1 Slate 단위,
  진입 0.025초·유지 0초·복귀 0.07초이며 회전·쉬어·원근은 없다.
- `Hit`: 진폭, 주파수, Timing.
- `Heal`: 전체 포인트가 모이는 이동량과 Timing.
- Timing의 진입·유지·복귀 시간은 초 단위다. 진입/복귀 Curve는 X=0~1 시간, Y=0~1 진행률이다.

회복 시 HP 바 확대는 `WBP_PlayerStateWidget → Player HUD / Heal`에서 설정한다.
`Heal Pulse Widget Name=Overlay_243`은 현재 HP 바의 기존 컨테이너다.
컨테이너 이름을 바꾸면 이 설정도 변경한다. Scale/Timing은 여기서 독립적으로 조절한다.

## 동작

- 방향은 카메라 Yaw 기준이다. 앞 대쉬=퍼짐, 뒤 대쉬=모임.
- 오른쪽 대쉬는 왼쪽 포인트가 크게, 오른쪽 포인트가 작게 바깥으로 움직인다. 왼쪽은 반대다.
- 일반 이동은 실제 수평 속도를 사용한다. 좌우는 반대 방향 관성 이동, 전후는 방사 이동이다.
- 실제 피격 메시지는 진동을 실행한다. 체력 메시지의 HP 증가분은 모임과 HP 확대를 실행한다.
- 공격은 몽타주 재생 성공 후 발행되는 기존 `Ter.Player.Message.AttackStarted` 메시지를 사용한다.
  공격마다 펄스를 재시작하고 빠른 연속 공격은 현재 표시 위치에서 이어진다.
- 초기 체력 스냅샷과 쉴드만 변한 스냅샷은 회복 연출을 실행하지 않는다.
- 일시정지·타임 딜레이션은 월드 시간 기준으로 따른다. 죽거나 소유 Pawn이 교체되면 원위치로 복구한다.
- Full 포인트와 메뉴·모달은 이동 대상에 포함하지 않는다.

## BP와 C++의 책임

Designer의 기존 Overlay 배치·Padding·정렬은 그대로 유지한다. BP에 추가한 `Motion_*` Retainer가
해당 Extension Point 하위 전체를 감싼다. C++은 위젯을 생성하거나 재배치하지 않고 표시 변환만 적용한다.
원근은 `MI_HUD_PointPerspective`가 담당한다. 새로운 위치에서 같은 효과가 필요하면 BP에서 Retainer와
해당 MI를 지정하고 Points에 등록한 뒤 `RefreshMotionPoints`를 호출한다.

원근이 0인 동안에는 Retainer 캡처를 사용하지 않는다. 원근 효과가 재생 중일 때는 포인트별 RT가 필요하다.
동일 Retainer의 Transform을 다른 BP 애니메이션이 동시에 제어하지 않도록 한다.

## 검증

구현·수학적 회귀 테스트와 BP 연결 검사 결과는 `03_Progress.ko.md`에 기록한다.
화면 해상도와 각 포인트의 실제 콘텐츠 크기에 따른 최종 강도는 플레이 중 조절한다.
