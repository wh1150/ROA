# Inventory Grid Front 점 패턴

2026-10-13

`/Game/Ter/UI/FrontEnd/Inventory/M_Inventory_GridFront`에 점 패턴을 추가했다.
기존 격자·십자가를 유지하고, 격자 교차점에서 가로·세로 지정한 칸 간격마다 점을 찍는다.

Scalar Parameter 기본값을 수정하거나 이 머티리얼의 인스턴스에서 `02 Dots` 그룹을 조절한다.

| 파라미터 | 기본값 | 의미 |
| --- | --- | --- |
| DotEveryX | 2 | 가로 몇 칸마다 점을 찍을지 |
| DotEveryY | 2 | 세로 몇 칸마다 점을 찍을지 |
| DotRadiusPixels | 0.8 | 렌더링 픽셀 기준 점 반지름 |
| DotBrightness | 0.65 | DotColor 기준 점 밝기 |
| DotColor | 추가 당시 GridColor | 점 전용 RGB 색상, GridColor와 독립 |

예: X=3, Y=5이면 가로 3칸, 세로 5칸 간격이다. 간격은 1 이상의 정수로 반올림한다.
Brightness 또는 Radius를 0으로 두면 점을 숨긴다.
기존 GridScale·정사각형 UV·가장자리 흐림을 공유한다.
격자·십자가는 GridColor, 점은 DotColor로 색을 조절한다.
크기는 실제 렌더링 픽셀 기준이므로 Retainer나 Designer 확대 배율에 따른 최종 화면 크기는 달라질 수 있다.

머티리얼 컴파일·저장과 머티리얼 에디터 미리보기를 확인했다.
실제 인벤토리 화면의 배율별 비교는 이번 작업에서 수행하지 않았다.
