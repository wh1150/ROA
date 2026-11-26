# 최신 진행 현황
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 사용자 미커밋 포함.
- 최신 구현: 실제 헥사Progress0.85~1에 참조 Background opacity0~1. BaseDelay/Duration은 legacy fallback에만 사용.
- 최신 구현: 배경 면 보간 중 RingProjection 전체 숨김. Hex종료+RingRevealDelay 이후 그룹별 비순차 블링크(기본 순서 셔플, override우선).
- 보존: 라인/닷 등장 및 블링크 병행, 습득4회전/속도 커브, 닫기 역재생/opacity·각도 복구, 현재 WBP 레이아웃/참조.
- BP 추가: BackdropFadeStartProgress0.85, bRandomizeRingRevealOrder=true. 기존 timing속성/저장값 보존. 에셋 수정 없음.
- 확인: 시간식/가드/중복열기·복구 경로 정적 검토. 소스 whitespace 검사.
- 미실행: C++ 빌드/UHT, PIE 0.85~1 배경만 표시·이후 비순차 링, 재오픈/닫기/커브 조합 시각검증.
- 차단 없음. 다음: 사용자 빌드/재시작 후 HexDuration을 길게 두고 단계별 확인.

- 2026-11-19 최신 변경: 배경 원근라인과 참조 라인은 블링크 제거. 점만 DotOpacity/닷 장식 opacity로 블링크하며 링 그룹은 유지. 스킬 노드는 PlayLineIntro와 함께 페이드 인(상세 문서 SkillLearnProgress). 빌드/PIE 미실행.
