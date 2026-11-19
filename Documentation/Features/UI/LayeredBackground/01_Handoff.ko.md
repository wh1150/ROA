## 2026-11-14 · RGB 프레임 마스크

모듈 정보 카드의 마스크 배경에도 외곽선과 같은 장착·선택 색을 적용했다. `WBP_ModuleInfoWidget`의 `InfoBackground_1`에서 배경 MI를 편집하며 기본 브러시 틴트는 흰색을 사용한다. 인벤토리에서 엘리 상세에 진입해 장착 정보의 파란 패턴과 미장착 후보의 초록 패턴을 비교한다. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 KST.

모듈 정보 카드 정렬 수정. `MI_BG_ModuleMasked`의 크기 보정값을 카드 외곽선에 쓰는 `MI_UI_Frame_Tile_Chamfer`와 맞췄다. 다른 모양으로 바꿀 때는 같은 텍스처와 함께 대응하는 프레임 MI의 FrameDesign, FixedMargins, CornerScale을 복사한다. `WBP_ModuleInfoWidget` Designer에서 하단 꺾임과 모서리를 확인했다. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 KST.

기준: develop / 3af4e63d8 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

M_UI_LayeredBackground의 MI에서 `09 Frame Mask` 그룹을 사용한다.

1. Use Frame Mask를 오버라이드하고 값을 켠다.
2. Frame Mask Texture에 /Game/Ter/UI/Style/Materials/Frames/Masks의 텍스처를 지정한다.
3. Mask Red / Mask Green / Mask Blue 중 원하는 채널을 켜고 나머지는 끈다. 여러 채널은 합집합이며 모두 끄면 전부 투명하다. 기본은 Blue만 켜져 있다. MI의 왼쪽 체크는 오버라이드, 오른쪽 체크가 실제 값이다.
4. 기존 Fill/Gradient/Dots/Grid/CRT 레이어를 원하는 대로 설정하고 Image/Border의 Brush Material로 이 MI를 지정한다. 레이어가 전부 꺼져 있으면 마스크를 켜도 보이지 않는다.

예제: /Game/Ter/UI/Style/Materials/Instances/Background/MI_BG_FrameMasked. Panel_Angled의 B 영역에 흰 Fill을 표시하도록 저장했다. 기존 사용 중인 WBP나 배경 MI에는 자동 적용하지 않았다. 프레임과 겹쳐 쓸 경우 대응하는 MI_UI_Frame_*의 FrameDesign/FixedMargins/CornerScale도 동일하게 복사한다. 텍스처 선택만으로 프레임별 보호 여백이 자동 변경되지는 않는다.

마스크 기능 기본값은 꺼짐이다. 마스크의 색은 표시색이 아니라 투명도 커버리지로만 사용한다. 실제 색상은 기존 레이어 파라미터/UMG 틴트로 정한다. 에디터 프리뷰에서 R/G/B 개별 영역과 B 영역의 점 패턴 클리핑을 확인했다. PIE·전체 14종의 크기별 검증은 미실행이다. 사용자 미저장 WBP_Panel_Frame/MI_BG_ModalPanel 값은 저장·편집하지 않았다.

# UI 레이어 배경 머테리얼 — 인수인계

## 2026-11-13 · 패턴 그라디언트

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. MI에서 `Use Gradient`와 점 또는 그리드 레이어를 함께 켜면 기존 Gradient Start/End Color가 패턴 색에도 곱해진다. 그라디언트 색의 알파로 틴트 강도를 조절한다. 검정 끝점은 패턴을 어둡게 한다.

`MI_BG_SocketHeader` 프리뷰에서 시작 회색(0.224), 끝 검정, Axis 0으로 점이 오른쪽으로 갈수록 어두워지는 것을 확인했다. 그리드는 그리드와 그라디언트가 함께 켜진 인스턴스에서 확인한다.

## 목적

Border/Image를 여러 장 쌓아 만들던 UI 배경을 머테리얼 하나(`M_UI_LayeredBackground`)와
머테리얼 인스턴스(MI)로 대체한다. 배경 느낌은 MI 파라미터로 조정하고, 위젯에는 Image 또는 Border 하나만 둔다.

## 에셋

- 마스터: `/Game/Ter/UI/Style/Materials/M_UI_LayeredBackground` (Domain UI, Translucent)
- MI: `/Game/Ter/UI/Style/Materials/Instances/Background/MI_BG_*`

| MI | 사용 위치 | 레이어 |
| --- | --- | --- |
| MI_BG_SocketTile | SocketEntry / PlayerModule 의 소켓 아이콘 타일 (`SocketTileBackground`) | Gradient |
| MI_BG_SocketIconTile | SocketIconEntry 타일 (`SocketTileBackground`) | Fill(4px 안쪽) + Cross Grid |
| MI_BG_ModuleBar | SocketEntry / PlayerModule 모듈 바 (`SocketBarBackground`) | Dots + Texture |
| MI_BG_SocketHeader | PlayerSocket 헤더 (`HeaderBack/HeaderBackground`) | Fill + Cross Grid |
| MI_BG_SocketInfoPanel | PlayerSocket 정보 패널 (`InfoBack/InfoBackground`) | Fill + Texture + Cross Grid |
| MI_BG_ModuleSocket | ModuleSocketEntry 메인 소켓 Border (`MainSocketEmpty_1`) | Fill + Cross Grid |
| MI_BG_ModuleSlot | AdditionalModuleSlot Border (`AdditionalSlotEmpty`) | Box Grid |
| MI_BG_InventoryPanel | InventoryPlayerWidget 배경 (`BackgroundOverlay/PanelBackground`) | Texture + Cross + Line Grid + Fine Grid |
| MI_BG_SugetPanel | InventorySugetBotWidget 배경 (`BackgroundOverlay/PanelBackground`) | Texture + CRT(애니메이션) |

## 사용법

1. 새 배경은 기존 `MI_BG_*`를 복제하거나 마스터에서 MI를 만든다.
2. MI의 각 그룹 맨 위 `Use ...` 스위치로 레이어를 켠다. 꺼진 레이어는 셰이더에서 제외되어 비용이 없다.
3. 위젯에는 Image(또는 내용을 감싸는 Border) 하나에 MI를 지정한다. 위젯 Color and Opacity/Brush Color는 곱해진다(흰색=MI 그대로).

레이어는 아래에서 위로 고정 순서로 합성된다:
`00 Fill → 01 Gradient → 02 Box Grid → 03 Texture → 04 Dots → 05 Cross Grid → 06 Line Grid → 07 Fine Grid → 08 CRT`

| 그룹 | 주요 파라미터 |
| --- | --- |
| 00 Fill | Fill Color(알파=불투명도), Fill Inset Pixels |
| 01 Gradient | Start/End Color, Axis(0=좌→우, 1=위→아래), Start/End(같으면 단단한 분할) |
| 02 Box Grid | Box Color, Box Count(축당 칸 수, 위젯 비율 따라 늘어남), Box Line Width |
| 03 Texture | Texture Map, Color, Opacity, Radial Radius/Density(중앙 원형 감쇠), Offset X/Y Pixels |
| 04 Dots | Dot Color, Pitch Pixels, Radius, Strength, Opacity, Fade To Right, Backdrop(점 사이 검정 불투명도) |
| 05 Cross Grid | Cross Color, Count(짧은 변 기준 칸 수), Half Width/Length, Softness, Opacity |
| 06 Line Grid | Cell/Line Color, Count, Width, Opacity, Edge Scale/Power(상하 비네트), Left Fade |
| 07 Fine Grid | Color, Count, Width, Major Every/Extra Width, Cross Extra/Half Length, Dot Every/Radius/Brightness, Opacity, Edge Power, Left Fade |
| 08 CRT | Center/Edge/Sweep Color, Dot Pitch/Radius/Strength, Sweep Speed/Width/Brightness/Upper Ratio/Gap, Left Fade, Opacity |

픽셀 단위 값(Pitch, Inset, Offset, Sweep Width 등)은 화면 픽셀이다. Count 값은 칸 수다.

## 주의사항

- 레이어 순서는 고정이다. 예: 단색을 패턴 위에 덮는 구성은 해당 패턴의 Opacity를 줄여 표현했다(SocketInfoPanel).
- 기존 HorizontalBox 분할 배경(바 왼쪽 약 5px 회색 띠)은 재현하지 않았다.
- 교체로 참조가 끊긴 기존 MI 10개는 삭제했다. 부모 머테리얼(M_UI_Dots, M_Inventory_DotsGradation, M_Inventory_GridBack/Front, M_UI_CrossGrid 등)은 남겨 두었다.
