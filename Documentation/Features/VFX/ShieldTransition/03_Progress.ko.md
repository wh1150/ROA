# 진행도

- 기획/이벤트 확인 완료: 생성 완료=파괴 후 최대치 복원, 파괴 시 역진행. 중앙부터 바깥 확산.
- 구현: 프로젝트 PP M/MI, 경계 왜곡·비네팅·페이드, GAS 이벤트 연결 및 로컬 카메라 소유권/정리.
- 검증 완료: 최종 네이티브 빌드 Succeeded (Saved/Logs/ShieldTransitionPP_VerifyBuild.log). 플레이어 BP와 SchoolGirl 상속 MI 확인, 관련 BP 컴파일 오류 0.
- PIE 실제 GAS 속성 변경 13개 검증 통과 (Saved/TEST_ShieldTransitionPP.json): 초기 미실행, 파괴 역방향, 부분 재생 미실행, 최대치 복원 정방향, BP 시간 일치, 페이드 후 제거, 반복 재생, 진행 중 반전, 일시정지 유지.
- 기존 Automation 실행기는 PIE를 종료하여 테스트 전제조건 실패. 이를 기능 성공으로 계산하지 않고 별도의 PIE 직접 GAS 검증으로 확인했다.
- 시각적 왜곡 강도·화면 비율별 최종 아트 검수와 패키징은 미검증.
- 실제 GPU 비용은 미측정. 최종 시각 강도는 MI에서 조절한다.

- 후속 시각 확인: 최종 카메라 PP에서 흑백 삼각형 마스크와 실제 UV 왜곡을 각각 확인. 임시 디버그 출력은 제거하고 원래 왜곡 출력을 복원·저장했다. MI 강도/경계 폭을 보정했다. 검증용 시간 배율은 1로 복원하고 PIE 종료.

- 푸른빛 구현·검증 완료: MI TintColor/TintStrength 노출, 셰이더 컴파일·11개 입력 연결·PIE 화면 확인. 중심부 제외와 측면 삼각형 푸른빛 확인. 사용자 DistortionPixels=48 등 기존 MI 설정 보존. 시간 배율 1 복원 및 PIE 종료.

- 후속 생성/파괴 색·시간 분리 완료: TintColor/BreakTintColor, Restore/Break별 진행 및 fade. 기존 BP 시간값 보존 확인. 최종 빌드 Succeeded(HUDShieldColorTiming_VerifyBuild.log), BP 컴파일 오류 0, PIE 12개 확인 통과(TEST_HUDShieldColorTiming.json). 파괴 기본 주황빛, 생성 기존색 유지.

- 파괴색 문제 조사 완료: 실제 BreakTintColor 선택과 MID 전달은 정상이었고 공용 가산 강도로 어두운 붉은색이 약하게 보였음. 런타임 임시 녹색으로 출력 분기 확인 후 원래 값 복원.
- BreakTintStrength 기본 0.3 추가 및 생성 TintStrength와 분리. 사용자 BreakTintColor/기존 MI 오버라이드 보존. 셰이더 컴파일, 최종 네이티브 빌드 Succeeded, PIE 13개 검증 통과 (Saved/TEST_ShieldedHitNoise.json). 검증 PIE 종료. 최종 색감 아트 검수 및 패키징은 미실행.

- 파괴 진행 커브 구현: BreakProgressCurve BP 속성, 커브 결과 기반 중단/반전, MID ProgressOverride 입력. 커브 미지정은 기존 셰이더 선형 진행 유지. 머티리얼 저장 완료. 네이티브 커브/완료/반전 테스트 추가. 빌드·테스트 실행은 미저장 사용자 에셋 저장/에디터 재시작 확인 대기 중으로 미검증.

- 후속 빌드 오류 C4458 수정: UCameraModifier::Alpha와 충돌하던 지역변수를 CurveProgress로 변경. 컴파일/링크 완료 및 재검증 Result: Succeeded (Saved/Logs/ShieldCurveShadowFix_VerifyBuild.log).

- 네이티브 자동 테스트 Ter.Camera.ShieldTransition.Curve 성공 (Saved/Logs/ShieldCurveShadowFix_Test.log). 커브 미지정 선형, 정규화 커브 출력, 완료/페이드 최종값, 현재 출력에서 반전, 생성 선형 유지 검증. 실제 GPU 시각 확인은 별도 미실행.

- 생성 진행 커브 분리 구현 완료: RestoreProgressCurve BP 속성과 방향별 전달. 생성/파괴 곡선 독립성 및 생성 완료 경계를 기존 네이티브 테스트에 추가했다. 관련 C++ 컴파일은 통과했으나 열린 Ter 에디터가 DLL을 점유해 링크 LNK1104로 빌드 완료 실패 (Saved/Logs/ShieldRestoreCurve_RetryBuild.log). 저장/에디터 종료 확인 후 최종 빌드 및 새 테스트 실행 필요. 기존 테스트 성공을 이번 변경의 검증으로 간주하지 않는다.

- 에디터 저장/종료 후 최종 빌드 Succeeded (Saved/Logs/ShieldRestoreCurve_FinalBuild.log). 확장한 Ter.Camera.ShieldTransition.Curve 자동 테스트 Success (Saved/Logs/ShieldRestoreCurve_Test.log): 생성·파괴 서로 다른 커브, 완료값, 선형 폴백, 반전 경로 검증. 실제 화면 시각 검수는 미실행. 위 링크 점유 문제는 해소됨.

## 최근 쉴드 전환 코드 정리 검증 (2026-10-27)
- 완료: 정지/같은 시간의 커브 재평가 및 완료 후 평가 생략, 프레임 파라미터 FName 재사용, 호출당 월드/현재 시간 공유, 중첩 삼항식 정리. 캐시 Play마다 초기화/완료 시 참조 정리 유지.
- BP Restore/Break 속성을 시간·커브·페이드 순서로 모으고 시간 단위/툴팁 정리. 속성명/저장값/기본값/에셋 변경 없음.
- 빌드 Succeeded: Saved/Logs/HUDEffectsCleanup_Build.log. Ter.Camera.ShieldTransition.Curve 및 Ter.UI.HUDNoise.DeathPresentation 두 자동 테스트 모두 Success (Saved/Logs/HUDEffectsCleanup_Test.log). 생성/파괴 독립, 선형 폴백, 완료/반전 동작 확인.
- 실제 커브 평가 횟수 감소는 코드 경로로 확인했으며 CPU/GPU 시간 향상은 미측정. 실제 화면 아트 검수/패키징은 미실행.
