# 아이콘 선택 해칭 구현 명세

2026-10-14

## 범위

아이콘 폴더의 T_SchoolGirlIcon/T_SugetBotIcon에 대응하는 공통 Material과 MI 두 개를 생성한다.
원본 텍스처·사용자 편집 중인 WBP_InventoryPlayerWidget·기존 머티리얼은 수정하지 않는다.
기존 WBP가 두 텍스처를 참조함을 확인했으나 Brush 교체는 이번 요청의 머티리얼 생성과 분리했다.

## 그래프

User Interface / Translucent. 총 10개 노드.
Texture Sample Parameter IconTexture의 A를 Opacity에 직접 연결한다.
텍스처 RGB에 무관하게 BaseColor로 실루엣을 채워, 검정 또는 흰색 원본도 동일하게 색을 지정한다.
Final Color = Lerp(BaseColor RGB, HatchColor RGB, 해칭마스크 × Saturate(Selected)).
해칭은 색상만 바꾸며 아이콘 알파와 투명 배경을 유지한다.

해칭 Custom 노드 입력: UV, Selected, Spacing, FillRatio, AngleDegrees.
ddx/ddy로 UI UV의 픽셀 크기를 구한 뒤 픽셀 좌표에서 대각선 주기를 계산한다.
frac 기반 반복과 smoothstep/fwidth로 띠 경계의 계단을 완화한다.
Spacing은 최소 1, FillRatio는 0.001~0.999로 제한해 0 나눗셈 등을 방지한다.
Selected는 런타임 MID에서 변경해야 하므로 Static Switch 대신 Scalar다.

01 Appearance: BaseColor, Selected, IconTexture.
02 Hatching: HatchColor, HatchSpacingPixels, HatchFillRatio, HatchAngleDegrees.
모든 조절 노드에 한국어 설명을 넣었다.

## 검증

MI 부모와 IconTexture 값을 실제로 조회해 연결을 확인한다.
Selected=0과 1을 확인한 뒤 0으로 복원·저장한다.
통계 VS 47 / PS 73, pixel texture samples 1.
MI 파라미터 설정 API가 false를 반환해도 조회값이 적용된 경우가 있어 실제 값으로 검증했다.
열린 편집기는 refresh_material_editor/refresh_material_instance_editor로 동기화한다.
