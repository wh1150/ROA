# UI 프레임 라이브러리 AI 인수인계

2026-11-13 KST, `develop` / `c35e48fa9`와 미커밋 변경 기준. 사용자 승인 범위는 레퍼런스 형태 14종의 머티리얼 제작이다.

2026-11-13 KST 모듈 엔트리 후속 범위는 화면의 아이콘 크기 문제다. `WBP_ModuleEntry.WidgetTree.SocketIcon`은 `Overlay_93` 아래 Image다. 기존 Fill/Fill 슬롯에서는 Brush ImageSize 32×32가 희망 크기 계산에만 기여하고 실제 배치 크기는 Overlay가 정했다. 슬롯의 HorizontalAlignment·VerticalAlignment를 Center로 수정했다. Brush, 패딩, 바인딩, 제목 배경은 기존 사용자 값이다. 기존 에디터 메모리 변경을 함께 저장하지 않도록 패키지 저장은 수행하지 않았다.

제목의 Panel_Angled는 상단 27, 하단 30의 보호 여백을 갖는다. `SizeBox_0`의 40 높이에서는 프레임 셰이더가 실제 표시 픽셀 크기와 여백 합을 비교해 축소율을 선택할 수 있다. 같은 축소율을 두 축에 적용하므로 가로 모서리 형태도 변한다. 단순히 Brush Image Size를 바꿔 Fill 배치의 실제 크기를 지정할 수 없다. C++ 아이콘 텍스처 교체는 `SetBrushFromTexture` 또는 `SetBrushFromSoftTexture`의 Match Size=false를 사용한다.

- `/Game/Ter/UI/Style/Materials/Frames/M_UI_Frame`은 UI 도메인과 Translucent 블렌드를 사용한다. 14개의 MIC가 이 부모를 공유하고, 각각 같은 이름의 RGB 마스크를 FrameMask 파라미터로 지정한다.
- `Masks/T_UI_Frame_*`의 R/G/B는 외곽선/강조선/채움 커버리지다. UI 그룹, 선형 색, Clamp, Bilinear, BGRA8, 밉맵 없음으로 저장했다. 배경 격자는 비교용 이미지에만 있다. 공통 그래프가 채움 위에 외곽선과 강조선을 합성하고 각 레이어 A 및 전체 Opacity를 적용한다.
- 기존 M_UI_Border_AA는 단순 테두리와 픽셀 두께 제어용이다. M_UI_SDF_Box는 모따기 사각형용이다. 레퍼런스의 비대칭 슬롯, 이중 테두리, 사선 장식 및 격자를 하나의 텍스처 샘플로 표현하도록 별도 부모를 저작했다.
- `Scripts/Editor/GenerateUIFrameMasks.py`는 참조 배치에 맞춘 도형 좌표에서 마스크를 다시 그린다. 표준 라이브러리만 사용하며 PNG와 비교용 이미지를 `Saved/UIFrameLibrary`에 생성한다. `Scripts/Editor/CreateUIFrameMaterials.py`는 Editor Python용 로컬 저작 스크립트다. 두 스크립트는 기존 프로젝트의 로컬 저작 도구 제외 규칙을 따른다. 저장된 라이브러리가 있으면 생성 스크립트는 중단한다.
- UE 5.8의 SetMaterialInstanceTextureParameterValue는 값을 적용해도 false를 반환한다. 저작 스크립트는 getter를 통해 실제 지정값을 비교한다.
- 2026-11-13 KST 후속 수정에서 사용자 요청으로 14종 모두 크기 보정과 흰색 정규화를 적용했다. 공용 부모는 엔진 `GetUserInterfaceUV`의 Normalized UV와 Pixel Size를 사용한다. `FrameDesign`은 원본 크기와 비율 유지 모드를, `FixedMargins`는 좌·우·상·하 고정 영역을 지정한다. Grid와 Cross는 중앙에 비율 맞춤으로 배치하며, 나머지는 고정 영역 사이만 늘린다.
- `Scripts/Editor/UIFrameFixedUV.ush`와 `UpdateUIFrameSizing.py`는 로컬 저작 자료다. RGB를 흰색으로 초기화하고 인스턴스의 기존 색상 A를 유지했다. 기존 에셋 경로를 사용한다. 하나의 마스크 샘플을 유지하며 기존 68에서 116으로 증가한 픽셀 명령은 에디터 셰이더 통계다. 실제 프레임 비용은 측정하지 않았다.
