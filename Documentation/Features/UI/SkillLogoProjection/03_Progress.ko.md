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

## Idle 전체 보기 범위

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

Idle 영역 및 캔버스 기준점 설정을 C++에 추가했다. 변경 범위 diff 및 엔진 벡터 API 확인 완료. WBP 값 입력, 빌드 및 PIE는 미실행.

## 세 시작 노드의 원호 배치

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

원본을 Saved/SkillTreeArcBackup에 백업했다. WBP 컴파일·저장 성공과 세 슬롯 좌표 재조회 완료. PIE는 미실행.

## WBP Skill Tree 고정 배치 경계

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

기준 스페이서 추가, WBP 컴파일·저장과 슬롯 값 재조회 확인. C++ 빌드와 PIE 미실행.

2026-12-10 KST · develop / 266a89c99 · 미커밋. SkillTreeLayoutBounds는 Canvas Slot의 고정·스트레치 앵커와 Size To Content를 해석한다. Size Box의 Width Override 및 Height Override는 Size To Content를 켜면 사용한다. WBP 에셋 복원 및 빌드·PIE는 미수행.
