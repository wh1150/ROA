# Border AA 설계

## 증상 및 확인 범위

MI_UI_Border_AA를 사용하는 얇은 막대에서 울렁임 보고. 로드된 PlayerState Designer
프리뷰의 StateOverlay는 Shear X=2°, Angle=-3°이며 Brush Draw As는 Image였다.
MI 값은 ThicknessPixels=2, InsetPixels=1.5, AAWidth=1이었다.

## 구현

일반 M_UI_Border_AA는 기존 축별 uniform footprint 근사를 유지한다.
M_UI_Border_AA_Shear는 ddx/ddy로 얻은 각 경계 법선의 두 화면축 기여도를 사용한다.
한 화면 픽셀의 투영 분포를 구간별 이차/일차 누적분포로 적분하고, 외부 사각형과
내부 사각형 coverage 차이로 테두리를 계산한다. 한 축 기여도가 0이면 기존 선형 coverage다.
각 변의 1차원 커버리지는 정확한 투영 적분이고 모서리의 축 간 결합은 곱셈 근사다.

MI_UI_Border_AA_Shear는 기존 MI를 복제해 파라미터를 보존하고 쉬어용 부모를 지정한다.
원본 MI·BP 배치·렌더 변환·Surface AA는 변경하지 않는다.

Scripts/Editor/CreateUIShearBorderAAMaterial.py와 UIBorderShearAA.ush가 재현 소스다.
이미 있는 에셋은 생성 스크립트가 덮어쓰지 않는다. 일반 생성 스크립트 경로는 현재
UI/Style/Materials 및 Instances/Common으로 정정해 옛 경로에 중복 생성하지 않는다.

## 비용 및 한계

추가 텍스처 샘플·RenderTarget·Tick 없음. 화면 픽셀당 산술 계산은 증가한다.
현재 컴파일 통계 PS 명령 수는 일반 89, 쉬어 182다. 실제 GPU 시간이나 전체 UI 비용의
배수로 해석하지 않는다. 쉬어용은 필요한 Border에만 BP에서 지정한다.
수치상 정확도 개선이 사진의 시각적 증상 해결을 입증하지는 않는다.

## 재보고 후 White-box 추적

실제 세 Image는 MI_UI_Border_AA_Shear 사용 중이었다. 따라서 MI 미연결 문제는 아니다.
세 Image와 StateOverlay의 PixelSnapping은 Inherit였다. SlateCore RenderingCommon.h의
FSlateVertex::InitCommon은 렌더 변환 후 각 정점의 X/Y를 RoundToFloat로 반올림한다.
쉬어/회전된 평행사변형에서 꼭짓점을 독립적으로 반올림하면 두 삼각형의 UV 도함수가
달라질 수 있다. 머테리얼 적분만 바꾸어서는 이 상위 지오메트리 변형을 제거할 수 없다.

세 Image에만 PixelSnapping Disabled 적용. StateOverlay 변환 및 텍스트는 변경하지 않는다.
일반/쉬어 머테리얼 계산과 추가 리소스는 이번 보정에서 변경하지 않았다.
