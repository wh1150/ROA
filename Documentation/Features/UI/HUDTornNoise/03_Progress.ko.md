# 진행도

## 최종 요구 — 모든 노이즈 프로필 통합

- 사망 전용 강도/증가시간/커브 제거. 네 노이즈 모두 Start Strength / End Strength / Duration / Curve로 통일.
- C++ GetNoiseStrength 및 UpdateNoise 공통화. 사망 여부에 따른 강도 계산 분기 제거.
- 머티리얼의 Death 전용 입력·숨겨진 감쇠식·미사용 NoiseDuration 노드 제거. 현재 강도 하나만 수신한다.
- 기존 BP 시작값·기간 스냅샷: Saved/NoiseProfilesBeforeUnify.json. 종료는 일반0/사망2, 사망 Curve는 기존 값 이관.
- 빌드 성공: Saved/Logs/HUDNoiseProfiles_Build.log. BP 컴파일 오류 0, 저장 성공.
- `Ter.UI.HUDNoise.DeathPresentation` 성공: 네 프로필을 순회하며 시작값·선형/커브 보간·종료값·기간 종료·MID 반영과 시작0 증가를 같은 경로로 검사했다.
- BP 기존 시작/기간(.15/.4, .45/.8, .7/1, 1/2) 유지, 일반 종료0/사망 종료2, 사망 전용 Native 속성 3개 제거 확인.
- 셰이더에서 Death 분기 및 미사용 입력 제거 확인. 해당 머티리얼 컴파일 오류 로그 없음. 실제 화면의 최종 시각 비교는 별도다.
- 자동화 이후 NarshaMCP.BenchmarkMode 0 해제 명령 및 상태 복구 완료.

아래 사망 전용 속성 기록은 이전 구현 이력이며, 현재 설정 방법은 01_Handoff의 공통 프로필을 따른다.

## 사망 노이즈 시작·종료 강도와 커브

- 구현: 시작값은 기존 DeathNoise.Strength, 독립 종료 강도 기본2, 보간 시간 기본0.5초, 선택 커브(None은 선형).
- C++/셰이더 강도1 상한 제거, 일반 피격 감쇠 유지, Dropout 최종 제한.
- 시작0 증가·강한 피격 이후 사망 우선·MID 진행률·커브·종료 경계 테스트 추가.
- 빌드 성공: Saved/Logs/HUDDeathNoiseCurve_Build.log.
- 머티리얼 Runtime Death 입력을 DeathGrowthEnabled / DeathEndStrength / DeathGrowthProgress로 연결하고 저장했다. BP 시작 Strength=1, 기존 Duration=2 유지, 종료=2, 보간시간=.5, 커브=None 확인. BP 컴파일 오류 0 및 저장 성공 로그 확인.
- `Ter.UI.HUDNoise.DeathPresentation` 성공: 1 초과 강도, 사망 우선, 시작0 증가, 독립 종료값, 선형/커브 진행률 및 종료 경계 확인.
- 머티리얼 재컴파일 후 해당 셰이더 오류 로그 없음. 실제 화면의 최종 강도·곡선 느낌은 직접 시각 검증하지 않았다.
- 자동화 후 NarshaMCP.BenchmarkMode 0 실행으로 도구 상태를 해제했다.

- 후속 요구 정정: 사망 HUD 시작 대기 DeathBlinkDelay 0.5초 추가, 블링크 시간은 0.45초로 복원. 대기·경계 프레임·대기+소멸 완료·0초 소멸의 지연 적용 회귀 검사 추가.
- `Saved/Logs/HUDDeathDelay_Build.log` 빌드 성공, `Ter.UI.HUDNoise.DeathPresentation` 성공. BP 값 0.5 / 0.45 / 3 확인, 컴파일 오류 0, 저장 성공 로그 확인.
- 자동화 후 NarshaMCP.BenchmarkMode 0 실행 및 DISABLED 로그 확인. 실제 사망 장면의 시각 확인은 별도다.

- 2026-10-29: WBP_TerUIRootLayout 사망 소멸 0.45초 → 0.7초, 점멸 3회 유지. BP 컴파일 오류 0, 저장 및 적용 값 재조회 확인. 자동화 테스트·벤치마크 모드 실행 없음. 실제 사망 화면은 이번 값 조정 후 별도 확인하지 않았다.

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


## 전체 HUD Noise Surface 이관

- 구현: TerHUDNoiseSurfaceWidget, WBP_HUDNoiseSurface에 기존 노이즈·사망 처리 이동.
- 구현: 기존 루트 부모 복귀 및 불필요한 TerHUDNoiseRootLayout 제거. BP NamedSlot으로 HUDGroup 탑재.
- 보존: 네 이벤트 프로필·커브·사망 대기/기간/횟수, 메뉴/모달 제외, 기존 Experience 등록.
- 검증 완료: 기존 클래스 제거 후 TerGameEditor 빌드 성공. Ter.UI.HUDNoise.DeathPresentation 성공.
- PIE 검증: 단일 Noise Surface/HUDContent 연결, 실제 Pawn 라우터 요청 후 Hit=0.15 / ShieldBreak=0.7 / Death=0.7 반영.
- PIE 검증: 일시정지 시 NoiseAge 유지, 해제 후 사망 HUD Collapsed/Opacity 0, MenuLayer는 별도 표시 유지.
- BP 검증: Root/NoiseSurface BS_UP_TO_DATE. 기존 프로필·커브·사망 1.3초 대기/0.2초 점멸/3회 보존.
- 자동 테스트는 Pawn 표시 초기화와 프로필·커브·완료 동작을 검증한다. 실제 리스폰 입력 전체 흐름은 이번에 별도 재현하지 않음.
- 정적 비용 확인: 기존 전체 HUD Retainer 하나를 교체, 추가 전체 화면 캡처 없음. 실제 CPU/GPU 성능 측정은 미실행.
