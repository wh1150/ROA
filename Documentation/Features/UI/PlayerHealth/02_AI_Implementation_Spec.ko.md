# 플레이어 체력 메시지와 MVVM 구현

요구사항: 플레이어 GAS HP/MaxHP를 메시지 라우터로 전달하여 HUD가 HP/MaxHP/HPPercent를 받는다.
뷰가 ASC를 직접 구독하거나 Tick으로 조회하지 않으며, C++에서 위젯 계층을 만들지 않는다.

## 발행

ATerPlayerState가 ASC/PlayerAttributes의 소유자다. BeginPlay에서 GAS Health/MaxHealth 변경
델리게이트와 UI_Health_Request 리스너를 연결하고 초기 스냅샷을 발행한다.
두 속성 변경 시 현재 HP/MaxHP를 함께 읽어 FTerPlayerUIHealthMessage로 발행한다.
메시지는 PlayerState 식별자를 포함하며 HUD 클래스나 ViewModel을 참조하지 않는다.
EndPlay에서 델리게이트 2개와 요청 리스너를 해제한다.

## 수신

UTerPlayerHealthViewModel.StartListening은 Owning PlayerController를 받는다.
같은 소유자의 활성 구독은 중복 등록하지 않는다. 구독 후 요청 메시지를 발행하고,
요청자의 PlayerState에 해당하는 발행자만 스냅샷을 응답한다.
수신 모델은 Controller.PlayerState와 메시지 PlayerState를 비교한다.
MaxHP를 최소 1, HP를 0~MaxHP로 제한하고 HPPercent를 계산한다. 비유한 입력도 기본값으로 제한한다.
세 값은 FieldNotify이며, GetHPText 함수의 변경 알림도 체력 값이 달라질 때 발행한다.
StopListening/BeginDestroy에서 해제하고 값을 초기화한다.

## BP 역할

PlayerStateWidget은 CreateInstance MVVM을 소유하고 Construct/Destruct에서 구독 수명을 관리한다.
기존 체력바·숫자 위젯에 단방향 바인딩만 추가한다. 레이아웃/스타일 책임은 BP에 남긴다.
별도 네임스페이스 대신 각 클래스의 private 보조 함수를 사용한다.

## 검증 기준

실제 PlayerState ASC 변경 → 메시지 → 모델 알림, 늦은 구독의 초기 스냅샷, MaxHP 단독 변경,
다른 플레이어 메시지 제외, 중복 Start, Stop/재시작을 자동화로 확인한다.
실제 HUD에서는 GAS 수치와 HPPercent/ProgressBar.Percent, 표시 텍스트를 비교한다.
