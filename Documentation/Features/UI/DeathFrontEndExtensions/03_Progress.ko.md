# 진행도

## 완료
- 기존 Death/Reboot 클래스 유지, 컨트롤러 직접 생성·Push·Viewport 연결 제거.
- 주입된 인스턴스 수명 등록과 GAS/리스폰 상태 전달.
- Reboot Designer TransitionImage 연결, Death 활성화/비활성화 Visibility 설정.
- MainExperience FrontEnd 호스트 연결.
- 기존 Full 포인트 재사용: Overlay, 엔트리 가로/세로 Fill, Padding=0, SpacingPattern=[(0,0)].
- 추가했던 Extension_Death / Extension_Reboot 제거 및 불필요한 전용 태그 삭제.
- 두 Extension 항목은 Ter.UI.Extension.MainMenu.Full, Death Priority=100 / Reboot Priority=200.

## 검증
- C++ 최종 빌드 성공: Saved/Logs/DeathFrontEndExtensions_FinalBuild.log.
- 최초 이관 시 사망→리스폰 2회 연속 상태/소유/재사용 검사 18개 통과: Saved/TEST_DeathFrontEndExtensions.json.
- 해당 PIE 검사는 HUDTest 스폰 충돌을 피하기 위해 PIE 안의 PlayerStart만 이동했으며 원본 맵에는 저장하지 않았다.
- Full 통합 최초 저장은 중복 에디터의 Error 32로 실패. 사용자 종료 후 재시도하여 두 에셋 save_asset=True 및 BP 컴파일 성공을 확인했다.
- Saved/Logs/DeathFullExtension_SaveVerified.log: DEATH_FULL_EXTENSION_SAVE_AND_VALIDATION_SUCCESS. Overlay, Fill/Fill, 0 간격 패턴, 패딩 각 변 0, 전용 포인트 제거, 두 위젯의 Full 태그 연결 검증.
- git diff --check 통과.

## 미검증
- Full 통합 후 실제 게임 화면의 시각적 결과/해상도별 전체 화면 채움은 아직 직접 확인하지 않았다.
- 이전 자동화 환경에서 캐시된 Slate geometry가 0이어서 상태 검사와 시각적 검증을 구분한다.
- Narsha BenchmarkMode를 사용하지 않았다.

## 텍스트 복호화 작업
- [x] 기존 공용 복호화 연결: Death 제목/오류 설명/로그/리스폰 안내, Reboot 로그.
- [x] DeathIntro의 충돌하는 텍스트 opacity 트랙만 제거.
- [x] BP 설정 노출 및 공용 StopAll로 종료·재사용 정리.
- [x] C++ 빌드 성공: DeathRebootTextReveal_Build.log.
- [x] SharedTextReveal 자동화 테스트 Success 및 새 Native 속성으로 두 BP 컴파일·저장.

- DeathRebootTextReveal_Test.log: Ter.UI.DeathReboot.TEST.SharedTextReveal Success. 지연·미복원 오파시티·완료 원문/오파시티 복원·Tick 종료·취소·재진입 검사.
- DeathRebootTextReveal_BP.log: DEATH_REBOOT_TEXT_REVEAL_BP_VALIDATED. 오류 문구 opacity 트랙 제거 및 ErrorPulse 보존 확인.
- 실제 게임 화면에서 새 복호화 속도·가독성은 아직 육안 검증하지 않았다.

## Death 월드 노이즈
- [x] 화면용 PP M/MI 작성 및 셰이더 컴파일 통계 확인.
- [x] Death 실제 활성화/종료 메시지 발행, 카메라 소유자 필터, Source별 수명 연결.
- [x] BP Material/시작/종료/기간/커브 설정 작성.
- [x] C++ 최종 빌드, ScreenNoise lifetime 테스트 Success, Death BP MI 연결·컴파일·저장 검증.

- DeathWorldNoise_FinalBuild.log 성공, DeathWorldNoise_FinalTest.log의 Ter.Camera.ScreenNoise.TEST.Lifetime Success(exit 0). 초기 테스트의 abstract UObject fixture는 UCurveFloat로 교체 후 재검증했다.
- DeathWorldNoise_BP.log의 DEATH_WORLD_NOISE_BP_CONNECTED 확인. 해당 commandlet 전체 종료코드는 기존 미수신/LFS 에셋 오류 때문에 1이며, 요청 BP 작업은 성공했다.

### 강한 HUD 피격 계열 스타일
사용자 요청에 따라 TV 점 잡음은 넣지 않고, 기존 HUD 피격 계열의 수평 찢김/RGB 분리/짧은 드롭아웃을 월드 전체에서 강화했다. MI 기본 오버라이드: ShiftPixels=450, CenterInfluence=1, TearCount=8, TearWidth=8, TearShiftPixels=220, ChromaticPixels=9, DropoutStrength=.8, JitterRate=30. Death BP 시작 강도=1.8, 기간=.9초. 머티리얼 알고리즘과 UI 레이어는 유지한다.

- 강한 HUD 계열 MI 오버라이드와 Death BP 1.8→0/.9초 저장 확인(HUD_STYLE_SEVERE_WORLD_NOISE_MI_SAVED, DEATH_WORLD_NOISE_PROFILE).
- 실제 PIE 카메라 연결 관찰용 Python은 EditDefaultsOnly/비공개 프로퍼티 접근 제한으로 완료하지 못했다. 이는 화면 외형 확인 완료로 간주하지 않는다. Native lifetime 테스트는 Success이며 최종 강도의 시각적 결과는 미검증이다.

## 실행 지연 BP 속성
### 통합 후 UHT 선언 오류 복구
- [x] TerCameraMessages.h의 FTerCameraStopEffectMessage 종료 `};` 누락 복구.
- [x] CameraMessagesStructFix_Build.log: TerGameEditor Win64 Development 전체 빌드 성공(72.65초). NarshaMCP 의존성 및 기존 C++ 경고는 별도이며 이번 변경 범위에서 수정하지 않았다.

- [x] Activation Delay 노출, 중복 예약 방지 및 취소 경로 연결.
- [x] C++ 빌드 및 BP 컴파일/속성 검증.

- DeathActivationDelay_Build.log 빌드 성공, DeathActivationDelay_BP.log의 DEATH_ACTIVATION_DELAY_BP_VERIFIED 0.0 확인. 지연·취소의 실제 PIE 시간 검사는 아직 수행하지 않았다.

## 리스폰 입력 복귀 조사
- [x] HUDTest 사망→리스폰 상태 추적: Idle 복귀, 이동/시점 차단 해제, Death collapse 확인(Saved/TEST_RespawnInput_Before.json).
- [x] 기존 FrontEnd 호스트 Default와 CommonUI no ActiveInputConfig 확인.
- [x] 사용자가 FrontEnd InputConfig를 Game으로 직접 지정 후 조작 정상 확인.
- 자동 변경 저장은 중복 에디터 파일 잠금으로 실패했으며, 최종 적용/동작은 사용자의 직접 수정 확인을 근거로 한다. 무관한 파일·컨트롤러 입력 코드는 변경하지 않았다.
