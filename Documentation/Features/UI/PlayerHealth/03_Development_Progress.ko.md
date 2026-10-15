# 플레이어 체력 HUD 진행도

## 2026-10-15

- 구현 완료: 체력 변경/초기 요청 태그와 메시지, PlayerState GAS 구독·발행·해제.
- 구현 완료: PlayerHealthViewModel HP/MaxHP/HPPercent 및 표시 텍스트, 소유자 필터·초기 요청.
- 검증 완료: PlayerHealthMessages-build.log에서 TerGameEditor 빌드 성공.
- 진행 중: 자동화 테스트, 실제 PlayerStateWidget MVVM 연결과 PIE 확인.
- 레이아웃 및 기존 Combat/TargetInfo 데이터 계약은 변경하지 않는다.
