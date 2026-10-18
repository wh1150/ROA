# 복호화 글자 투명도 진행도

2026-10-18

- 원인 확인: CommonTextBlock이면 글자별 투명도를 렌더링하지 않는 명시적 예외 분기.
- 구현 완료: 타입별 제외 제거, 기존 50%/100% 글자 렌더링 재사용.
- 회귀 검사 구현 완료: Common Text 미복원/복원 및 정상 표시 복귀.
- 검증 완료: TerGameEditor Development 빌드 성공.
- 검증 완료: 별도 NullRHI 프로세스에서 Ter.UI.TargetInfo.TextReveal 성공, 테스트 프로세스 exit 0.
- 실제 BP 읽기 확인: TargetName, ArmorInfoVer/Hor의 ArmorName 및 ScanInfo 텍스트가
  CommonTextBlock이므로 기존 예외 분기의 영향을 받는 대상임을 확인했다.
- BP 에셋/레이아웃 변경 없음. 진단 스크립트와 빌드/테스트 로그는 Saved 아래에 보관했다.
- 실제 게임 화면의 시각 검증은 아직 수행하지 않았다.
