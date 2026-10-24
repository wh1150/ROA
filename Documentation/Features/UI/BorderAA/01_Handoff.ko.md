# 일반 / 쉬어 Border AA

- 일반용: `/Game/Ter/UI/Style/Materials/Instances/Common/MI_UI_Border_AA`.
- 쉬어·회전용: `/Game/Ter/UI/Style/Materials/Instances/Common/MI_UI_Border_AA_Shear`.
- 쉬어용을 쓸 Border의 Appearance → Brush → Image에 새 MI를 지정한다. Draw As는 Image를 사용한다.
- 기존 Overlay의 Shear·Angle, 위젯 크기·배치는 그대로 유지한다.
- ThicknessPixels, InsetPixels, AAWidth, BorderColor, FillColor는 일반용과 동일하다.
- 기본 AAWidth는 1이다. 과도한 AAWidth는 경계를 넓힐 수 있다.

쉬어용은 기울어진 경계의 화면 픽셀 커버리지를 더 정확하게 계산한다. 확대/축소 시
픽셀 이하 크기의 도형이 옅어지는 현상이나 Retainer의 추가 리샘플링까지 제거하지는 않는다.
현재 위젯 Brush는 자동 교체하지 않았다. Designer에서 필요한 요소에만 선택한다.

셰이더 컴파일·수치 검증은 완료했다. 사용자 Designer에서 사진의 울렁임이 해소됐는지
실제 확대/축소 비교는 아직 확인하지 못했다.

## Pixel Snapping 보정

쉬어용으로 바꿔도 동일하다는 사용자 재보고 후 Slate 정점 변환까지 확인했다.
WBP_PlayerStateWidget의 세 막대 Image / Image_1 / Image_37은 Pixel Snapping을
Inherit → Disabled로 변경했다. Details → Rendering → Pixel Snapping에서 조절한다.
쉬어·회전된 AA 도형은 정점 픽셀 반올림을 끄고 머테리얼이 경계 coverage를 처리하게 한다.
다른 텍스트·위젯의 스냅은 그대로 유지한다.

Designer 확대/축소는 별도의 샘플링을 포함하므로 게임의 실제 크기에서도 확인해야 한다.
640×360 Designer 캡처 전후 차이는 확인했으나 모든 줌/이동에서 울렁임이 없음을 보증하지 않는다.
