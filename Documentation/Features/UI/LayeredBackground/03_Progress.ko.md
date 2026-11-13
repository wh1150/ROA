# UI 레이어 배경 머테리얼 — 진행도

## 2026-11-13 · 패턴 그라디언트

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 마스터와 열려 있던 에디터 사본의 활성 Composite를 수정하고 마스터를 재컴파일·저장했다. `MI_BG_SocketHeader` 프리뷰에서 점이 왼쪽 회색에서 오른쪽 검정으로 어두워지는 것을 확인했다. 그리드 프리뷰와 PIE는 미검증이다. 원본 에셋은 `Saved/Backups/LayeredBackground-Gradient-20261113`에 있다.

## 2026-10-23

### 완료
- 조사: /Game/Ter/UI WBP 48개, 배경 스택 21개 분류(A~F + 기타).
- M_UI_LayeredBackground 생성(9 레이어), MI_BG_* 9개 생성.
- WBP 8개 교체: InventorySocketEntry, InventorySocketIconEntry, InventoryPlayerModuleWidget,
  InventoryPlayerSocketWidget(HeaderBack, InfoBack), InventoryModuleSocketEntry, InventoryAdditionalModuleSlot,
  InventoryPlayerWidget, InventorySugetBotWidget.

### 검증
- 전 레이어 켠 TEST MI로 셰이더 컴파일 확인(PS 310) 후 TEST MI 삭제.
- 디자이너 프리뷰 전/후 비교: AdditionalModuleSlot 픽셀 동일, ModuleSocketEntry/SocketIconEntry/헤더 거의 동일,
  모듈 바·정보 패널은 픽셀 샘플 기준 1~4 레벨 차이, InventoryPlayerWidget 상하단 가장자리가 약간 밝음(약 10 레벨).
- WBP 8개 컴파일 성공, PIE에서 인벤토리 열기 정상 표시.
- 미검증: 패키징 빌드, CRT 애니메이션의 시간 경과 비교, 다른 해상도/DPI.

### 남은 작업 / 후보
- 참조 0이 된 MI는 아래 "MI 정리 / 폴더링"에서 삭제 완료. 부모 머테리얼(M_Dots, M_InventoryDotsGradation,
  M_InventoryGridBack/Front, M_Gradation, M_InventoryCRT, M_CrossGrid)은 유지 결정.
- 미적용 단일 Border 패널(PauseMenu, ConfirmDialog, SaveSlotPopup, SystemMenu, ScanInfo Border_461)은 스택이 아니라 제외.

## 2026-10-23 MI 정리 / 폴더링

- 삭제(참조 0, C++/Config 참조 없음 확인): MI_Gradation, MI_InventorySugetBotCRT, MI_Inventory_CrossGrid,
  MI_ModuleSocektCrossGrid, MI_ModuleSocket_Grid, MI_Player_BackgroundNoise, MI_Suget_BackgroundNoise,
  MI_SocketHeaderCrossGrid, MI_SocketInfoCrossGrid, MI_SocketInfoIconGrid.
- 유지(사용자 결정): 이전부터 미사용인 MI 11개(HUDSurface 변형, MI_Block, MI_CrossGrid, MI_State_Grid,
  MI_PP_TargetInfoBackgroundNoise, MI_TargetInfo_Gauge(_Default) 등), 부모 머테리얼 전부.
- `Materials/Instances/` 하위로 이동: Background 9 · Common 12 · HUD 8 · TargetInfo 19 · Inventory 4.
  참조자는 이동 전후 동일함을 레지스트리로 비교 확인. 리다이렉터 없음.
- Config/DefaultGame.ini의 ToggleFrame/CheckMaterial 경로를 Common으로 수정(에디터 재시작 후 반영).
- 남은 후보: MI_TargetInfo_Gauge, MI_TargetInfo_Gauge_Default는 부모가 비어 있다.

## 2026-10-23 네이밍 정리

- 규칙: `MI_<영역>_<역할>[_<변형>]`, `M_<영역>_<역할>`. 영역 = UI(공용) / BG / HUD / TargetInfo / Inventory.
- MI 27개, 마스터 25개 이름 변경(전체 매핑은 아래). 참조는 rename_assets로 자동 갱신, 디스크의 .uasset에서 옛 경로 문자열 0건 확인.
  - 마스터: M_BackgroundNoise→M_UI_Noise, M_BoxGrid→M_UI_BoxGrid, M_CrossGrid→M_UI_CrossGrid, M_Dots→M_UI_Dots,
    M_Gradation→M_UI_Gradation, M_RadialGauge→M_UI_RadialGauge, M_UIBorderAA→M_UI_Border_AA, M_HUDSurface→M_HUD_Surface,
    M_Block/LeaderBox/LeaderLine/LockonBackgroundNoise/PP_TargetInfoBackgroundNoise/TileBlock/Warning→M_TargetInfo_Block/
    LeaderBox/LeaderLine/Noise_Lockon/Noise_PP/ShieldTile/Warning, M_Info→M_Inventory_Info, M_Inventory*→M_Inventory_*,
    M_ModuleSocket→M_Inventory_ModuleSocket, M_SelectionBar→M_Inventory_SelectionBar.
  - MI: MI_UIBorderAA→MI_UI_Border_AA, MI_CrossGrid→MI_UI_Pattern_CrossGrid, MI_HUDSurface*→MI_HUD_Surface*,
    MI_Charging_Grid/State_Grid/PlayerState_*→MI_HUD_*, ArmorInfo/Leader*/BackgroundNoise/TileBlock/Warning/Block→MI_TargetInfo_*,
    아이콘 3종→MI_Inventory_Icon_*, MI_ModuleWarning→MI_Inventory_ModuleWarning.
- M_BackgroundTintSuget는 M_BackgroundNoise를 가리키던 리다이렉터였다. 이름 변경 중 같은 객체가 두 번 바뀌어 즉시 M_UI_Noise로 되돌렸고,
  리다이렉터는 참조가 없어 삭제했다.
- C++: TerHUDSurfaceTest의 M_HUDSurface 경로를 M_HUD_Surface로 수정.
- 기존 문제(미수정): TerInventoryPlayerWidget이 `/Game/Ter/UI/FrontEnd/Inventory/Materials/Elly/M_InventoryBodyLeaders`를
  로드하지만 해당 경로에 에셋이 없다(실제 에셋은 Style/Materials/M_Inventory_BodyLeaders, 참조 0).
