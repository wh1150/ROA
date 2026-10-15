# 진행도

## 2026-10-15

- 구현 완료: 기존 AttackStarted 메시지 재사용, 소유자 필터, 표시 상태 및 재예약 타이머.
- 구현 완료: 구독·타이머 수명 정리, FieldNotify HUDOpacity.
- 요구 변경: BP 페이드/델리게이트 대신 HUDOpacity → RenderOpacity 직접 MVVM 바인딩.
- 진행 중: 최종 Opacity 버전 빌드·자동화 테스트, BP 직접 바인딩 및 PIE 확인.
- 다음 단계: 연결 결과와 검증 로그를 기록한다.

## HP 변경 표시 추가

- 구현 완료: 기존 체력 라우터 메시지 구독 및 초기 스냅샷 요청.
- 구현 완료: 소유 PlayerState/실제 HP 변경 필터, 공격·HP 공통 표시 및 타이머 갱신.
- 구현 완료: 초기·MaxHP-only·중복 메시지 제외, 해제 시 캐시·구독 정리.
- 검증 완료: CombatHUDHealth-build.log에서 TerGameEditor 빌드 성공.
- 검증 완료: CombatHUD/PlayerHealth 자동화 테스트 2개 성공.
  초기 체력·다른 소유자·MaxHP-only 제외, 피해 표시, 회복 타이머 갱신,
  중복 메시지의 대기 시간 미연장, 해제·재구독 및 기존 GAS 체력 전달 확인.
- 검증 범위: 라우터·ViewModel·GAS 자동화 검증. 실제 PIE 화면은 이번 변경에서 확인하지 않음.
- BP 위젯·바인딩·레이아웃은 수정하지 않는다.
