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
