# 플레이어 콤보·버스트 ViewModel 사용법

작성: 2026-10-15

`TerPlayerCombatViewModel`은 기존 Gameplay Message Router의 콤보 입력 스택과
버스트 차지 메시지를 받아 MVVM FieldNotify 값으로 제공한다. 위젯 배치와 애니메이션은 BP 책임이다.

## BP 연결

1. 표시할 Widget BP의 Viewmodels에 `TerPlayerCombatViewModel`을 추가한다.
   Creation Type을 Create Instance로 설정한다.
2. 위젯 Construct 또는 화면 OnActivated에서 해당 ViewModel의 `StartListening`을 호출한다.
   World Context 핀이 보이면 위젯 Self를 연결한다. 반환값 true가 구독 성공이다.
3. ProgressBar Percent를 `BurstChargeProgress`에 바인딩한다.
4. `AttackInputs` 배열의 Weak/Strong 값으로 입력 아이콘을 표시한다.
   개수만 필요하면 `AttackInputCount`에 바인딩한다.
5. 차지 표시 조건에는 `bIsBurstCharging`, 마지막 버스트 실행 결과에는 `bBurstExecuted`를 사용한다.
6. Destruct 또는 화면 OnDeactivated에서 같은 ViewModel의 `StopListening`을 호출한다.
   구독이 해제되고 모든 값이 초기화된다. 재활성화 시 다시 StartListening을 호출한다.

| 값 | 의미 |
|---|---|
| AttackInputs | 발행된 입력 순서 그대로의 배열 |
| AttackInputCount | 입력 배열 길이 |
| bIsBurstCharging | 시작~종료 사이 true. 진행률 1에서도 종료 전까지 true |
| BurstChargeProgress | 0~1, 시작/종료/구독 해제 시 0 |
| bBurstExecuted | 마지막 종료 결과. 취소/다음 시작/구독 해제 시 false |

## 범위와 제약

- 위젯 BP에 자동으로 ViewModel을 배치하거나 기존 그래프를 수정하지 않는다.
- 같은 라우터에 StartListening을 반복 호출하면 중복 구독이나 값 초기화를 하지 않는다.
- 라우터는 과거 메시지를 재전송하지 않는다. 구독 전 입력/차지는 복구되지 않으므로
  HUD를 플레이 시작부터 구독해 유지하는 방식을 사용한다.
- 기존 메시지에 플레이어 식별자가 없어 단일 로컬 플레이어 기준이다.
  분할 화면별 필터링에는 발행 측 메시지 계약 보완이 필요하다.
- HP/아머, 실제 전투 동작, 메시지 발행 코드는 이번 범위에서 변경하지 않는다.
