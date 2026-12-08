## 2026-11-14 23:19 KST · 레거시 Construct 참조 제거

기준 develop / 3af4e63d8 및 미커밋 변경. 승인 범위는 현재 모듈 정보 WBP의 Accessed None 수정이다. /Game/Ter/UI/FrontEnd/Inventory/WBP_ModuleInfo EventGraph에서 K2Node_CallFunction_1/0(SetColorAndOpacity), K2Node_VariableGet_4/5/7을 제거했다. Construct가 MarkerNameText_4를 역참조하고 Description_Normal 색상을 고정값으로 덮어쓰던 경로를 없앴다. 네이티브 optional 속성 이름과 호환 경로, 사용자 레이아웃·스타일·MVVM 바인딩은 보존했다. 이전 getter를 가짜 위젯으로 채우지 않는다. 원본 에셋과 그래프 백업은 Saved/Backups/ModuleInfoNullReference-20261114 및 Saved/ModuleInfoGraphBeforeFix.txt다. 삭제 도구의 WS 타임아웃 뒤 실제 삭제·컴파일·저장은 TerGame.log에서 확인했다. 검증 기준 로그 표식 BASELINE_MARKER_FIX 이후 해당 오류 0건. PIE 재진입과 두 카드의 MVVM View 존재 확인 후 테스트 PIE 종료.

## 2026-11-14 · 관련 코드 정리

기준 develop / 3af4e63d8 및 미커밋 변경. 신규 행 VM의 UpdateColor/UpdateIcon 호출을 UpdateAppearance로 통합했다. 일반·활성·비활성·특수 행은 동일 메서드에 각각의 텍스트색, 아이콘색, 표시 여부를 전달한다. 이전 카드 처리 분기 안에서 도달할 수 없는 신규 행 VM 갱신 분기를 제거했다. 현재 동적 카드에서는 이전 이름 검색을 생략한다. 소켓 NativeDestruct에서 CancelSocketPresentation과 슬롯 구독 해제, Manual VM 해제를 수행한다. PIE 종료 로그에서 TransBuffer → TerInventoryModuleSocketItem → 이전 GameInstance 참조를 확인했으며 관련 런타임 포인터를 NonTransactional로 지정했다. 공개 View Binding 필드와 BP 편집 색상 속성을 계속 사용한다. 검증은 최신 진행 현황을 따른다.

## 2026-11-14 · 효과 분류와 독립 색상

기준 develop / 3af4e63d8 및 미커밋 변경. 표시 행의 bIsAttributeEffect는 Persistent GAS Modifier 여부로 생성한다. 원본 Label/Value도 보존해 설명 포맷을 쓰는 일반 속성값을 일반효과로 분류한다. MakeModulePresentation은 해당 플래그와 bUseDescription을 조합해 일반효과와 설명형 특수효과를 구분한다. 세트 단계는 실제 bActive 상태를 사용해 활성/진행 색을 선택한다. 비활성 효과 설명은 회색, 아이콘은 초록이고, 미충족 단계 제목은 별도 ProgressSetStageTextColor의 초록이다. 기존 장비 View Binding 세 개와 전력 View Binding 다섯 개를 공유한다. 본문의 Manual 소스 ModuleInfoData는 설명, WattInfo, 세트/특수 제목, 네 제목 색을 One Way To Destination으로 전달한다. 공통 행의 Manual 소스 EffectLine은 EffectText, EffectColor, IconColor, IconVisibility를 바인딩한다. 모든 레이아웃은 WBP에서 구성하고 일반/세트/특수 Dynamic Entry Box가 같은 WBP_ModuleInfoLineEntry를 재사용한다. 행 개수 증가 시에만 풀을 확장하고 값 갱신은 FieldNotify의 변경 비교를 사용한다. 텍스트 복호화는 기존 연출 경로를 유지한다.

소켓 배경은 UTerInventorySocketStyleViewModel을 각 재사용 엔트리가 소유한다. UTerInventoryModuleSocketItem.SlotViewModel은 기존 장비 슬롯 VM 참조이며, 엔트리가 EquippedItem FieldNotify를 구독한다. 선택 이벤트와 장착 변경 때만 배경색을 갱신한다. 목록 해제와 위젯 종료 때 구독을 해제한다. WBP_ModuleSocketEntry의 Manual SocketStyle 소스가 MainSocketEmpty_1.BrushColor에 One Way To Destination으로 연결되며 SocketIcon에는 바인딩하지 않는다. 스겟처럼 실제 슬롯 VM이 없는 표시용 소켓은 빈 상태로 처리한다.

## 2026-11-14 · 새 인벤토리 레이아웃 연결

기준 develop / 3af4e63d8 및 미커밋 변경. 사용자 요청 범위는 새 WBP 구조와 기존 데이터 재연결이다. `WBP_InventoryWidget`은 기존 장비 VM의 One Way View Binding으로 InventoryList와 두 카드의 ApplyModulePresentation을 갱신한다. 분리된 `WBP_ElectronicGauge`는 부모가 주입한 Manual 장비 VM과 기존 다섯 텍스트 바인딩을 사용한다. 상세 소켓은 새 `SocketList`, `SocketListBounds` 이름을 기존 선택·전환 경로에 연결한다. `WBP_ModuleInfo`의 일반/세트 영역에 디자이너 Dynamic Entry Box 두 개를 두고 기존 `WBP_ModuleInfoLineEntry`를 공통 엔트리로 사용한다. 본문에는 Manual `ModuleInfo` 소스의 UTerModuleInfoViewModel, 효과 행에는 Manual `EffectLine` 소스의 UTerModuleEffectLineViewModel을 주입한다. 설명·전력·세트 제목과 각 행의 문구·상태색은 One Way To Destination 바인딩으로 전달한다. 가변 행에만 풀 생성을 쓰며 기존 정보 카드의 상태색과 텍스트 복호화 경로를 공유한다. 전력은 Presentation.PowerText에 분리하며 이름에 W 단위를 붙이지 않는다.

## 2026-11-14 · 분리 전력 위젯 연결

기준: develop / a15a9fbf3 + 미커밋 변경.

승인 범위: 사용자 분리 전력 WBP 및 인벤 부모의 C++/View Binding/BP 연결 복구. 새 TerElectronicGaugeWidget은 WBP 내부 PowerUsageBar를 BindWidget으로 보유하며 Manual 장비 VM을 MVVMView에 주입/해제한다. NativeConstruct 이전 주입도 캐시하여 재적용한다. 부모의 기존 FieldNotify 구독·전력 보간은 유지하고 직접 위젯 이름 검색을 제거한다. 모델 해제 시 보간 상태를 초기화하여 재오픈 동일 사용량에도 갱신한다. VM GetMaxPowerText를 추가하여 이전 부모 BP의 FloatToText 변환 그래프에 의존하지 않는다. 레이아웃/머티리얼/게임플레이 장착 규칙은 변경하지 않는다. 새 Tick/동기 로딩/에셋 경로 하드코딩은 없다. 백업: Saved/Backups/ElectronicGaugeSplit-20261114.

## 2026-11-13 · KeyHint 설명 문구 숨김 수정

기준: develop / d1ec829fa + 미커밋 변경.

사용자가 수정한 InventoryModuleLeft/Right의 Label 이전/다음을 보존한다. UTerKeyHintWidget::ApplyIcon에서 KeyText가 없는 경우 KeyLabel을 키 이름 폴백으로 사용하면서 텍스처 로드 시 Collapsed로 숨기던 원인을 수정했다. Label이 있으면 KeyLabel은 설명 표시를 유지하고, Label이 비어 있을 때만 기존 폴백을 사용한다. WBP 레이아웃/문구/매핑은 변경하지 않는다. 새 로딩·Tick·객체 생성은 없다. 빌드 및 PIE 확인 진행 중.

## 2026-11-13 · 새 이전/다음 부위 KeyHint 연결

기준: develop / d1ec829fa + 미커밋 변경.

InventoryModuleLeft/Right를 BindWidgetOptional로 연결했다. 기존 InventoryPreviousModule/InventoryNextModule 사용자 키 매핑을 공유하여 기본 Q/E, 패드 L1/R1 및 사용자 재매핑을 표시한다. OnClicked는 기존 SelectPreviousModules/SelectNextModules에 연결하며 생성 시 중복 등록 방지, 종료 시 해제를 수행한다. 기존 ModuleTabRow의 버튼도 유지한다. WBP_InventoryWidget의 두 새 KeyHint에 이전 부위/다음 부위 문구와 TabPrevious/TabNext 유형을 도구로 저장했다. 공용 WBP_KeyHint 구조와 MVVM은 변경하지 않았다. 필수 수동 에디터 작업은 없다. WBP 컴파일 오류0 및 저장, TerGameEditor 빌드 성공. PIE에서 새 위젯의 이전 부위/다음 부위 문구, keyboard_q/keyboard_e 텍스처와 버튼 클릭 경로를 확인했다. 오른쪽 클릭으로 None→Character, 왼쪽 클릭으로 Character→Suget, 오른쪽으로 Suget→Character 전환을 확인했다. 실제 패드 입력 및 옵션 재매핑 조작은 이번에 실행하지 않았으며 기존 연결을 공유한다.

## 2026-11-13 · 동일 전력 복귀 프리뷰 수정

기준: develop / c35e48fa9 + 미커밋 변경.

실제 사용량과 목표 예상량이 같아져도 표시 예상량의 보간이 끝날 때까지 프리뷰를 유지한다. 실제 바는 UsedPower에 고정하고, PowerPreviewColor는 전력 차이가 0인 재목표에서 갱신하지 않아 기존 회색/초록색을 유지한다. 이동 종료 시 PreviewPercent=-1로 복귀한다. 기존 인벤토리 레이아웃과 MVVM 연결은 유지하며 새 Tick/로딩은 없다. 이전 렌더링 문제는 전용 머티리얼의 Size/Gap/Preview/DeltaColor 입력 누락을 확인하여 복구하고 저장했다. 이전 파라미터 수치 검증은 화면 렌더링 검증과 다르다. 빌드 성공. PIE 재현 프레임 기록(Saved/PowerPreviewReturnVerification.json)에서 실제 fill0.35 고정, preview0.7→0.35 중간값·단조감소·회색유지·종료시 비활성 5항목 통과했다. 화면 캡처 도구가 UMG를 포함하지 않아 렌더링 화면 확인은 미완료다. 카메라 연결 요청으로 작업을 전환했다.

## 2026-11-13 · 교체 예상 전력과 상태 색상

기준: develop / c35e48fa9 + 미커밋 변경.

검증(2026-11-13): TerGameEditor 최종 빌드 성공, WBP_InventoryWidget 컴파일 오류 0 및 저장. PIE에서 증가 0→35 회색, 이동 예상 70→35 초록색, 105/100 초과 전체 빨강 및 실제 장착 거부, 선택 해제 70 복귀, 79/80/100/101 경계 색상을 확인했다. 일시적으로 VM 사용량을 변경한 경계 테스트와 실제 장착/이동 테스트를 구분한다. 프레임 기록은 70→79→99→105 및 복귀 105→96→76→70으로 증가/감소 중간값과 단조 보간을 확인했다(Saved/PowerPreviewVerification.json). 테스트 PIE는 종료했다. 최종 빌드 후 후속 PIE에서 동일 아이템/동일 전력의 PreviewPercent=-1(프리뷰 비활성)을 확인했다. VM 최대치를 임시로 1000으로 설정하여 100칸·갭0을 확인하고 실제 최대치100으로 복구했다. View Binding: VM GetDisplayedPowerText→UsedPowerText.Text, GetPowerTextColor→UsedPowerText.ColorAndOpacity, GetPowerBudgetColor→MaxPowerText/PowerSeparatorText.ColorAndOpacity 모두 단방향이다. 기존 VM 생성/할당과 MaxPower 숫자 바인딩은 유지한다. 관련 에디터 설정은 도구로 반영했으므로 필수 수동 작업은 없다.

승인 범위: 인벤토리 전력 예상량/상태 표시. EquipmentManager는 수정하지 않는다. EquipmentViewModel.RefreshPowerPreview는 GetPowerCost와 GetAppliedPowerCost를 사용해 대상/원래 소켓 비용을 중복 없이 차감한다. 이미 대상에 장착된 동일 아이템은 변화 0. PreviewPower/bHasPowerPreview가 기존 플레이어 위젯 전력 보간을 갱신하며, 숫자는 VM GetDisplayedPowerText로 전달한다. UsedPower는 실제값으로 보존한다. 새 전용 M_UI_InventoryPowerGauge와 기존 MI_UI_ElectronicGauge를 연결하여 공용 옵션 Gauge를 보호한다. 색상 MID 파라미터는 바뀔 때만 전송하고 예상 채움만 보간 중 업데이트한다. 소스 교체/해제는 기존 델리게이트 해제를 따른다.

## 2026-11-13 · 전력 게이지 칸 수와 자동 갭

기준: develop / c35e48fa9 + 미커밋 변경.

승인 범위: InventoryWidget PowerUsageBar의 10전력 단위 표시, NumSteps 상한 100, 좁은 칸의 갭 축소. RefreshEquipmentPowerGauge가 MaxPower/PowerPerSegment를 ceil/clamp하여 NumSteps를 설정한다. TerStepSlider NativePaint에서 EffectiveGap=clamp((Width-MinSegmentWidth*N)/(N-1),0,SegmentGap)을 계산해 MID와 Slate 폴백 양쪽에 적용한다. N=1이면 갭 0. 공유 머티리얼 그래프는 변경하지 않는다. 기존 전력 FieldNotify 및 채움 보간을 재사용하며 새 Tick/로딩/객체 생성을 추가하지 않았다.

# 인벤토리 표시 데이터 연결 통일

## 2026-11-13 · 전력 게이지 채움 보간

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 전력 FieldNotify가 목표 비율을 갱신하고 기존 NativeTick이 이동하는 동안 표시 비율을 전달한다. StepSlider에 선택적 표시 비율 API를 추가했다. 원래 단계 값과 이벤트 경로를 사용하며 전력 게이지만 표시 비율을 지정한다. 모델 해제 시 이동을 취소한다. 상태 갱신 도중 재요청은 현재 표시 비율에서 시작한다.

## 2026-11-13 · 일렉트로닉 게이지 교체

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 폐기된 `ProgressBar.Percent` 바인딩 하나를 제거했다. 숫자 두 개의 기존 단방향 View Binding과 ViewModel 주입을 유지한다. `SetEquipmentViewModel`이 UsedPower와 MaxPower FieldNotify를 구독하고 비율을 StepSlider에 알림 없이 전달한다. 모델 교체·위젯 종료 시 구독을 해제한다.

## 2026-11-13 · 공용 KeyHint 방향 유형

- 후속 수정. `UTerKeyHintWidget::ResolveClickDirection`의 지역 변수 `Cursor`가 상속된 `UWidget::Cursor`를 가려 C4458이 발생했다. 좌표 참조 세 곳을 `CursorScreenPosition`으로 통일했다.

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 승인 범위는 공용 KeyHint 방향 옵션과 인벤토리 푸터의 구조 교체다. 퍼즈 메뉴에서도 같은 클래스를 배치해 재사용할 수 있다.

- `WBP_KeyHint`는 기존 Button → Border → Horizontal Box → KeyIcon·KeyLabel 구조다. `ETerUIKeyHint`의 끝에 방향 7종을 추가했다. 방향 클릭은 `ResolveClickDirection`에서 단일 방향 또는 `KeyIcon` 안의 클릭 위치를 읽어 `OnDirectionClicked(EUINavigation)`으로 전달한다.
- `Config/DefaultGame.ini`의 `/Script/TerGame.TerKeyHintWidget`에 키보드와 Xbox·PlayStation·Nintendo의 소프트 텍스처 참조를 지정한다. 기존 UI 번들 선행 로드에 포함되며 아직 준비되지 않은 방향 아이콘은 현재 장치와 Hint를 비동기 완료 시 다시 확인한다. 위젯 제거 시 로드 핸들을 취소한다.
- 인벤토리의 `InventoryItemDirectionKeyHint`와 `InventorySocketDirectionKeyHint`는 직접 BindWidget으로 연결한다. 기존 탐색 함수에 방향을 전달하며, 장치 변경은 각 KeyHint가 처리한다. 기존 MVVM 바인딩은 그대로다.
- 인벤토리 BP 컴파일 및 저장을 확인했다. 제거된 래퍼의 Asset Registry 참조가 비어 있음을 확인하고 `Saved/Backups/InventoryDirectionHints-SingleButton-20261113`에 옮겼다. 작업 전 인벤토리 WBP도 같은 폴더에 보관했다. 새 C++ 빌드 이후에만 새 enum 선택과 클릭 검증이 가능하다.

## 2026-11-13 · WBP_InventoryWidget 이름 변경 반영

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 승인 범위는 사용자 편집 레이아웃의 변수 매핑과 이름 정리다.

- `UTerInventoryPlayerWidget`의 BindWidgetOptional과 사용처를 `InventoryList`, `ModuleSocketLayout`, `BurstModulePreviewList`, `EquippedModuleInfo`, `SelectedModuleInfo`로 맞췄다. 기존 Esc 포커스 검사의 이름 조회도 갱신했다.
- 삭제된 이전·다음 UButton 대신 두 KeyHint의 OnClicked에 기존 모듈 이동 함수를 등록하고 해제한다. 기존 KeyHint의 위임 방식과 버튼 구조를 재사용한다.
- WBP에서 10개 이름과 Designer 표시 라벨을 정리했다. 두 BP 그래프 및 애니메이션의 대상 참조를 사전에 확인했다. 두 기존 그래프의 해당 이름 참조는 없고 네 애니메이션의 대상은 모두 존재한다.
- 기존 MVVM 컨텍스트와 바인딩 ID, 방향, 변환 입력을 보존했다. 여섯 목적지의 이름과 전력 변환 객체 세 개의 DestinationPath를 일치시켰다. 전력 수치 및 ProgressBar의 Is Variable을 켰다.
- 최초 컴파일이 UObject 이름 변경 후 새 위젯 GUID를 생성했다. 표시 라벨 동기화 후 다시 컴파일해 오류·경고 0을 확인하고 대상 WBP만 저장했다.
- 백업은 `Saved/Backups/InventoryWidgetMapping-20261113`에 있다. 디스크 백업은 작업 전 저장본이고, MVVM JSON은 작업 당시 메모리 기준이다. 새 반복 작업이나 추가 로딩 경로는 없다.

이하 내용은 기존 MVVM 개편 기록이다.

기존 문제: 목록만 MVVM View Binding, 장착/선택 정보는 PlayerWidget FieldNotify 수동 구독 후 SetModuleInfo,
목록 이름은 BP가 ItemInstance/Definition을 직접 읽는 혼합 구조였다.

EquipmentViewModel은 기존 라우터 수신을 유지한다. EntryCache는 전체 인벤 ItemInstance의
TerItemEntryViewModel을 보유하며 EquipmentEntries는 장착 가능한 항목만 보유한다.
GetInventoryListItems는 원본 Instance 대신 안정된 캐시의 항목 VM을 반환한다.
장착 입력 함수는 이미 VM과 Instance 모두 허용하므로 게임플레이 요청은 유지한다.
새 Getter 두 개는 이름/설명/성능/가시성을 가진 FTerInventoryModulePresentation을 반환한다.
유효 상태 변경/장착 갱신/재고 갱신 후 FieldNotify를 발행한다.
부모 PlayerWidget의 수동 FieldNotify 구독, 직접 텍스트 전달 및 패널 표시 갱신을 제거한다.
부모는 입력을 위한 동일 EquipmentViewModel 참조만 보관한다.

정보 위젯의 ApplyModulePresentation은 BP View Binding 목적지이며 연출용 SetModuleInfo를 호출한다.
이 호출은 데이터 조회가 아니라 화면 표시 책임이다. 동일 데이터는 기존 SetModuleInfo 방어로 재생하지 않는다.
스캔 인포의 내부 글자별 복호화는 기존 C++ 구현을 유지하고 별도 바인딩과 중복 제어하지 않는다.
목록 항목은 NativeOnListItemObjectSet에서 Manual VM만 주입한다.
해제 시 소스를 비우며, DisplayName 바인딩 목적지가 기존 공통 복호화를 호출한다.
BP의 이전 데이터 조회/SetText/복호화 호출 노드만 제거한다. 기존 Construct 색상 노드는 유지한다.

연결은 BP 에셋에 보관하며 C++에서 MVVM 바인딩을 생성하지 않는다.
BP authoring과 compile 호출은 분리한다. 백업은 Saved/InventoryViewBindings_Backup.

## 정보 형식 정리

사용자 확인: 뷰모델만 수정. MakeModulePresentation에서 Info_PowerCost.Value를 이름의 W 표기로 이동하고,
Info_SlotType/Info_PowerCost 및 바로 앞 Info_Section만 본문에서 제외한다.
문자열/현지화된 제목으로 필터링하지 않는다. 태그로 행을 식별한다.
세트 효과는 연속된 상위 제목·단계 제목을 사용하므로 일반적인 빈 섹션 제거로 처리하면 안 된다.
원본 InfoRows/InfoText/Description/DisplayName과 BP 트리는 수정하지 않는다.
Description과 원본 DisplayName이 같을 때만 패널 Description을 비운다.
전력이 없는 아이템/빈 슬롯은 W 표기를 추가하지 않는다.

## 2단계 클릭 입력 및 빈 설명 행

HandleInventoryItemClicked는 FindInventoryCandidate로 현재 선택 모드/부위/실제 후보를 검증한다.
EquipmentViewModel.SelectedInventoryItem이 같은 후보면 기존 명시적 Equip API를 실행하고,
다른 후보면 SelectInventoryItem으로 정보만 갱신한다. 공통 후보 검사로 잘못된 모드/아이템 요청은 거부한다.
명시적 BP EquipSelectedInventoryItem은 장착 버튼 API로 그대로 유지한다.
게임플레이 입력은 그대로 라우터 기반 장착 결과를 받으며 색상의 bEquipped 바인딩도 유지한다.

ModuleInfoWidget.SetModuleInfo는 텍스트 설정 후 설명 유무만 BP 이벤트로 알린다.
빈 설명 TextBlock의 한 줄 공간은 BP가 Visibility=Collapsed로 접는다.
C++에서 레이아웃 컨테이너나 높이/패딩을 변경하지 않는다.

## 모듈 상태 / 가로 인디케이터

ItemEntryViewModel.Refresh에서 EquipmentEffects.SetDefinition 참조 유무를 bHasSetBonus에 FieldNotify로 반영한다.
EquipmentViewModel.MakeModulePresentation은 bEquipped와 bHasSetBonus를 현지화 가능한 상태 문구로 변환한다.
기존 두 정보 바인딩이 상태 문자열도 전달한다. ModuleInfoWidget은 MarkerNameText_3/4에 원문을 설정한다.
상태만 바뀌어 본문 텍스트가 같을 때도 복호화가 재생되도록 상태 변경을 별도로 판정한다.
같은 상태/본문 재통지는 재생을 다시 시작하지 않는다.

소켓 인디케이터는 BP 정렬점 2개로 위치를 결정한다. 크기/컨테이너/회전은 C++에서 덮어쓰지 않는다.
선택 타겟이 바뀔 때만 모듈/표시 위젯의 네 모서리를 부모 공간으로 투영해 시각 bounds를 구하고,
bounds의 BP 정렬점끼리 맞춘 뒤 기존 Offset/보간/최초 블링크를 적용한다.
기본 클래스 정렬점은 예전 좌측 중앙을 유지하고 Refac BP만 가로 하단 정렬로 설정한다.


## 모듈 정보 줄바꿈

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

범위는 모듈 정보의 줄바꿈이다. `/Game/Ter/UI/FrontEnd/Inventory/WBP_ModuleInfo`의 `Discription`과 세 효과 제목에 Auto Wrap Text를 설정했다. `WBP_ModuleInfoLineEntry.EffectText`는 Auto Wrap Text를 유지하고 Horizontal Box Slot의 Size와 Horizontal Alignment를 Fill로 설정했다. 일반·특수·고유 효과가 같은 행 위젯을 사용한다.

## 모듈 이름 가로 스크롤

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

`WBP_ModuleEntry.CommonTextBlock_32`의 `ScrollStyle`에 `/Game/Ter/UI/Style/Fonts/Inventory/CTSS_ModuleName`을 연결했다. 기존 수평 방향, 스크롤 활성화와 이름 슬롯 Fill을 사용한다. Cross-asset View Binding 수정은 없다.
