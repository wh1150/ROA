# 패키징 HUD 액션 복구

## 증상과 원인

에디터에서는 게임 HUD가 표시되지만 패키징에서는 HUD가 생성되지 않았다.
실제 패키징 실행 파일의 `getall TerExperienceDefinition Actions SHOWDEFAULTS` 결과,
`B_MainExperience.Actions[0]`이 `None`이었다.

액션 `ActivateGameplayUI`가 에디터용 Blueprint 객체 아래에 저장되어 있었다.
런타임 CDO 아래로 소유 위치를 옮겨 Cook에서 제거되지 않도록 복구했다.
메뉴 Experience는 사용자가 복구한 상태를 유지했다.

## 설정 및 사용

- 에셋: `/Game/Ter/Experiences/B_MainExperience`.
- 액션: Activate Ter UI. Policy는 기존 BP_TerDefaultPolicy.
- Extension은 DA_HUDTestExtensions, Initial Widget은 WBP_TerUIHUDScreen/HUD 레이어.
- 액션이 올바른 위치에 있는지 확인하려면 경로가
  `B_MainExperience.Default__B_MainExperience_C:ActivateGameplayUI`인지 확인한다.
- 에셋 변경이므로 재패키징해야 기존 실행 파일에 반영된다.

별도로 HUD는 공격 시 표시하고 마지막 공격 후 5초 뒤 숨기는 MVVM Opacity 동작을 사용한다.
HUD 생성 성공과 공격 표시 여부는 별개다. 입력 모드는 위젯 Input Config에서 관리한다.
