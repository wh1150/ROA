## 2026-11-14 · RGB 프레임 마스크

모듈 카드 상태색 보완. 기존 상태 처리에서 외곽선과 구형 그리드만 착색하는 것을 확인했고, 디자이너의 새 마스크 배경에 상태색을 연결했다. Live Coding 성공 후 L_HUDTest PIE의 실제 카드에서 미장착 선택 초록과 장착 파랑, 빈 소켓 흰색의 이미지 색을 읽어 확인했다. PIE 화면 캡처는 해당 UI 레이어를 담지 않아 화면 픽셀은 미검증이다. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 18:06 KST.

모듈 정보 카드 정렬 완료. `MI_BG_ModuleMasked` 저장 및 외곽선 MI와 보정값 동일 확인, 셰이더 통계 조회 성공. Designer 544×421 캡처에서 하단과 모서리 윤곽을 확인했다. PIE와 다른 크기 조합은 미실행. 기존 사용자 미저장 WBP 두 개와 Tile_Chamfer 텍스처는 그대로 두었다. 근거는 Saved/Backups/ModuleMaskAlignment-20261114/verified.json 및 Saved/Screenshots/MCP/capture_widget_designer_result_20261114_174510_813.png. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 KST.

기준: develop / 3af4e63d8 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

완료: 마스터 최종 Opacity에 선택 마스크 추가, 09 Frame Mask 그룹·RGB 선택·같은 프레임 UV 보정 파라미터 노출, 예제 MI 생성/저장. 기본 Use Frame Mask=false, 예제 Use Frame Mask/Use Fill=true, Blue만 true. 기존 Emissive 연결과 활성 Composite 보존, 기존 MI 설정 변경 없음.

검증: 셰이더 컴파일과 저장 완료. 에디터 250×250 프리뷰에서 B 내부/ R 선/ G 장식 영역이 각각 표시되고 B 내부에만 점 패턴이 잘리는 것을 확인했다. 테스트한 예제 MI는 B+흰 Fill 상태로 복원했다. 기본 마스터 셰이더 통계 수정 전후 동일. 스크린샷 Saved/Screenshots/MCP_20261114_164749.png(B), 164832.png(R), 164855.png(G), 164944.png(Dots). 적용 내역 Saved/Backups/LayeredBackground-Mask-20261114/applied.json.

미검증: PIE, 14종 모든 해상도/비율/UMG 틴트 조합, 실제 GPU 비용. C++ 변경이 없어 UBT 빌드는 실행하지 않았고 관련 머티리얼 셰이더를 컴파일했다. WBP_Panel_Frame/MI_BG_ModalPanel 사용자 미저장 상태는 유지한다. 프레임 마스크 원본, 실제 UI 배치, 기존 MI는 이번 변경 대상이 아니다.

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
