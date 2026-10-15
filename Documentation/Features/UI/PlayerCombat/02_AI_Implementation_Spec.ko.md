# 플레이어 콤보·버스트 ViewModel 구현 계약

작성: 2026-10-15

## 요구사항과 책임

사용자 요청은 기존 콤보 입력 스택/버스트 차지 메시지를 받는 ViewModel 추가다.
`UMVVMViewModelBase` 파생 `UTerPlayerCombatViewModel` 하나를 추가하며 위젯 구조·레이아웃·
애니메이션·발행 측 코드를 변경하지 않는다. 기존 MVVM/GameplayMessageRuntime 모듈을 사용한다.

## 구독 계약

StartListening(WorldContextObject)은 World와 라우터를 검증한다. 잘못된 컨텍스트는
기존 구독/상태를 해제하고 false를 반환한다. 같은 라우터 재호출은 상태를 유지한다.
다른 라우터로 전환하면 이전 핸들 5개를 해제하고 상태를 초기화한 후 재등록한다.
콜백은 라우터의 UObject 약한 참조 구독을 사용한다. StopListening과 BeginDestroy에서 해제한다.

| 채널 | 페이로드 | 갱신 |
|---|---|---|
| Ter.Player.UI.AttackStack.Changed | FTerPlayerUIAttackStackMessage | AttackInputs, AttackInputCount |
| Ter.Player.UI.AttackStack.Reset | FTerPlayerUIEmptyMessage | 입력 배열/개수 초기화 |
| Ter.Player.UI.Burst.ChargeStarted | FTerPlayerUIEmptyMessage | 실행 결과 false, 진행률 0, 차지 true |
| Ter.Player.UI.Burst.ProgressChanged | FTerPlayerUIBurstProgressMessage | 차지 중에만 0~1 진행률 갱신 |
| Ter.Player.UI.Burst.ChargeEnded | FTerPlayerUIBurstEndedMessage | 실행 결과 저장, 진행률 0, 차지 false |

모든 공개 상태는 BlueprintReadOnly/FieldNotify다. 동일 값은 재통지하지 않는다.
입력 배열은 원래 순서와 개수를 유지하며, 현재 발행 측의 최대 2개 정책을 VM에 중복 구현하지 않는다.
진행률은 유한값을 확인하고 범위를 제한한다. 시작 전/종료 후 Progress로 차지를 다시 켜지 않는다.
Tick/폴링/콤보 컴포넌트 직접 참조/현재 상태 스냅샷 복원은 추가하지 않는다.

## 검증

`Ter.UI.PlayerCombat.MessagesAndLifecycle` 자동화 테스트는 실제 라우터에 5종 메시지를 발행하여
순서·리셋·차지·범위 제한·취소·중복 시작·구독 해제/재시작을 검증한다.
UI에서 사용할 때는 ViewModel을 BP에 추가하고 Construct/Destruct 수명에 연결해야 한다.
아직 Widget BP 바인딩이나 실제 전투 화면을 자동 구성하지 않는다.
