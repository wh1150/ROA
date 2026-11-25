# 진행 현황
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 사용자 미커밋 변경 포함.

- 완료: 실제 스킬 WBP 참조한 M_UI_TunnelPerspective line/ring width 분리.
- 완료: RingWidth(Rings), default -1 fallback. 스킬 MI는0.015로 초기화하여 외형 유지.
- 확인: 원본/MI 저장 성공, 두 값0.015 재조회. 셰이더 재컴파일 실행.
- 미실행: PIE 시각 검증, 사용자 두께 조정/다른MI 테스트. C++ 수정 없음.
- 다음: 스킬 MI의 Lines/LineWidth와 Rings/RingWidth를 각각 조절해 독립 반영 확인.
