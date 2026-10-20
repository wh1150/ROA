# 아머 Signal Loss 안내

각 아머 엔트리의 Weak/Strong/Special 잔여 쉴드가 모두 0이면 그 아머 인포의
기존 이름 자리에 `Signal Loss`를 복호화하여 표시한다.
복호화와 글자 블링크가 끝난 뒤 기본 1초를 유지하고 아머 내용과 HUDSurface를 Collapsed로 전환한다.
전체 타겟 이름·HP나 다른 아머 인포는 유지한다.

## BP 조절

아머 레이아웃 BP(WBP_ArmorInfoLayout)의 Class Defaults에서
`Target Info / Armor / Signal Loss`를 사용한다.

- Signal Loss Text: 표시 문구. 기본 Signal Loss.
- Signal Loss Color: 복호화 중부터 유지 구간까지의 문구 색. 기본 빨강이며 런타임 BP 변경도 반영한다.
- Signal Loss Reveal Duration: 별도 복호화 시간. 기본 0.35초.
- Signal Loss Hold Duration: 복호화·생성/완료 블링크가 모두 끝난 뒤 유지 시간. 기본 1초.

문자 셔플·생성·완료 블링크·미복원 투명도는 기존 복호화 경로를 재사용한다.
Ver/Hor의 기존 ArmorName을 사용하므로 위젯 추가나 레이아웃 변경은 필요 없다.
재생/모델 교체/위젯 종료 시 이전 텍스트 색(알파 포함)을 복원한다.
신호 소멸 중에는 현재 위치를 유지하며 새 마커/합류 이동을 실행하지 않는다.

이미 파괴된 아머를 새로 락온하면 바로 Collapsed로 유지한다.
한 번도 배치되지 않은 아머도 화면 원점에 문구를 생성하지 않는다.
쉴드가 다시 생기면 파괴 상태를 해제하고 기존 이름과 일반 표시 경로로 복귀한다.
월드가 멈추면 복호화와 유지 시간도 멈춘다.
