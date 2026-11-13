# UI 프레임 14종 사용법

2026-11-13 KST에 `develop` / `c35e48fa9`와 미커밋 변경을 기준으로 작성했다. 사용자가 제공한 레퍼런스의 14개 형태를 Ter의 재사용 가능한 UI 머티리얼로 만들었다. 이번 적용 범위는 프레임 라이브러리 제작이다.

2026-11-13 KST 모듈 엔트리 후속. `WBP_ModuleEntry → SocketIcon → Slot (Overlay Slot)`의 가로·세로 정렬을 Center로 변경했다. 아이콘 크기는 Brush의 Image Size에서 조절하며 현재 값은 32×32다. 기존 사용자 편집이 같은 에셋에 미저장 상태로 있어 이번 변경도 열린 에디터의 메모리에 있다. 기존 편집과 함께 저장할 때 해당 위젯에서 Ctrl+S를 누른다.

제목 배경은 `SocketBarBackground`가 사용하는 `MI_UI_Frame_Panel_Angled`와 부모 `SizeBox_0`의 Height Override 40에 영향을 받는다. 이 패널을 낮은 높이로 표시하면 상·하 보호 영역을 맞추기 위해 가로 모서리도 함께 줄어든다. 같은 제목 높이에서 헤더 전용 형태가 필요하면 Brush에 `MI_UI_Frame_Bar_Bevel`을 지정해 비교한다. 아이콘과 제목 배경은 별도의 위젯이다.

콘텐츠 브라우저에서 `/Game/Ter/UI/Style/Materials/Frames`를 연다. 모든 인스턴스 이름은 `MI_UI_Frame_`으로 시작한다.

| 종류 | 인스턴스 이름의 뒷부분 |
| --- | --- |
| 패널 5종 | Panel_Angled, Panel_DoubleRail, Panel_Grid, Panel_Wide, Panel_Console |
| 소형 프레임 4종 | Tile_Chamfer, Tile_Octagonal, Tile_Rounded, Tile_Cross |
| 바 5종 | Bar_Slashed, Bar_Solid, Bar_Bevel, Bar_Notched, Bar_Rail |

WBP 디자이너에서 Image의 Brush → Image에 원하는 인스턴스를 지정하고 Draw As를 Image로 설정한다. Image를 Overlay의 첫 자식에 배치하고 Hit Test Invisible로 지정하면 콘텐츠 뒤에서 입력을 가로채지 않는다. 머티리얼이 위젯의 실제 표시 크기를 읽어 외곽선과 모서리를 보호한다. `CornerScale`로 보호 영역의 크기를 조절한다. 격자 패널과 X 프레임은 무늬 전체의 비율을 유지하고 남는 영역이 투명하다. 아주 작은 위젯에서는 보호 영역이 겹치지 않도록 함께 축소된다.

14종의 기본 RGB는 흰색이다. 인스턴스의 OutlineColor, AccentColor, FillColor로 외곽선·강조선·채움을 각각 바꾼다. 각 색의 A는 해당 레이어의 투명도이고 Opacity는 전체 투명도다. 바는 주로 AccentColor를 사용한다. 화면별 색이 필요하면 해당 인스턴스를 복제해 조정한다.

Designer에서 Image의 가로 폭을 늘려 모서리와 선 두께를 비교한다. 흰색 바에 흰색 텍스트가 놓인 화면은 바와 텍스트의 색을 맞춰 가독성을 확인한다. 에셋 데이터 검증과 셰이더 통계, 기존 WBP_ModuleInfoWidget의 흰색 표시를 확인했다. PIE 및 모든 프레임의 여러 해상도 시각 검증은 미실행이다. 추가 ViewModel이나 View Binding 설정은 필요 없다.
