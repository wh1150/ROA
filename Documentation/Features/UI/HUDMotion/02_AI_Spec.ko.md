# HUD 이동 효과 설계

## 요구사항과 경계

- Full 제외 9개 Extension Point 하위 전체에 적용.
- 대쉬 전후는 방사 이동, 좌우는 반대편의 이동량이 더 큰 비대칭 방사 이동.
- 대쉬에는 회전·쉬어와 사다리꼴 원근 변형. 일반 이동에는 Translation만 사용.
- 실제 피격 시 진동. 실제 HP 증가 시 모임과 HP 바 확대.
- 실제 공격 시작마다 매우 짧은 방사 이동. 기존 공통 펄스만 추가하며 별도 RT는 사용하지 않는다.
- BP는 계층/배치/Retainer/머티리얼/대상 선택, C++은 공통 애니메이션과 계산을 담당한다.

## 데이터 흐름

1. `TerGameplayAbility_Dash::BroadcastDashState(true)`가 시전 성공 후 카메라 기준 방향을
   `Ter.Player.UI.HUD.Motion`의 `FTerHUDMotionMessage(bDash=true)`로 발행한다.
2. `TerCharacterMovementComponent::OnMovementUpdated`는 기존 이동 갱신 결과를 사용한다.
   실제 수평 속도를 카메라 기준으로 정규화하여 방향/비율 변경 시에만 같은 채널로 발행한다.
   대쉬 중에는 일반 이동량 0을 발행하여 대쉬 속도를 일반 이동으로 중복 적용하지 않는다.
3. 늦게 생성한 HUD는 `Motion.Request`로 현재 이동 스냅샷을 요청한다.
4. HUD는 기존 `UI.HUD.Noise`와 `UI.Health.Changed`를 구독한다.
   Pawn/PlayerState 소유자를 필터링하고 초기 HP 스냅샷을 저장한 뒤 실제 증가만 회복으로 본다.
5. PlayerStateWidget도 HP 스냅샷을 수신하여 BP가 지정한 HP 바 컨테이너에 확대 펄스를 적용한다.
6. 공격은 기존 `Message_Player_AttackStarted / FTerPlayerAttackStartedMessage`를 그대로 구독한다.
   입력 시점에는 실행하지 않고, 소유 Pawn의 실제 공격 시작 메시지마다 AttackPulse를 재생한다.
   공격/이동/대쉬/피격/회복은 독립 채널로 합산하고 사망/초기화 시 함께 정리한다.

## 실행과 비용

- `FTerHUDMotionPulse`: 진입→유지→복귀 시계. 진입/복귀 모두 기존 EvaluateProgress 헬퍼를 사용한다.
- 화면은 대쉬/피격/회복 채널을 독립적으로 보간하고 일반 이동과 합산한다.
- 재대쉬는 포인트별 현재 대쉬 출력을 저장하고 새 방향으로 진입한다. 반대 방향 전환 시 순간 점프를 막는다.
- 이동의 소규모 변경은 허용 오차로 생략하되 정지 전환은 반드시 전달하여 오프셋을 0으로 복원한다.
- 위젯 검색과 기준 Transform 수집은 Construct/Refresh에서만 수행한다.
- 매 프레임 계산은 활성 연출 또는 이동값 보간이 남아 있을 때만 진행한다.
- 변하지 않은 Transform/MID 원근값은 재전송하지 않는다. MID 교체 시 다시 보낸다.
- 원근이 없으면 Retainer를 우회한다. 원근이 있을 때만 RequestRender하며 월드 정지 시 요청하지 않는다.
- RT/원근 효과는 원본 UV를 역투영하며 별도 블러를 사용하지 않는다.
- 비활성/파괴/Pawn 교체/사망에 기준 Transform을 복원하고 구독 해제는 Destruct/EndPlay에서 수행한다.

## 제한

- Retainer의 입력 히트 영역은 원근 투영된 이미지와 다를 수 있다. 현재 대상은 비상호작용 HUD다.
- BP의 같은 Retainer Transform에 별도 애니메이션을 중첩하지 않는다.
- 강도 배율에 따른 CPU/GPU 시간 향상은 측정하지 않았다. RT는 활성 원근 효과의 추가 비용이다.
