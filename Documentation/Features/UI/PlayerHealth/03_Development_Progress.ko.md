# 플레이어 체력 HUD 진행도

## 2026-10-15

- 구현 완료: 체력 변경/초기 요청 태그와 메시지, PlayerState GAS 구독·발행·해제.
- 구현 완료: PlayerHealthViewModel HP/MaxHP/HPPercent 및 표시 텍스트, 소유자 필터·초기 요청.
- 검증 완료: PlayerHealthMessages-build.log에서 TerGameEditor 빌드 성공.
- 검증 완료: PlayerHealth/PlayerCombat/TargetInfo 자동화 테스트 9개 성공.
- 구현 완료: 기존 PlayerStateWidget에 Create Instance ViewModel과 Percent/Text MVVM 연결.
- 검증 완료: 관련 HUD BP 컴파일 오류 0개, PIE 초기 GAS 100/100 → VM 100/100,
  HPPercent 1.0 → 바 1.0 및 텍스트 `100 / 100` 일치.
- 검증 범위: GAS 값 변경·소유자 필터·재구독은 자동화, 실제 HUD 초기 연결은 PIE 확인.
- 레이아웃 및 기존 Combat/TargetInfo 데이터 계약은 변경하지 않는다.
