# UI View Binding 인수인계

HUD, TargetInfo, Inventory의 표시 연결은 각 Widget Blueprint의 **View Bindings** 패널에서 편집한다. 메시지 라우터/GAS에서 ViewModel로 전달하는 데이터 경로와 실제 장착 처리는 기존 시스템을 사용한다.

| WBP | ViewModel | 표시 연결 |
| --- | --- | --- |
| `/Game/Ter/UI/Hud/WBP_TerUIHUDScreen` | TerCombatHUDViewModel | HUDOpacity → 각 UIExtensionPointWidget RenderOpacity |
| `/Game/Ter/UI/Hud/MainHUD/WBP_PlayerStateWidget` | TerPlayerHealthViewModel | HPPercent → ProgressBar_367.Percent, GetHPText → CommonTextBlock_125.Text, RegenerativeArmorPercent → ApplyShieldPercent |
| `/Game/Ter/UI/Hud/TargetInfo/WBP_TargetHPInfoWidget` | TerTargetInfoViewModel | HealthPercent → ProgressBar_367.Percent, MaxHealth → UpdateGaugeWidth |
| `/Game/Ter/UI/Hud/TargetInfo/WBP_TargetInfoHUD` | TerTargetInfoViewModel | DisplayName/GetHealthText/GetMarkerSummary/GetShieldSummary → SetTarget… 표시 함수 |
| `/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoLayout` | TerArmorInfoViewModel | DisplayName/GetArmorText → SetArmorDisplayName/SetArmorValueText, 게이지 값 → SetArmorGauge… 함수 |
| `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget` | TerEquipmentViewModel | GetInventoryListItems → CommonListView_88.SetListItems |

HUD와 Inventory는 Create Instance를 사용하고 Construct/Destruct에서 BP가 StartListening/StopListening을 호출한다. Inventory는 동일한 모델을 SetEquipmentViewModel에 전달해 소켓 선택·장착 입력과 공유한다.

TargetInfo와 ArmorInfo는 Manual 소스를 사용한다. OnTargetInfoChanged와 OnArmorViewModelChanged 이벤트에서 BP의 생성된 Set Ter … View Model 노드로 현재 모델을 전달한다. 이후 필드 변경은 View Binding이 처리한다.

텍스트 복호화를 유지하려면 TextBlock.Text에 직접 연결하지 말고 `Target Info|Bindings`, `Target Info|Armor|Bindings` 카테고리의 텍스트 함수를 목적지로 사용한다. 게이지 크기와 위젯 계층·배치는 BP에서 관리한다.

인벤토리 조작은 소켓 클릭 → 인벤 포커스 → 아이템 단일 클릭 장착이다. 첫 Esc는 부위 필터를 유지하며 소켓으로, 다음 Esc는 전신샷으로 돌아간다.
