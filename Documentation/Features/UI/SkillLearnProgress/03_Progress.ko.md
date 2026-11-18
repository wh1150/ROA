# 현재 진행 현황
기준 develop / 4763f7457f6861a9fcf23ff33f5ca86dc201dbbf. 갱신 2026-11-19 KST. 시작 clean, 이번 정리 변경은 미커밋.

## 리베이스 후 재정리
- 확인: 최신 소스/작업트리/문서 재대조. 기존 파일 분리 유지, 노드 LearnedByDefault 기반 DefaultSkillSet 동기화 추가 확인.
- 완료: 습득 상태·연결선 도착·홀드 진행 멤버를 TerSkillTreeStates.cpp로 분리. NativeTick 연출 루프 추출.
- 완료: 명명된 검색/삭제 helper로 두 lambda 정리, 기존 capacity/요소 순서 유지. 종료 pair는 StopLinePresentation으로 통합.
- 보존: 기본 스킬 세트 동기화와 리베이스 변경, 열기/닫기/홀드/연결선색/노드페이드/관련노드 회피, BP 공개 이름/타입/기본값. WBP/MI/입력/View Binding 수정 없음.
- 정적 확인: 이동한 핵심 함수/SyncDefaultSkillSet 본문 일치, 상태 판정 helper 치환 외 문장 동일, 정의 중복/공백 없음, 새 번역단위 직접 include 검토.
- 미실행: 정리 후 C++ 빌드/UHT/자동테스트/PIE. 성능 수치 미측정.
- 삭제 검토: 기존 helper/에셋 삭제 없음. 전체 프로젝트 자산 미사용 검증은 수행하지 않음.
- 차단 없음. 다음: 사용자 빌드/재시작 후 기본 스킬·습득·배치·열기/닫기·재진입 회귀 확인.
