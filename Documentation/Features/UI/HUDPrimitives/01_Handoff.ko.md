# HUD 도형 마스터와 로딩 화면 레퍼런스
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST. 새 에셋/문서 미커밋, 기존 사용자 변경 포함.

## 결과물
- 마스터: `/Game/Ter/UI/Style/Materials/HUDPrimitives/M_UI_HUDPrimitives`
- 인스턴스: `/Game/Ter/UI/Style/Materials/HUDPrimitives/Instances`
- 완성 예제: `/Game/Ter/UI/FrontEnd/Common/WBP_HUDLoadingReference` (부모 UserWidget)

첫 번째 참고 이미지의 구도를 바탕으로 남색 배경·그리드·미세 점·동심원·눈금·회전 호·사각/삼각 표식·분홍 LOADING 라벨을 구성했다. 46개 Image가 같은 마스터의 서로 다른 MI를 사용한다. 텍스트는 실제 TextBlock이다. 기존 로딩 화면이나 스킬 화면을 교체하지 않았으며 예제 WBP를 열거나 원하는 화면에 배치해 사용한다.

## WBP 편집
`HUDRoot > ReferenceScale > ReferenceSize_1920x1080 > ArtworkLayers`에서 각 Bounds의 Image를 편집한다. Canvas Panel 없이 Overlay/SizeBox/ScaleBox로 구성했다.
- 각 Bounds의 Width/Height Override: 레이어의 표시 크기.
- 각 Bounds의 Render Transform > Translation: 화면 중심 기준 위치.
- Image > Brush > Resource: 해당 MI.
- 이미지가 앞에 올수록 Overlay 자식 목록의 아래쪽에 둔다.
- ReferenceScale은 1920x1080 구도를 비율 유지해 맞춘다.

도형을 추가할 때 원하는 `MI_HUD_Preset_*`를 복제하고 Image의 Brush에 지정한다. 각 레이어를 따로 쌓으므로 위치/표시/애니메이션을 WBP에서 독립 편집할 수 있다. 반복 사용 시에도 마스터는 하나다.

## Shape 선택
|Shape|도형|주요 설정|
|---|---|---|
|0|원형 선/호/접선 방향 대시 링|Radius, Stroke, StartAngle, ArcSpan, Count, DashDuty|
|1|바깥으로 긴 방사형 대시·눈금|Radius, Stroke(대시 길이), DashWidth, Count, MajorEvery|
|2|면 또는 면 일부(원/도넛 부채꼴)|Radius, InnerRadius, StartAngle, ArcSpan|
|3|사각형 선/면/대각선|RectSize, Stroke, Filled, Diagonals|
|4|삼각형 선/면|RectSize, Stroke, Filled, Rotation|
|5|원형 면/점|Radius|
|6|가로·세로 직선/긴 대시|RectSize.X(길이), Stroke, Count, DashDuty, Rotation|
|7|그리드와 교차점|GridPitch, Stroke, DotRadius|
|8|배경 면/중앙 그라디언트·비네트|Color, SecondaryColor, Vignette|
|9|결정적 미세 사각 점 분포|GridPitch, DotRadius, Density, Seed|

세로 선/대시는 Rotation=90. 가로는 0. 사각 Diagonals는 0=없음, 1=/, 2=역방향 대각선, 3=둘 다. Filled는 0=외곽선, 1=면. 링 ArcSpan=360이면 전체 원이며 0~360으로 일부만 남길 수 있다. 링 Count=0은 연속 선이다. 17개 흰색 기본 프리셋을 함께 제공한다.

## 색과 모션
- Color: 현재 레이어의 주색, A는 투명도.
- SecondaryColor: 사각형 대각선/그리드 교차점/배경 중앙색. 영역마다 따로 색을 주려면 레이어를 분리한다.
- AccentColor: MajorEvery 간격의 큰 눈금 색.
- Opacity: 레이어 전체 투명도 0~1.
- Brightness: RGB 배율. GlowWidth/GlowStrength는 실제 포스트 프로세스 Bloom이 아닌 부드러운 투명 후광이다.
- Rotation: 최초 회전 각도. Spin: 초당 각도. 양수 시계, 음수 반시계, 0 정지. 셰이더 Time(ignore_pause=true)를 사용해 일시정지 메뉴에서도 회전한다.
- StartAngle: 12시=0도에서 시계방향. ArcSpan: 호 길이.
- LayerSize R/G: Image의 Width/Height와 같은 디자이너 픽셀 크기. Image를 비율 변경할 때 함께 맞춰야 선 두께/원이 일관된다. 자동 크기 감지 C++을 추가하지 않았다.
- Radius/Stroke/RectSize/GridPitch/DashWidth/GlowWidth는 디자이너 픽셀 단위다. ScaleBox로 전체를 줄이면 함께 줄어든다.

## 확인한 내용/제한
머티리얼 재컴파일 후 실제 통계 조회: PS 251 / VS 47 명령, pixel texture samples=0. 이는 셰이더 통계이며 프레임 시간 측정이 아니다. 새 WBP BP 컴파일 성공(error_count=0), 저장 및 디자이너 프리뷰 확인. 프리뷰 캡처의 흰 점선 박스는 디자이너 외곽선이며 머티리얼 도형이 아니다.
PIE/패키징 검증은 실행하지 않았다. C++ 변경이 없어 프로젝트 빌드는 필요하지 않다. 기존 화면에 배치한 뒤 16:9/다른 화면비와 UI DPI, pause 중 회전, MI 색/각도/대시 개수 변경을 확인한다. 새 ViewModel/View Binding은 필요 없는 장식 예제다. 실제 로딩률에 연결하려면 ArcSpan을 갱신할 데이터 연결을 별도 적용한다.
