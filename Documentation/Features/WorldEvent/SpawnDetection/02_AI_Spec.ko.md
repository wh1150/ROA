# 이벤트 스폰 후 플레이어 인식
기준 develop / e46736da36991de48f4b0ce981de42eac83eef10 · 2026-11-23 09:19 +09:00 · 미커밋 변경 포함

승인된 범위는 World.Spawn 체크박스 및 Ambush SwordWalker 적용이다. 기존 스포너 스키마 v1에 선택적 bool을 추가했다. Receiver는 CombatReady 장벽을 통과한 후 ITerEventPlayerDetection을 호출하며 TerEnemy의 ATerWalkerCharacter 기존 ForceDetectPlayer가 구현한다. 반대 방향 모듈 의존이 없고 스쿼드 및 AI 인식 동작을 재사용한다. 이미 처치된 스포너는 건너뛰고, 체크 상태에서 FireAndForget을 거부한다. 실행 전에 스폰 관찰을 해제하고 명령 사이에 요청 유효성을 확인한다. 추가 Tick 또는 로딩이 없다.
