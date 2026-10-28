# 진행도

- 기획 확정: 주변 모든 적, 플레이어 추종, 세 링 순차 등장/동시 유지/블링크 소멸, 링 색만 거리별 어두움.
- 네이티브 구현 완료: 기존 방어 결과 라우터 연결, 설정·타이밍, 바닥 추종, 공간 검색, 가변 대상 텍스처, 종료/차단 정리.
- 빌드 Succeeded: Saved/Logs/DodgeRadar_FinalBuild.log.
- PP M/MI 생성 및 DA_PlayerMovmentProfile의 DodgeRadar.Material 연결 완료. 기존 Dash Screen Material 및 저스트 회피 설정은 유지했다.
- 최종 빌드 Succeeded: Saved/Logs/DodgeRadar_VerifyBuild.log.
- Ter.Camera.DodgeRadar.Runtime / Timing 자동 테스트 2개 Success: Saved/Logs/DodgeRadar_Test.log. 순차 등장/함께 유지/블링크/0초 종료, 거리별 밝기 기본값, m→cm, 적 9개 데이터 확장, 바닥 좌표, 플레이어 추종, 삭제 대상 해제, 종료 시 텍스처/MID 해제를 확인했다.
- 초기 Runtime 테스트의 임시 WorldContext 누락 경고를 수정하고 최종 테스트에서 해당 경고가 없음을 확인했다.
- 에디터에서 머티리얼 컴파일/프로필 연결/기존 대쉬 MI 보존을 확인했다. 실제 전투의 저스트 회피→전체 적 검색→화면 연출 통합 및 단차/원근별 최종 아트 검수는 미실행이다. Runtime 테스트는 별도 게임 World와 검색 이후 캐시된 적 데이터를 사용한다.
- 기존 DA 백업: Saved/DodgeRadar_Backup/DA_PlayerMovmentProfile.uasset. 앞선 대쉬 효과 및 사용자 설정 보존.
- 미검증: 실제 CPU/GPU 시간, 패키징, 다중 층/급격한 경사/VR에 대한 시각 검수.

## 적 인디케이터 누락 수정 (2026-10-28)
- 원인 확인: 기존 검색은 ECC_Pawn만 사용했지만 BP_BossCrunch의 캡슐/메시는 TerObjectType::Enemy(ECC_GameTraceChannel6, 채널 19)였다. 거리 문제가 아니라 공간 검색에서 누락되는 상태였다.
- 수정: 기본 Pawn에 Enemy 오브젝트 채널도 추가. 기존 락온 유효성 판정·중복 제거·검색 반경은 유지했다.
- 검증: 실제 BP_BossCrunch를 생성하여 공간 Overlap 발견→인디케이터 데이터 전달을 확인하는 회귀 테스트 추가. Ter.Camera.DodgeRadar.Runtime / Timing 모두 Success. 라이브 코딩 패치 적용 성공 (Saved/Logs/TerGame.log: 2026.10.27-16.56.43 UTC). 에디터 종료 없이 반영했고 사용자가 실제 표시를 확인했다.
- 기존 수동 캐시 주입 테스트만으로 검색 채널을 검증하지 못했던 공백을 보완했다. 머테리얼/거리/외형 설정 변경 없음.

## 길이 방향 그라데이션 (2026-10-28)
- 사용자 확인: 플레이어 쪽 진하게 → 적 발밑으로 갈수록 투명하게. M_TerDodgeRadarPP의 인디케이터 알파에 대상별 정규화 길이 감쇠 추가 및 저장.
- 에디터 셰이더 재컴파일/통계 조회 완료. 대상 거리 100/400/2000cm에서 시작/중간/끝 감쇠 1/0.5/0 확인. 추가 샘플 없음. C++ 변경·빌드·BP 설정 변경 없음. 실제 화면의 최종 아트 검수는 별도.
- 변경 전 M 백업: Saved/DodgeRadar_Gradient_Backup/M_TerDodgeRadarPP.uasset.

## 인디케이터 외곽 페더 (2026-10-28)
- M_TerDodgeRadarPP에 IndicatorEdgeFeather(기본 0.35, 그룹 Indicator) 노출 및 외곽 알파 페더 적용. 기존 길이 그라데이션 유지 확인.
- 에디터 재컴파일/통계 조회 완료. 추가 텍스처 샘플/PP 패스 없음. 실제 화면 아트 검수는 별도.
- 현재 DA_PlayerMovmentProfile의 사용자 미저장 변경은 저장/수정하지 않았다. M만 저장했고 변경 전 백업은 Saved/DodgeRadar_EdgeFeather_Backup에 보존.

## 정면/후면 거리 텍스트 (2026-10-28)
- 요구 확인: 각 링에 플레이어 정면/후면 1개씩 총 6개. 각 지점 바닥에서 Z+3m, 수직으로 세우고 플레이어 방향으로 Yaw만 회전.
- BP_DodgeRadarDistanceLabel 작성 및 DistanceText Text Render 구성 완료. 폰트/크기/색/정렬은 BP 소유, C++은 Text만 전달. 기본 World Size=50cm, 프로필 DistanceLabelHeight=300cm.
- 사용자 승인 후 저장된 DA_PlayerMovmentProfile 현재값을 보존하고 DistanceLabelClass만 연결. 사용자 RingColor A=0.5 등 유지 확인. 연결 전 백업 Saved/DodgeRadar_DistanceText_Backup.
- 빌드 Succeeded: Saved/Logs/DodgeRadar_DistanceText_VerifyBuild.log. BP 컴파일 오류 0. Runtime / Timing 자동 테스트 모두 Success (Saved/Logs/TerGame.log 2026.10.27-17.24.25 UTC). 실제 BP 6개 생성, 바닥 위 300cm, 링 반지름, 플레이어 향함/Pitch·Roll 0, 거리 문자열, 점멸 숨김, 종료 해제를 검증했다.
- 테스트용 보스 Spawn 과정에서 기존 Crunch_AnimBlueprint의 Divide_DoubleDouble 경고가 기록됐다. 거리 텍스트 테스트는 성공했으며 해당 전투 애니메이션 BP는 수정하지 않았다.
- 실제 전투/카메라 구도별 글자 가림과 크기 최종 시각 검수는 별도. BP 설정 위치와 주의사항은 인수인계 문서에 반영했다.


## 링 기준 짧은 연결선 (2026-10-28)
- 확정 요구: 긴 중앙선 없음, 링 기준점에서 짧은 선 + 옆/위 오프셋, 앞뒤 총 6개.
- BP에 RingLabelStem/Leader/EndTick 구성, DistanceText 상대 Y78/Z20 적용. 기존 사용자 크기15/색/프로필 높이0.2 유지. 공통 Unlit LineColor 머티리얼/MI 연결.
- BP 컴파일 오류0, 컴포넌트 위치/스케일/머티리얼/충돌 없음 구조 검증 통과. C++ 변경 없음, 재빌드 불필요.
- 실제 게임 화면의 가독성·연결선 두께 검수는 별도.
- 재검증: Ter.Camera.DodgeRadar.Runtime / Timing 모두 Success (2026-10-28).


## 수직선으로 단순화 (2026-10-28, 최신 기준)
이전 가로 연결선/끝 눈금을 제거하고 RingLabelStem 하나만 유지. BP 컴포넌트 Scale Z로 길이(100cm Cube), Location으로 선 중심 오프셋을 조절한다. 기본 길이40cm/중심Z20cm. 텍스트는 별도 컴포넌트 Location Y18/Z40으로 선과 독립적으로 배치한다. 전체 기준점의 프로필 높이0.2cm, 사용자 텍스트 크기15/색상은 유지했다.
BP 컴파일 오류0, 최종 구성 Root + DistanceText + RingLabelStem 및 변환 확인. C++/새 Tick 없음, 충돌/그림자 없음. 3개 선에서 1개 선으로 줄였다. 실제 화면 가독성 검수는 별도. 수정 전 현재 BP는 Saved/DodgeRadar_VerticalLeader_Backup에 보존.


## 수직선 분석적 AA (2026-10-28)
Cube 불투명 실루엣을 AA 처리하기 위해 2삼각형 YZ 평면 SM_DodgeRadarLabelAA로 교체. GeometryScript는 에디터 에셋 작성에만 사용하고 런타임 의존 경로를 추가하지 않았다. Y/Z 200cm의 중앙50% 영역만 표시하므로 기존100cm 기준 ScaleY 두께/ScaleZ 길이를 보존한다. X는 더 이상 두께가 아니다.
M_DodgeRadarLabelLine을 Unlit Translucent Two Sided/Responsive AA로 변경. 기존 LineColor Emissive 연결과 MI 사용자 색 유지. TexCoord 미분으로 계산한 픽셀 범위와 사각형의 겹침량을 Opacity로 출력한다. EdgeAA 기본1, 그룹 Anti Aliasing. 추가 텍스처/PP/CPU Tick 없음. 얇은 서브픽셀 선은 커버리지에 따라 옅어진다. 일반 깊이 검사 유지.
사용자 BP 위치/Scale 및 MI 색을 먼저 저장·백업(Saved/DodgeRadar_LineAA_Backup) 후 보존. BP 컴파일 오류0, 메시UV0..1/YZ bounds, Custom Float1 Opacity 연결, 셰이더 통계 조회 및 오류 로그 없음 확인. 실제 게임 화면의 거리별 시각 검수는 미완료이며 성능 시간 개선은 측정하지 않았다.


## 카메라 기준 표기 회전 (2026-10-28, 최신)
ModifyCamera의 InOutPOV.Location을 UpdateDistanceLabels에 전달한다. 플레이어-표기 방향 대신 카메라-표기 방향의 Yaw를 사용한다. 링 위치/정면후면 배치는 플레이어 기준 유지, 수직 Pitch/Roll 0 및 기존 변경값 비교와 setter 조건 유지. 외부 카메라 조회/새 캐시/새 Tick 없음.
Runtime 회귀 테스트에 플레이어와 다른 카메라 위치 및 카메라만 이동한 상황을 추가하여 회전이 바뀌고 링 기준점이 움직이지 않는지 검사한다. BP 사용자 배치/색상/AA는 수정하지 않았다.
- 검증 완료: Live Coding compile/patch succeeded. Runtime / Timing 모두 Success. 카메라 방향 추종과 카메라만 이동 시 기준점 유지 검증 포함. 실제 화면 구도 검수는 별도.


## 마지막 회피 대상 기준선 (2026-10-28)
- 구현 완료: 기존 Defense 메시지 Attacker 전달, 마지막 대상 weak 추적/교체/종료 해제, 대상 소멸 시 마지막 방향 유지.
- 위치와 면 방향 분리: 대상 방향 루트 + BP 로컬 위치, 카메라를 바라보는 텍스트/선 면. BP 구성/크기/색/AA 값 변경 없음.
- 최적화 점검: 시각 컴포넌트 생성 시만 수집, 약한 참조/원래 각도 캐시, 2개 inline 저장, 변경된 변환만 갱신. 기존 바닥 검사 캐시 유지.
- 미저장 에셋/맵/PIE 없음 확인 후 에디터 종료. DodgeRadar_TargetBasis_Build.log: Result Succeeded.
- 새 DLL 에디터 재시작 후 Runtime/Timing 검증 예정. 실제 전투 카메라 화면 검수는 별도.
- 검증 완료: 새 DLL 에디터에서 Runtime / Timing 모두 Success (2026-10-28). 대상 이동/교체/소멸, 캐릭터 제자리 회전, 카메라 이동 중 오프셋 위치 유지 및 표기 방향 분리 검사 통과. 보스 테스트 에셋 로드 시 기존 WaveformTransformations 스크립트 패키지 참조 경고가 있었으나 테스트는 성공했고 해당 사운드/플러그인은 변경하지 않았다.


## 리베이스 후 Unity 빌드 보정 (2026-10-28)
최신 develop 리베이스 완료 후 Unity 빌드의 C4723 확인. GetOpacity의 블링크 분모를 안전하게 보정했으며, 기존 Zero blink duration 테스트로 회귀 검증한다. 이 후속 수정은 자동 커밋하지 않는다.
- 최종 검증: 최신 develop 통합 후 build-verify.log Succeeded, DashScreen.Math / DodgeRadar.Timing / DodgeRadar.Runtime 모두 Success. 기록: Saved/Recovery/Rebase_20261028_113115. 원격 맵 LFS 1,308개는 서버 404로 별도 미해결이며 VFX 검증에 필요한 에셋은 복원됐다.


## 레이더 전체 On/Off (2026-10-28)
레이더 전체 On/Off 옵션 구현: bEnabled 기본true, CameraManager 메시지 진입 차단/기존 재생 정리, Modifier 직접 호출 방어. Runtime off/stop/restart 회귀 검사 추가. 기존 Niagara NS_WeaponAirTrail 미커밋 수정은 보존했다. 빌드/테스트 검증 진행 중.
- 검증 완료: Saved/Logs/DodgeRadar_Toggle_Build.log Succeeded. DodgeRadar_Toggle_Test.log Runtime / Timing 모두 Success. 비활성 자원 미생성, 활성 중 disabled 요청 정리, 재활성화 생성 검증 통과. 에디터 Details 시각 검수는 별도이며 UHT/BP 노출 빌드는 완료.
