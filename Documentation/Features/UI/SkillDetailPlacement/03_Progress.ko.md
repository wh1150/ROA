# 진행 현황
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 기존 사용자 미커밋 변경 포함.

- 확인: live TerGame.uproject, WBP_SkillScreen FollowNode 모드지만 DetailBox는OverlaySlot이라 기존 Canvas경로가 배치를 못하던 상태.
- 완료: Overlay FollowNode 배치, 좌우 후보의 선택/연관 그래프 노드 가림 비용 비교, 가까운 관계 우선, 화면 경계 제한.
- 완료: 방향 전환 임계값, 관계/가림 점수 캐시, Rebuild/선택 변경 무효화, BP Detail Panel 설정 노출.
- 보존: NodeOffset/Docked 수동 모드, WBP 레이아웃/크기/데이터 View Binding. 에셋 변경 없음.
- 확인: 신규 경로/좌표 변환/부모 선행 graph거리 계산 및 엔진 API 정적 검토. 대상 diff whitespace 확인.
- 미실행: C++ 빌드/UHT, PIE 좌우/가장자리/줌·스크롤/반복열기/성능 검증.
- 차단 없음. 다음: 사용자 빌드/재시작 후 관련 분기 가림/안정성 확인.
# 스킬 상세 키 힌트 연결

develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

선택 메시지, 키 힌트 및 레이아웃 연결을 구현했다. 소스와 WBP 저장 파일의 위젯 이름 확인 완료. 빌드와 PIE 미실행.

## 스킬 키 연속 입력 횟수

기준 develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

마크업 대표 사례 3개와 diff를 확인했다. 에셋 이름 및 현재 데코레이터 매핑은 저장 파일로 확인했다. 빌드와 PIE는 미실행이다.

2026-12-09 KST · develop / 266a89c99 · 미커밋. GSC의 태그 직후 x4와 공백 뒤 X4를 모두 인식하고 Slate가 읽을 수 있는 속성 이름을 사용한다. 실제 Burst4 데이터와 파싱 대조 완료. 빌드·PIE 미실행.

2026-12-09 KST · develop / 266a89c99 · 미커밋. 스킬 엔트리 인스턴스의 기본 mouse_left 아이콘을 해제하고 실제 액션 매핑을 적용한다. Weapon1과 Weapon2가 각각의 아이콘을 표시하는지 PIE에서 확인할 수 있다. 빌드·PIE 미실행.
