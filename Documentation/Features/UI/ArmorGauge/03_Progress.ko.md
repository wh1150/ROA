# 아머 게이지 진행도

2026-10-20

- 구현 완료: MVVM 표시 단위·칸 수·칸별 비율 계산.
- 구현 완료: 기존 DynamicEntryBox 칸 연결 및 변경된 비율만 BP 이벤트 전달.
- 구현 완료: M_TileBlock의 FillRatio 하드 컷, 원래 텍스처 알파/색상/격자 보존.
- 구현 완료: 실제 WBP_ArmorInfoLayout → WBP_ArmorShieldIcon.SetArmorFill → GetDynamicMaterial/FillRatio 연결 및 BP 컴파일 성공.
- 검증 완료: TerGameEditor Development 빌드 성공(ArmorGauge-final-build.log).
- 검증 완료: TargetInfo 자동화 테스트 10/10 성공(ArmorGauge-tests-final.log).
- 검증 완료: 실제 저장 WBP에서 500→450 시 마지막 MID FillRatio=0.5, 엔트리/MID 재사용, 가로 전환 후 비율 유지.
- 검증 완료: 동일 값 재통지에서 BP 갱신 0회, 부분 변경·최대치 변경·빈 용량 검사.
- 기존 ArmorDocking 테스트의 폐기된 쉴드 목록 기대값을 float 칸 게이지로 갱신했다. Slate 미생성 경로는 IsVisible 대신 BP 가시성 설정을 검사한다.
- 최종 점검: 새 경로에서 미사용이 된 private 쉴드 생성 함수 제거. 표시 단위는 Widget Class Defaults와 VM 런타임 함수로 구분한다.
- 미검증: 실제 전투 화면 시각 비교 및 패키징.
- 후속 재현: L_HUDTest PIE에서 락온 성공, 보스 아머 VM 4개 생성. 실제 BP_BossCrunch 네 부위 MaxArmor가 모두 0이고 VM도 현재/최대 0, 칸 0, 아머 패널 Collapsed임을 확인했다. 전투 기본값 변경은 사용자 수치 확인 대기 중이다.
- 브랜치 대조 완료: 원격 feat/armor-system-change 최신 커밋과 develop의 보스 아머 구조·VM·BP_BossCrunch 데이터 동일. 다른 데이터 원본이나 적용할 최대치 확인 전에는 전투 기본값을 변경하지 않는다.
