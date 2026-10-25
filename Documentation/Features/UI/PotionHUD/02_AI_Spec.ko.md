# 포션 HUD 설계

## 데이터 경로

TerQuickBarComponent.GetSlotState는 기존 Quantity 의미를 유지하고 PlayerState와
RemainingUses를 추가한다. 유효 아이템에 FTerItemChargeState가 있으면 CurrentCharges,
없으면 기존 전체 Quantity를 전달한다. 빈 슬롯/소진은 0이다.
사용·충전·업그레이드는 기존 ItemChargeChanged → QuickBarChanged 경로를 재사용한다.

늦은 HUD 초기화를 위해 QuickBarStateRequest 메시지를 추가한다. 컴포넌트는 요청 PC의
PlayerState가 소유자이며 슬롯이 유효할 때만 기존 QuickBarChanged로 응답한다.
ViewModel은 슬롯 변경과 초기 스냅샷 모두 라우터로 받으며 퀵슬롯을 직접 조회하지 않는다.

ViewModel은 구독 PC/PlayerState/슬롯을 기억하고 다른 소유자/슬롯/교체 전 PlayerState를
거른다. FieldNotify는 실제 RemainingUses 변경 때만 보낸다. StopListening에서 구독/소스 해제.

## UI 책임

TerPotionWidget은 BP가 배치한 PotionEntries를 참조한다. 컨테이너를 만들거나 부모/슬롯을
재구성하지 않는다. SetPotionCount는 수량 차이만 CreateEntry/RemoveEntry하며 풀을 재사용한다.
동일 개수는 엔트리를 재생성하지 않는다. 컨테이너/엔트리 클래스/머테리얼은 BP 소유다.

## 확정된 BP 계약

막대 한 개가 남은 사용 횟수 한 개다. 슬롯 합산은 하지 않고 BP QuickSlotIndex(기본 0)로 선택한다.
WBP_PlayerPosionWidget은 TerPotionWidget을 상속하고 기존 Overlay/외부 SizeBox를 유지한다.
고정 예시 막대 세 개를 PotionEntries DynamicEntryBox로 교체했다.
WBP_PlayerPotionEntry는 기존 첫 번째 막대의 크기 40×100, Brush, PixelSnapping을 보존한다.
기존 WBP_PlayerStateWidget에 배치된 포션 위젯 참조는 유지했다.

BP가 Create Instance 방식으로 TerQuickBarViewModel을 생성한다.
Construct → StartListening(GetOwningPlayer, QuickSlotIndex), Destruct → StopListening.
View Binding은 RemainingUses → Self.SetPotionCount, OneWayToDestination이다.
구독·초기 요청·수량 변경에 Tick을 추가하지 않는다. C++은 엔트리 개수 차이만 처리한다.

편집 전 원본 백업: Saved/PotionHUD_BeforeBinding/WBP_PlayerPosionWidget.uasset.
에디터 위젯 삭제 도구 실행 중 잔여 GUID ensure가 발생했지만 엔진이 정리했고,
후속 두 BP 컴파일에서 오류 0 및 ensure 미발생을 확인했다.

## 블링크 수명 관리

파형은 UTerUIEffectLibrary::GetToggleBlink 공통 함수만 사용한다.
TerPotionWidget은 연출 중 엔트리의 약한 참조, 시작 월드 시간, 생성/소멸 상태를 관리한다.
수량 감소 시 즉시 RemoveEntry하지 않고 종료까지 유지한다. 같은 수량 재전달은 재시작하지 않는다.
제거 도중 수량이 회복되면 현재 밝기에서 생성 연출로 전환한다. 풀에서 재사용한 새 막대는 0부터 시작한다.
활성 연출이 있는 동안만 월드 타이머를 사용하고 완료 시 해제한다. 매 프레임 위젯 Tick은 추가하지 않는다.
동일 알파는 setter를 호출하지 않는다. NativeDestruct는 BP 구독 해제 후 타이머/상태/엔트리를 정리한다.
