# HUD 머티리얼 정리 설계

## 요구사항과 범위

HUD 전체의 Material, MaterialInstanceConstant, MaterialFunction을 기존 UI 스타일 라이브러리로 이동한다. 기존 모습과 BP 디자인 책임을 보존하고, 동일 그래프를 복제하는 대신 MI로 변형을 관리한다. 텍스처 이동, 위젯 재배치, 임의 부모 통합은 범위 밖이다.

## 구현

`Scripts/Editor/OrganizeHUDMaterials.py`는 기본 dry run으로 에셋·참조·부모·오버라이드를 manifest에 기록한다. `--execute`는 계획 일치, 경로 충돌 및 미저장 패키지를 검사하고 원본과 참조 패키지를 백업한 뒤 AssetTools rename으로 이동한다. 이동 후 클래스·부모·오버라이드를 대조한다. 사용자 편집과 겹칠 때 자동 복구/덮어쓰기를 하지 않는다.

`Scripts/Editor/UseHUDMaterialInstances.py`는 동일 부모의 neutral MI를 생성하여 4개 BP의 CDO 및 Brush 참조를 교체한다. BP/생성 클래스 템플릿의 중복 기록을 포함하여 9개 변경이다. SizeBox, ScaleBox, 슬롯, 위젯 계층은 수정하지 않는다.

기본 MI: MI_HUD_Surface_Default, MI_HUD_PlayerState_Grid, MI_TargetInfo_Gauge_Default, MI_TargetInfo_Warning, MI_TargetInfo_LeaderBox_Default, MI_TargetInfo_LeaderLine_Default.

공통 Surface, UI Border AA, Target PP 생성 스크립트와 관련 보조 스크립트의 생성/참조 경로도 갱신하여 이전 폴더에 중복 생성되지 않도록 한다. C++ 리더라인 fallback과 HUDSurface 테스트 리소스 경로도 갱신한다.

## 통합하지 않은 이유

M_BackgroundNoise와 M_LockonBackgroundNoise는 마스크가 다르다. 기존 M_TargetInfoLeader와 M_LeaderLine은 커버리지 코드와 기본값이 다르다. Marker 계열도 기본값이 다르므로 삭제·통합하지 않았다. 이후 통합은 시각적 동등성 검증을 별도 진행해야 한다.

## 사용자 편집

재검증 중 MI_TargetInfo_Grid 부모 변경을 발견했다. 사용자가 직접 바꾼 값이라고 답하여 M_PlayerState_Grid 연결을 유지한다. M_PlayerState_Grid 미저장 편집도 저장하거나 덮어쓰지 않는다.
