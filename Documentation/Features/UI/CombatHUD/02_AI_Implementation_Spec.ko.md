# 구현 계약

사용자 최종 요구는 공격에 따른 MVVM Opacity 값과 직접 바인딩이다.
BP 페이드/표시 델리게이트는 추가하지 않는다. 레이아웃 책임은 BP에 둔다.

`UTerGameplayAbility_Attack`의 기존 공격 메시지 → GameplayMessageSubsystem →
`UTerCombatHUDViewModel` → FieldNotify HUDOpacity → HUDScreen 기존 Overlay_1.RenderOpacity.
Message.Character가 OwnerController.GetPawn과 일치하는 경우만 처리한다.
SetTimer는 같은 핸들을 사용하여 공격마다 마지막 공격 기준으로 재예약한다.
초기 Opacity=0, 공격 목표=1, 만료 목표=0. FTSTicker는 전환 중에만 등록한다.
기존 BurstOpacity와 같은 FInterpConstantTo 패턴으로 전체 0↔1 범위를 0.2초에 이동한다.
도중 역전은 현재 값부터 동일한 속도로 진행하므로 남은 거리에 비례하여 시간이 줄어든다.
변화가 없으면 FieldNotify가 중복 발생하지 않는다.
5초 대기는 게임 시간, 페이드는 CoreTicker 시간 기준이다.
StopListening/BeginDestroy에서 구독·타이머·Ticker를 정리하고 Opacity를 즉시 0으로 초기화한다.

HUDScreen은 Create Instance MVVM을 사용한다. Construct에서 GetOwningPlayer와
BP 대기 시간 값을 StartListening에 전달한다. Destruct에서는 StopListening한다.
위젯 숨김을 위해 DeactivateWidget이나 입력 모드 변경을 사용하지 않는다.

자동화 테스트는 소유자 필터, 표시·숨김, 마지막 공격 타이머 갱신, 해제·재구독,
사용자 지정 시간, 0.1초 중간값 및 페이드 중 재공격 역전을 검증한다.
PIE에서는 실제 바인딩의 Opacity 값을 확인한다.
