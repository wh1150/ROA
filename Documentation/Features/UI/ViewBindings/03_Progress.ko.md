# UI View Binding 진행도

## 2026-10-24

- 확인 완료: HUD의 HP·재생 쉴드·HUD 불투명도는 이미 BP View Binding을 사용한다.
- 소스 구현 완료: 인벤토리 native 표시 구독 제거, 전체/후보 원본 목록 FieldNotify 제공, BP 모델 주입 API.
- 소스 구현 완료: TargetInfo 표시용 텍스트 getter와 복호화 목적지 함수 분리.
- 소스 구현 완료: ArmorInfo 주요 필드 native 구독 제거, BP Manual 소스 이벤트와 바인딩 목적지 함수 제공.
- 비용 점검: 새 Tick 없음. 인벤토리 표시 목록이 동일하면 View Binding 갱신을 생략한다. 게이지·텍스트 완료 상태의 기존 변경값 방어를 유지한다. 시간 단위 성능 개선은 측정하지 않았다.
- 검증 진행 중: 정상 빌드, 실제 WBP 연결·컴파일, TargetInfo 자동화, 인벤토리 PIE 회귀 검사.
