# 진행도

- 기획 확인 완료: 타원 크기/플레이어 오프셋 독립, 좌우/전후 설정 분리, 기존 저스트 회피 PP와 병행.
- 구현: 방향/타원·채널 프로필, CameraManager의 기존 라우터 수신, 활성 전용 Modifier, 화면 bounds 중심 투영, 5탭 블러+색수차 PP M/MI.
- 에셋 작성: M/MI 저장. 기존 DA_PlayerMovmentProfile 백업은 Saved/DashScreenEffect_Backup에 보존.
- 연결 완료: BP_PlayerCharacter / SchoolGirl이 사용하는 DA_PlayerMovmentProfile의 Dash Screen Material에 MI_TerDashEllipsePP 지정. 기존 M_PP_JustDodge와 Curv_Cam_JustDodgeStrength 값 유지 확인.
- 빌드 Succeeded: Saved/Logs/DashScreenEffect_Build.log. 최초 UHT의 미지원 픽셀 단위 표기는 제거하고 툴팁으로 설명했다.
- 자동 테스트 Success: Ter.Camera.DashScreen.Math (Saved/Logs/DashScreenEffect_Test.log). 4방향/카메라 회전, 종횡비 오프셋, 기본·커스텀 커브/종료/강화 시작값 검증.
- PIE 10개 확인 통과: Saved/TEST_DashScreenEffect.json. 실제 GA_Dash 활성화 → 기존 라우터 → 로컬 Modifier 생성, 세로 타원, 메시 bounds 화면 중심 일치, 플레이어 위쪽 오프셋 0.15, 강화 강도 12/4, 정지 중 강도 유지, 기존 저스트 회피 MI 보존.
- 실제 화면에서 플레이어 쪽 선명 영역과 주변 RGB 분리 확인. 머티리얼은 9개 노드이며 불필요한 원본 삼각형 노드는 남기지 않았다.
- 초기 재현 중 보스가 대기 중 플레이어를 처치해 대쉬가 차단됨을 HP=0/Dead/MovementNone으로 확인. 새 PIE에서 보스만 런타임 제거해 재검증했으며 맵 에셋은 변경하지 않았다.
- 테스트용 월드 시간 배율은 1로 복원하고 일시정지를 해제했다. 이후 테스트 월드가 종료되어 후속 일반 대쉬 반복/종료의 실제 화면 확인은 완료하지 못했다. 저스트 회피의 최종 강도·속도·기존 효과 합성 체감은 사용자가 직접 확인하기로 했다.
- 미검증: 실제 CPU/GPU 시간, 패키징, VR 스테레오.
