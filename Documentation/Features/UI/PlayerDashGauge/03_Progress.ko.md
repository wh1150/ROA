# 진행도

- [x] 기존 쉴드 ViewModel/바인딩/변경된 Image 이름 및 MI 파라미터 확인
- [x] 대쉬 소모·충전 메시지와 요청 스냅샷, 최대 횟수 GAS 변경 감지
- [x] ViewModel FieldNotify와 소유 Pawn 필터/구독 해제
- [x] C++ 빌드: PlayerStateGauge_Build.log Succeeded
- [x] 실제 BP View Binding과 MID 초기화 연결/컴파일 오류 0
- [x] GAS/라우터/수명 자동 테스트: Ter.UI.PlayerHealth.GASMessagesAndLifecycle Success
- [x] HUDTest PIE: 재생 쉴드 50/50 → Percent 1 / SegmentCount 5,
  대쉬 2/2 → Percent 1 / SegmentCount 2
- [x] 쉴드/대쉬 감소·회복 보간 함수의 중간값(0.5)과 종료값(0/1) MID 확인

## 추가 요청

- [x] 대쉬 소모/충전 보간 기본값 0.08초
- [x] 실제 Dash Ability.CanActivateAbility 상태를 메시지로 전달
- [x] 상태 태그 변경을 다음 Tick 한 번으로 합치고 동일 상태 발행 생략
- [x] 공통 게이지 Desaturation 파라미터(기본 0) 추가
- [x] PlayerDashAvailability_Build.log Succeeded
- [x] bCanDash View Binding 및 채도 보간(0↔0.5, 기본 0.12초) BP 연결
- [x] 확장 Ter.UI.PlayerHealth.GASMessagesAndLifecycle Success (12:56:01 UTC)
- [x] 채도 MID 직접 검사: 불가 진입 중간 0.25 → 0.5, 가능 복귀 중간 0.25 → 0
- [x] 실제 HUD의 대쉬 비율과 탈색 목표 전달 확인
- [x] 사용자 실제 동작 확인: “ㅇㅋ 잘 돼”

에디터 재시작의 Restore Packages 모달은 사용자에게 복원 생략 승인을 받은 뒤 해소되었다.
최종 BP 컴파일 오류 0, 바인딩 7개, 수량 0.08초·채도 0.12초 설정 확인.
실제 전투 상태 전체 조합을 자동 재현하지는 않았다. 사용자의 실행 확인과 MID 보간 검증을 구분한다.

## 불가 밝기 후속 변경

- [x] DashUnavailableBrightness 기본 0.7, 공통 material Brightness 기본 1
- [x] 기존 채도 보간 상태를 공유하여 밝기 1↔0.7 전환 및 초기화 연결
- [x] BP 컴파일 오류 0, C++ 변경/빌드/재시작 없음
- [x] PIE MID 확인: 밝기 1 → 중간 0.85 → 불가 0.7 → 가능 1,
  같은 중간 시점의 탈색 0.25 확인. 쉴드 Brightness는 1로 유지됨.

범위 밖 경고나 실제 전투 수치/프로필/레이아웃은 변경하지 않는다.
