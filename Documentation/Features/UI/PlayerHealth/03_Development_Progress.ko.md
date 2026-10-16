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
# 재생 쉴드 추가 (2026-10-16)

- 구현 완료: 기존 Health 스냅샷에 재생 쉴드 현재/최대값 포함.
- 구현 완료: PlayerState GAS 쉴드 델리게이트 구독·발행·해제.
- 구현 완료: 기존 VM의 현재/최대/비율 FieldNotify, 초기 요청·소유자 필터·재구독 재사용.
- 문서 완료: Image_76 GetDynamicMaterial → Percent와 MVVM 목적지 함수 연결 안내.
- 검증 완료: RegenerativeArmorMVVM 에디터 타깃 빌드 성공.
- 검증 완료: PlayerHealth/CombatHUD 자동화 테스트 2개 성공.
  실제 GAS 쉴드 피해·회복·최대값·0용량·소유자 필터·재구독 스냅샷·비율 FieldNotify 확인.
- 미검증: 사용자가 연결할 머티리얼 BP 함수와 화면 표시, 패키징 타깃 빌드.
- BP/머티리얼 바인딩은 사용자 작성 대상으로 남긴다.

## 2026-10-16 재생 쉴드 표시 보간

- 구현 완료: 기존 MVVM 목적지 ApplyShieldPercent를 유지하고 BP 표시 보간 추가.
- 구현 완료: ShieldBlendDuration 기본 0.2초 노출, 재요청 시 현재 표시값에서 재시작.
- 검증 완료: BP 컴파일 오류 0개, 기존 HP/쉴드 MVVM 바인딩 유지 확인.
- 검증 완료: 임시 위젯 객체에서 실제 BP 함수를 호출하여 0.1초 후 표시값/MID Percent
  모두 0.5, 동일 목표의 경과시간 유지, 도중 반전, 완료, 시간 0, 입력 범위 제한 확인.
- 미검증: 실제 PIE 화면에서 시각적 확인 및 패키징 실행.
- 변경 범위: WBP_PlayerStateWidget 및 본 문서 3종. 기존 머티리얼·레이아웃 유지.
