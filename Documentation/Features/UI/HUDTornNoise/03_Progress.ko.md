# 진행도

- 요구/트리거 확인 완료: 실제 피격/쉴드 파괴/사망, 메시지 라우터.
- 구현 완료: 라우터 발행, 루트 수신 및 수명, UI 가로 찢김 머티리얼, BP Retainer 배치/연결.
- 검증 완료: 셰이더 컴파일, 최종 네이티브 빌드 Succeeded (Saved/Logs/HUDTornNoise_FinalVerifyBuild.log), 루트 BP 컴파일 오류 0.
- 라우터 요청 기반 PIE 검증 14개 통과 (Saved/TEST_HUDTornNoise.json): 강도/시간, 강한 이벤트 우선순위, 중앙 4줄 설정, Menu/Modal 제외, 평상시 캡처 우회, 완료/재실행, 일시정지.
- 사용자 실제 화면 확인: HUD와 노이즈가 보인다고 확인받음. 자동 캡처/Geometry 조회는 0 크기로 나와 시각 성공 근거로 사용하지 않았다.
- 검증 중 임시 TEST 텍스트가 Undo TransBuffer에 PIE 객체를 남겨 에디터 종료 발생. 임시 항목은 제품 BP에 저장하지 않았고 제거 후 새 에디터 세션에서 재검증했다.
- 실제 전투 발행 경로는 코드로 추적 확인. 자동 테스트는 RequestNoise를 통해 동일 라우터로 발행했으며 실전 타격 3종 자동 재현은 별도 미실행.
- 성능 수치 및 패키징 검증은 아직 수행하지 않음.

- 후속 색수차: ChromaticPixels(기본 2.5) 추가. 셰이더 컴파일 및 라우터 수신 MID 값 확인 완료. 0이면 추가 샘플 생략. 실제 색수차 강도에 대한 최종 아트 검수는 별도.

- 쉴드 유무에 따른 피격 단계 분리 완료: Shielded Hit / Unshielded Hit / Shield Break / Death. 기존 Hit enum 값과 사용자 설정 0.3 / 0.4초 보존. 실제 피해 해결 경로의 잔여 재생쉴드를 기준으로 라우터 발행하며 추가 Tick 없음.
- 최종 빌드 Succeeded (Saved/Logs/ShieldedHitNoise_VerifyBuild.log), 플레이어/루트 BP 컴파일 오류 0, 라우터·프로필·파괴색 관련 PIE 13개 검증 통과 (Saved/TEST_ShieldedHitNoise.json). 실제 전투 타격 재현 및 패키징은 미실행.

- 사망 HUD 종료 코드 구현: Death 메시지 → 공통 블링크 → HUDNoiseRetainer Collapsed. BP 시간/횟수 노출, 타겟·아머를 포함하고 Menu/Modal 제외. 중복 요청 차단/새 Pawn 초기화/월드 정지 반영. 빌드 및 PIE 확인은 에디터 재시작 대기 중으로 미검증.

- 사망 HUD 종료 변경 포함 네이티브 빌드 성공 확인 (Saved/Logs/ShieldCurveShadowFix_VerifyBuild.log). 실제 사망/락온 화면의 블링크 시각 검증은 아직 미실행.

## 최근 HUD 코드 정리 검증 (2026-10-27)
- 완료: 메시지/프로필/시작/시간 갱신/사망 종료 책임 분리, 비활성 구간의 불필요한 시간 조회 제거, Retainer 재생성 후 MID 갱신, API·설정·상태 선언/주석 정리. BP 속성명/설정/계층 변경 없음.
- 현재 HEAD의 피격 노이즈 발행 if 블록에 누락된 닫는 중괄호 복구. 전투 후속 처리와 사망 판정이 원래 함수 범위에서 실행되도록 함.
- 빌드 Succeeded: Saved/Logs/HUDEffectsCleanup_Build.log. 자동 테스트 Ter.UI.HUDNoise.DeathPresentation Success: 블링크 on/off, 조기 Collapse 방지, 완료 1회 처리, Reset, 0초, MI 없는 종료, 4개 프로필 분리 확인.
- 화면 캡처/실제 사망 전투/패키징은 이번 정리에서 미검증. CPU/GPU 시간은 미측정.
- 이전 테스트에도 있던 M_InventoryBodyLeaders/M_TargetInfoLeader 기본 참조 누락 로그는 이번 변경과 별개이며 수정하지 않음.
