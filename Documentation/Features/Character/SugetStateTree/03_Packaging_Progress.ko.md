# 패키징 오류 수정 진행도

## 2026-10-15

- 원인 확인: 컴포넌트 GetActiveStateNames는 WITH_GAMEPLAY_DEBUGGER 조건부 선언.
- 영향 확인: 프로젝트 호출부는 BP 공개 함수와 기존 StateTree 자동화 테스트.
- 구현 완료: 디버거 래퍼 의존을 제거하고 동일한 const 실행 컨텍스트 조회 사용.
- 검증 완료: TerGame Win64 Development 빌드 성공(SugetStateNames-game-build.log).
- 검증 범위: 원래 오류가 발생한 게임 타깃 컴파일·링크. 전체 Cook/패키징 및 PIE는 실행하지 않음.
- 범위 밖 발견: TerScanMarkerWidget.cpp의 Direction 초기화 C4701 경고는 수정하지 않음.
- 스게봇 행동·BP 에셋·사용자 변경 에셋은 수정하지 않는다.
