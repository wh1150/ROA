# 구현 계약

사용자 최종 요구는 공격·HP 변경에 따른 MVVM Opacity 값과 직접 바인딩이다.
BP 페이드/표시 델리게이트는 추가하지 않는다. 레이아웃 책임은 BP에 둔다.

`UTerGameplayAbility_Attack`의 기존 공격 메시지 → GameplayMessageSubsystem →
`UTerCombatHUDViewModel` → FieldNotify HUDOpacity → HUDScreen 기존 Overlay_1.RenderOpacity.
Message.Character가 OwnerController.GetPawn과 일치하는 경우만 처리한다.
PlayerState의 기존 UI_Health_Changed 메시지도 구독한다. Controller.PlayerState로
소유자를 필터링한다. 구독 직후 UI_Health_Request를 보내 현재 HP를 기준값으로 받는다.
같은 PlayerState에서 실제 HP가 달라졌을 때만 ShowHUDAndResetTimer를 호출한다.
초기/새 PlayerState 스냅샷, MaxHP만 변경, 같은 HP 재수신, 비정상 HP는 제외한다.
이 캐시는 구독 해제 시 초기화한다. GAS에 별도 델리게이트나 직접 의존을 추가하지 않는다.
SetTimer는 같은 핸들을 사용하여 마지막 공격·HP 변경 기준으로 재예약한다.
초기 Opacity=0, 공격 목표=1, 만료 목표=0. FTSTicker는 전환 중에만 등록한다.
기존 BurstOpacity와 같은 FInterpConstantTo 패턴으로 전체 0↔1 범위를 0.2초에 이동한다.
도중 역전은 현재 값부터 동일한 속도로 진행하므로 남은 거리에 비례하여 시간이 줄어든다.
변화가 없으면 FieldNotify가 중복 발생하지 않는다.
5초 대기는 게임 시간, 페이드는 CoreTicker 시간 기준이다.
StopListening/BeginDestroy에서 구독·타이머·Ticker를 정리하고 Opacity를 즉시 0으로 초기화한다.

HUDScreen은 Create Instance MVVM을 사용한다. Construct에서 GetOwningPlayer와
BP 대기 시간 값을 StartListening에 전달한다. Destruct에서는 StopListening한다.
위젯 숨김을 위해 DeactivateWidget이나 입력 모드 변경을 사용하지 않는다.

자동화 테스트는 체력 초기 수신·소유자·MaxHP 필터, 피해·회복 표시 및 타이머 갱신,
구독 해제 후 HP 무시, 재구독 기준 초기화, 공격 표시·숨김, 타이머 갱신, 해제·재구독,
사용자 지정 시간, 0.1초 중간값 및 페이드 중 재공격 역전을 검증한다.
PIE에서는 실제 바인딩의 Opacity 값을 확인한다.

## 락온 구독
- 기존 Message_LockOn_TargetChanged를 ViewModel에서 구독하고 PlayerController로 수신 대상을 필터링한다.
- 유효 TargetActor는 bLockOnActive=true. 타겟·아머 부위 변경처럼 true가 반복되면 추가 타이머/페이드를 만들지 않는다.
- 락온 시작은 기존 HideTimer 제거, 해제는 같은 HideTimer 갱신. HP/공격 중에도 락온이 우선한다.
- StartListening 시 이미 진행 중인 락온은 Pawn의 TerLockOnComponent를 한 번 조회한다. 이후 상태 변경은 메시지 라우터만 사용한다. 컴포넌트를 UI가 제어하지 않는다.
- StopListening은 세 구독, 락온 상태, 타이머, Fade ticker를 해제한다. 매 프레임 락온/HP 폴링을 추가하지 않는다.
