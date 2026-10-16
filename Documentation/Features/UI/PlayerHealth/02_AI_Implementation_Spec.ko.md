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
# 재생 쉴드 확장 (2026-10-16)

기존 FTerPlayerUIHealthMessage에 RegenerativeArmor/MaxRegenerativeArmor를 추가한다.
PlayerState가 네 개 GAS 속성(HP/MaxHP/재생 쉴드/최대 재생 쉴드)을 구독하고 같은
UI_Health_Changed 스냅샷을 발행한다. UI_Health_Request 응답에도 모든 값을 포함한다.
구독 수명과 발행 방식은 기존 Health 경로를 재사용하며 메시지 태그를 추가하지 않는다.

TerPlayerHealthViewModel은 동일 소유자 메시지에서 세 재생 쉴드 FieldNotify 값을 갱신한다.
유한값·범위 클램프를 적용하고 최대값이 0이면 비율을 0으로 둔다. StopListening은 초기화한다.
GAS 피해·회복 구현은 변경하지 않는다. CombatHUD의 HP 비교는 기존대로라 쉴드만 변경된
스냅샷은 HP 변경 표시 트리거가 되지 않는다.

머티리얼 Percent 갱신은 위젯 BP 함수와 View Binding으로 연결한다. C++에서 Image 참조,
MID 생성, 레이아웃 연결은 추가하지 않는다. 기존 건강 ViewModel 인스턴스를 그대로 쓴다.

## BP 재생 쉴드 보간 (2026-10-16)

데이터 원본과 시각 보간을 분리한다. GAS/router/ViewModel은 기존 즉시 갱신 계약을 유지한다.
WBP_PlayerStateWidget.ApplyShieldPercent는 입력을 0~1로 제한하고 기존 목표와 다를 때만
시작값=현재 표시값, 경과시간=0, 목표값=입력으로 설정한다.
UpdateShieldGauge(DeltaSeconds)는 표시값과 목표값이 다를 때만 경과시간을 누적하고,
Clamp(경과시간 / Max(ShieldBlendDuration, 0.000001), 0, 1)로 Lerp한다.
결과는 ShieldDisplayPercent와 Image_76.GetDynamicMaterial().Percent에 적용한다.
완료 후에는 조건 비교만 수행하며 머티리얼을 다시 갱신하지 않는다.
BP 속성 ShieldBlendDuration만 사용자 조절용이며 나머지 보간 상태는 내부용이다.
C++ 및 위젯 계층 생성·재구성은 추가하지 않는다.
