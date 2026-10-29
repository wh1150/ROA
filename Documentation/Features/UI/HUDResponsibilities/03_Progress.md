# 진행도

## 2026-10-29 대쉬 색상 속도 커브

- 구현: `Dash Availability Blend Curve` BP 속성, 공통 보간 헬퍼 연결.
- 구현: None은 기존 선형, 재요청 시 현재 색상에서 시작, 완료 후 갱신 중단.
- 회귀 검사 추가: 커브 적용·복원·일시정지·0초·완료 후 중단.
- 검증: `DashAvailabilityCurve_Build.log` Editor 빌드 성공.
- 검증: NullRHI에서 `Ter.UI.HUD.TEST.ResourceGaugeBlend` 성공, 프로세스 종료 코드 0.
- 기존 BP 클래스 로드·NativeTick 유지 및 커브 적용·복원·일시정지·0초·완료 후 중단 통과.
- 실제 커브 에셋 선택에 따른 최종 화면 느낌은 미검증. None 기본값과 기존 시간·강도는 유지했다.

## 구현 완료

- 코너스캔 배경 NativePaint 제거, BP SizeBox/Image 및 머티리얼·프레임 이벤트 연결.
- 플레이어 쉴드/대쉬/대쉬 색상 보간 C++ 이관, BP 설정값 유지.
- BP Tick 보간 호출·이관 함수·중복 변수 16개 제거.
- 기존 HP 바인딩 및 메시지 기반 MVVM 경로 유지.
- 최종 C++ 빌드 성공: Saved/Logs/HUDResponsibilitySplit_FinalBuild.log.
- 이관 BP 2개 컴파일 오류 0 확인.

## 검증 완료

- `Ter.UI.HUD.TEST.ResourceGaugeBlend` 성공: 새 Native 부모 연결 및 NativeTick 유지, 보간 재요청·동일 목표·완료 후 중단·0초·시간 정지 검사.
- `Ter.UI.HUD.TEST.CornerBackgroundFrame` 성공: 배경 축소 크기·알파 및 머티리얼 해제 프레임 검사.
- `Ter.UI.TargetInfo.Presentation` 성공: 기존 코너스캔·배경 MI 전달·패딩 회귀 확인.
- CornerScan / PlayerState / TargetInfoHUD / ArmorInfoLayout BP 컴파일 오류 0.
- 재시작 후 제거된 BP 보간 함수가 존재하지 않고 BP 생성 변수 개수 0임을 확인했다. HP 바인딩 2개는 기존 경로를 유지하고 리소스 바인딩 5개만 Native 함수로 교체했다.
- PIE에서 새 Native PlayerState 부모 및 기존 MID의 SegmentCount(쉴드 5, 대쉬 2), 불가 탈색 .5·밝기 .7, 배경 Image 생성 및 MI 연결 확인.

## 시각 검증의 제한

자동 PIE 조회에서 HUD 전체 CachedGeometry가 0으로 보고돼 실제 화면의 최종 축소·보간 모습은 확인하지 못했다. 단독 수치 변경 후 시간 경과의 화면 변화까지 확인했다고 주장하지 않는다. NativeTick 유지와 보간 계산은 회귀 테스트로 별도 검증했다.
