# 대쉬 자원 표시 설계

## 데이터 흐름

Movement의 실제 StartDash 성공/충전 개수 복구 → Ter.Player.UI.Dash.Changed 메시지 →
TerPlayerHealthViewModel의 DashCharges/MaxDashCharges/DashPercent FieldNotify → WBP View Binding → MID.
쉴드는 기존 GAS → PlayerState Health 메시지 → 같은 ViewModel 경로를 유지한다.
새 위젯/레이아웃 컨테이너나 C++ Image 참조는 추가하지 않는다.

GetMaxDashCharges는 기존 GetDashCharges의 최대 횟수 계산을 추출한다.
Movement는 충전 Tick의 개수 변경 지점에서만 메시지를 발행한다. 추가 폴링/타이머는 없다.
PlayerState는 기존 GAS 구독 수명에서 DashMaxChargesBonus도 감지하고 새 스냅샷을 발행한다.
늦게 생성된 HUD의 Dash.Request는 PlayerController/PlayerState를 검증한 후 현재 Pawn의
Movement에 스냅샷 발행을 요청한다. ViewModel은 현재 소유 Pawn 메시지만 받아 다른 플레이어를 제외한다.
StopListening은 두 구독을 해제하고 모든 자원 표시를 초기화한다.

## BP 책임

Shield 보간/칸당 10 규칙과 기존 네 View Binding을 보존한다.
DashPercent와 MaxDashCharges의 두 View Binding 및 세 자원 초기화/전달 함수를 추가한다.
동적 MID는 UImage가 소유하며 반복 생성하지 않는다. 이벤트 변경 시만 Dash setter를 호출한다.
Init은 프리뷰 Percent가 초기 자원 0과 다를 때 남는 화면 오류를 막는다.

## 보간과 실제 대쉬 가능 여부

Movement 스냅샷에 bCanDash를 추가한다. 지급된 Dash 계열 Ability Spec의 실제
CanActivateAbility를 호출하여 판정식을 복제하지 않는다. PlayerState는 기존 ASC의 generic tag
변경을 구독한다. 같은 프레임의 상태 변경을 NextTick 하나로 합쳐 판정 중간값을 피하고,
Movement는 현재 횟수/최대 횟수/가능 여부가 모두 같으면 메시지를 재발행하지 않는다.
늦은 HUD 요청에는 강제 스냅샷을 보낸다. Stop에서 태그 구독과 대기 핸들을 정리한다.
상시 UI 폴링이나 추가 반복 타이머는 사용하지 않는다.

DashPercent의 BP 목적지는 목표만 갱신한다. 기존 Shield 알고리즘과 같은 BP 보간 상태를
대쉬 전용으로 두고 0.08초 동안 MID Percent를 갱신하며 완료 후 setter를 중단한다.
bCanDash → ApplyDashAvailability → 0 또는 0.5 탈색 목표 → 독립 BP 보간(0.12초)이다.
공통 M_UI_RadialGauge에 Desaturation을 추가하되 기본 0이므로 쉴드 등 기존 사용처는 그대로다.
Image_dash만 이 값을 런타임 갱신하며 알파/레이아웃/아이콘/텍스트 색은 바꾸지 않는다.

## 불가 시 밝기 전환

공통 게이지에 Brightness(기본 1) 배율을 추가하고 최종 RGB에만 곱한다.
Image_dash는 기존 DashColorDisplayPercent(탈색 0~0.5)를 0~1로 정규화하여
Lerp(1, DashUnavailableBrightness, Alpha) 결과를 MID Brightness로 전달한다.
불가 밝기 기본값은 0.7이며 BP 편집 속성이다. 별도 Tick/타이머/보간 상태는 추가하지 않는다.
기존 보간 중에만 바뀐 밝기를 전송하고 완료 시 setter도 중단된다.
Construct 초기화에서도 불가 밝기를 적용하여 초기 bCanDash=false와 표시가 일치하도록 한다.
다른 게이지는 새 파라미터 기본값 1이므로 기존 색과 밝기를 보존한다.
