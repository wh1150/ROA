# HUD 머티리얼 정리 진행도

2026-10-19

- 완료: HUD 39개 머티리얼 관련 에셋·33개 참조 패키지 조사, 경로 충돌 검사, 백업.
- 완료: 공통 스타일 폴더 이동 및 이동 직후 클래스·MI 부모·오버라이드 검증.
- 완료: neutral MI 6개 및 4개 BP 직접 부모 참조 교체.
- 완료: C++ 2개 리소스 경로, 기존 에디터 스크립트 5개의 경로 갱신.
- 검증 완료: 39개 목적지 로드, 옛 HUD 폴더 실제 Material/MI/MF 잔류 0개.
- 검증 완료: 관련 BP 8개 컴파일 BS_UP_TO_DATE.
- 확인: MI_TargetInfo_Grid의 후속 부모 변경은 사용자 작업이므로 유지.
- 검증 완료: C++ Live Coding 빌드 성공(에디터 로그의 patch applied 및 live coding succeeded 확인).
- 검증 완료: Ter.UI.TargetInfo 자동화 테스트 8개 성공.
- 검증 완료: 기본 MI 6개 오버라이드 없음 및 BP 연결 9곳의 MI 참조 확인.
- 검증 완료: 현재 옛 HUD 폴더의 리디렉터도 0개. 엔진 rename 처리 후 상태이며 별도 수동 삭제는 하지 않았다.
- 미검증: 새 패키징/Cook, PIE에서 전체 화면 외형 비교.

검사 로그와 manifest는 Saved/HUDMaterialMigration, 이력에 남는 경로표는 AssetMoves.json을 참조한다. 무관한 기존 사용자 변경은 정리/커밋하지 않는다.
