# HUD 머티리얼 스타일 라이브러리

2026-10-19. MainHUD, TargetInfo, ArmorInfo, 공통 Surface의 머티리얼을 한 위치에서 관리한다.

## 사용 위치

- 부모 머티리얼: `/Game/Ter/UI/Style/Materials`
- 머티리얼 인스턴스: `/Game/Ter/UI/Style/Materials/Instances`
- 공통 함수: `/Game/Ter/UI/Style/Materials/Functions`

색상·두께·효과 조절은 Instances의 해당 MI에서 한다. 별도 외형이 필요하면 기존 부모의 MI를 추가한다. 그래프 수정이 필요할 때만 부모를 변경한다. UI 도메인 MI는 위젯 Brush/Effect Material에 연결하고, `MI_PP_TargetInfoBackgroundNoise`는 포스트 프로세스용이므로 Brush에 연결하지 않는다.

타겟 배경은 `WBP_TargetInfoHUD` → Appearance → Materials의 Background Material과 Background Padding으로 지정한다. 코너스캔 위젯이 실제 렌더링하며 배치와 위젯 계층은 변경하지 않았다.

## 보존 및 변경

39개 에셋의 이름·그래프·MI 파라미터를 유지하여 이동했다. BP에서 부모를 직접 참조하던 부분에는 동일 부모의 파라미터 오버라이드 없는 기본 MI 6개를 연결했다. 기존 MI는 유지했다. 텍스처는 이동하지 않았다. 그래프나 기본값이 다른 부모는 이름이 비슷해도 합치지 않았다.

`MI_TargetInfo_Grid`의 부모 `M_PlayerState_Grid`는 작업 중 사용자가 직접 변경했음을 확인하여 유지했다. 이동 전 부모는 `M_Grid`였다.

전체 경로표는 `AssetMoves.json`, 원본 백업과 실행 기록은 `Saved/HUDMaterialMigration`에 있다. 이전 경로의 리디렉터를 수동 삭제하는 작업은 하지 않았다. 새 연결에는 반드시 새 경로를 사용한다.
