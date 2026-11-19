# AI 인수인계
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST. 미커밋 새 에셋/문서 포함.

요청: 하나의 UI master로 링/호/두 방향 대시/직선/면/부분 면/삼각형/사각 대각선을 만들고, WBP Image 레이어로 조립해 첫 번째 첨부 이미지 구도를 재현.
기존 LowHealthScreenRings/LayeredBackground 그래프를 읽었으나 경고 화면·다층 배경 전용 구조라 새 도형 master가 적합했다. 기존 공유 원본은 수정하지 않았다.

## 파일/에셋
- HUDPrimitives.hlsl: Custom 노드 원본. 경로 include로 연결한 것이 아니라 생성 스크립트가 문자열을 에셋에 넣는다.
- build_master.py: 새 master authoring. 37 expressions, UI/Translucent/TwoSided. scalar24/vector6, UV, real Time, RGBA append2, RGB/Alpha masks2. 기존 완성 그래프는 덮어쓰지 않는다.
- reference_layers.json / make_reference_spec.py: 예제 46개 레이어 크기/위치/MI 값.
- primitive_presets.json / make_primitive_presets.py: 도형별 흰색 기본 프리셋17개.
- build_instances.py: MI 생성. 기존 MI는 기본적으로 보존하며 HUD_SPEC_PATH로 두 명세 중 선택. 작성 중 생성한 MI에만 HUD_UPDATE_SPEC를 사용했다. Engine setter 반환 bool이 false여도 parameter arrays에 값은 기록되는 경우가 있어 저장 후 실제 값을 재조회했다.
- build_reference_widget.py: 새 reference WBP의 authoring 스크립트. 새로 복제한 PlaceholderPage root만 처리하고 완료 root에는 다시 실행하지 않는다. 원본 WBP_OptionsPlaceholder는 읽기/복제만 했으며 수정하지 않았다.
- /Game/Ter/UI/Style/Materials/HUDPrimitives/M_UI_HUDPrimitives
- /Game/Ter/UI/Style/Materials/HUDPrimitives/Instances/MI_HUD_* 총63개(레퍼런스46+프리셋17).
- /Game/Ter/UI/FrontEnd/Common/WBP_HUDLoadingReference (UserWidget).

## 셰이더
픽셀 좌표 SDF와 derivative AA, 형태별 uniform branch. 링/틱은 atan2와 frac, 박스/삼각형은 거리 함수. GPU Time으로 회전하며 새 CPU Tick/MID 생성 루프는 없다. Color/SecondaryColor는 RGB와 A를 AppendVector로 합쳐 Custom float4 입력에 전달한다. 출력 mask는 Emissive RGB, Opacity A만 선택한다.
Custom의 triangle은 HLSL 예약어라 triangleDist로 바꿨다. ComponentMask 기본 G=true를 Alpha mask에서 명시적으로 false로 바꿨다. 최초 시도에서 실패한 셰이더 로그가 남지만 이후 수정된 master의 actual statistics와 프리뷰를 확인했다.
Build script가 중단된 새 material의 재생성 확인창에서 사용자가 Overwrite를 눌렀으나 엔진이 in-use로 거절했다. 기존 프로젝트 에셋이 아닌 새 master만 대상이었다. 이후 재생성 대신 같은 새 master의 미완성 그래프를 이어서 작성했다.

## WBP/성능
Canvas 없이 VerticalBox > ScaleBox > SizeBox(1920x1080) > Overlay. 각 Image는 SizeBox center slot + render translation. UWidgetTree의 새 객체는 컴파일 때 UE5.8 GUID map 보정 ensure가 발생했으나 엔진이 GUID를 채웠고 두 번째 컴파일은 success/error0. 이 예제의 새 에셋만 생성/수정/저장했다.
46개의 MI Image는 각각 draw/batch와 overdraw 비용이 있다. 요청된 개별 레이어 편집성을 위해 유지한다. Background 계열만 full-screen이며 작은 도형은 작은 Image bounds로 제한한다. 실측 GPU ms는 없다. 필요 시 대표 화면에서 프로파일링하고 병합할 레이어를 결정한다.

## 다음 작업 주의
기존 로딩 시스템과 스킬 화면에 자동으로 연결하지 않았다. 여기에 붙일 때는 별도 레이어/참조 설정이 필요하다. LayerSize는 디자인 크기를 수동 지정하는 파라미터라 WBP의 이미지 크기 변경 시 맞춰야 한다. 참고 이미지와 동일한 소스 텍스처/영화 후처리를 사용하는 pixel-perfect 복제는 아니며, 절차적 도형으로 구성한 시각 레퍼런스다. 현재 shader Time은 엔진 시간 위상이므로 위젯을 다시 열 때 회전 위상은 리셋되지 않는다.
