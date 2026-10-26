# 가는 선 지원 진행도

2026-10-26 두께 분리

- 구현: Corner Line Thickness / Leader Line Thickness BP 속성 분리.
- 구현: 코너·마커 여백은 기존 값, 리드라인·리드라인 여백·패널 연결선은 새 값 사용.
- 확인: 작업 전 실제 타겟/아머 BP 공통 두께는 각각 1px. 새 리드라인 기본값 1px으로 유지.
- 검증 완료: C++ 빌드 Succeeded(SeparateLineThickness-build.log, 32.55초).
- 검증 완료: 새 에디터에서 WBP_TargetInfoHUD/WBP_ArmorInfoLayout의 두 속성 각각 1px 확인,
  두 BP 컴파일 오류 0. 소스에서 코너·리드라인 소비 경로 분리 확인.
- 회귀 검증: Ter.UI.TargetInfo.TEST.UpdateCaches 1개 통과(85da3e6e-b2f9-440d-96c3-38765381d704).
- 실제 HUD에서 서로 다른 두께를 적용한 최종 시각 비교는 미수행.
- 현재 연결 머테리얼의 AA 폭은 변경하지 않음.

2026-10-18

- 구현 완료: BP/런타임 최소 두께 0.01px, 코너와 리더라인의 서브픽셀 커버리지.
- 기존 1px 이상 두께와 BP 기본값/인스턴스 값 유지.
- 검증 완료: 리더라인 셰이더 컴파일과 에셋 저장.
- 검증 완료: 임시 64x32 RenderTarget의 선 중앙 샘플 R값은 두께
  1→1.0, 0.5→0.5, 0.1→0.099976, 0.01→0.009995로 감소.
- 검증 완료: C++ Live Coding 빌드 성공 및 패치 적용 로그 확인.
- 실제 HUD 화면의 최종 시각 비교는 미수행.
