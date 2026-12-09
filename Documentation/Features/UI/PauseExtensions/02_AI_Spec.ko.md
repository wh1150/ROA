## 2026-11-15 01:17 KST · 메뉴 탭 상태 연출

기준 develop / 3af4e63d8 및 미커밋 변경. 승인 범위는 사용자 Common/WBP_MenuTab과 기존 옵션 탭 연결이다. Asset Registry에서 참조는 WBP_OptionsTabs 하나로 확인했다. UTerMenuTabWidget은 사용자 레이아웃의 TabButton, TabName, Background, LeftBracket, RightBracket을 바인딩하며 예전 TabSkin은 선택적 호환용이다. WBP Anim_Hover가 HoverAlpha를 정방향 및 역방향으로 구동한다. 애니메이션은 0.15초, 대괄호 이동 기본값은 한쪽 12, 최대 글리터 알파는 0.18이다. 글리터는 기존 브러시를 재사용하고 선택하면 Slate 단색 브러시를 적용한다. UTerSettingsWidget의 페이지 전환이 탭의 SetSelected를 호출하고 제목은 같은 Label을 읽는다. 새로운 Tick이나 로딩은 없으며 호버 델리게이트는 종료 시 제거한다. 옵션 행은 범위 밖이다. 사용자 배치 저장 직후 에셋 백업은 Saved/Backups/MenuTab-20261115/WBP_MenuTab_UserLayout.uasset이다.

## 2026-11-15 00:55 KST · 옵션 첫 진입과 포커스 연출

기준 develop / 3af4e63d8 및 미커밋 변경. 범위는 옵션 페이지의 첫 표시 및 공용 옵션 행 3종의 포커스와 선택 표현이다. 첫 진입 재현에서 Language 행이 Visible이고 RenderOpacity=0인 상태로 유지됐다. UTerSettingsWidget::SelectTab에서 옵션 페이지에 대해 PlayBoot를 예약하던 호출을 제거했다. 공용 패널 및 공용 스킨 코드는 유지했다.

옵션 전용 DA_OptionFocusStyle은 M_UI_OptionFocus를 사용한다. 행 WBP의 Anim_Highlight가 HoverProgress에 대응하는 HighlightAlpha와 그리드 벌어짐 BracketOffset을 구동한다. 머티리얼은 절대 로컬 크기 Size로 대괄호와 양옆 그리드를 그리고 Time과 GlitterOpacity로 배경 알파를 변조한다. 선택 배경과 대괄호는 같은 FocusColor를 사용한다. UTerSettingsOptionRow는 클릭과 키 입력을 기존 컨트롤에 전달하면서 선택 표현만 요청한다. UTerSettingsWidget이 마지막 선택을 약한 참조로 가지며 페이지 변경과 종료에서 해제한다. 기존 팔레트 반전으로 라벨과 컨트롤을 어둡게 표시한다. 색 파라미터는 MID당 한 번 적용하며 글리터 시간은 셰이더에서 처리한다. 새로운 Tick 및 UI 레이아웃 생성은 없다. 공용 탭 스킨은 이번 범위에서 변경하지 않았다.

## 2026-11-15 00:07 KST · 옵션 위젯 구조 분리

기준 develop / 3af4e63d8 및 미커밋 변경. 작업 범위는 사용자 옵션 위젯 트리와 해당 C++ 참조 및 기존 테스트다. /Game/Ter/UI/FrontEnd/PauseMenu/Options 에 7개 섹션 WBP와 3개 형태별 행 WBP를 배치했다. 섹션은 UserWidget을 부모로 하고 행은 UTerSettingsOptionRow가 부모다. 행은 기존 WBP_Option_Row_Container의 스타일 및 애니메이션을 복제해 Control과 선택적 ValueText를 가진다. 각 페이지에서 기존 설정 이름으로 행 인스턴스를 배치하고 LabelText에 원본 라벨을 옮겼다. 행 안의 실제 컨트롤은 Control이며, 설정 식별과 설명은 행 인스턴스명을 사용한다.

UTerSettingsWidget은 메뉴 초기화 시 카테고리와 페이지의 자식 참조를 해석한다. 이전 평면 WBP의 직접 BindWidget 연결도 호환 경로로 처리한다. 설정 데이터는 기존 UTerGameUserSettings 및 Enhanced Input 경로를 사용한다. 이 WBP에 기존 MVVM View가 없었으며, 이번 이동은 기존 네이티브 설정 연결을 재사용한다. 페이지 진입 애니메이션은 OptionsFrame에 새 페이지의 루트를 넘긴다. 새 런타임 레이아웃 생성·로딩·Tick은 없다. 자동화 테스트의 조회는 새 섹션 구조에 맞췄다. 이전 에셋은 Saved/Backups/OptionsLayout-20261114에 백업했다. 마이그레이션용 임시 TerEditor 코드는 최종 소스에서 제거했다.

## 2026-11-14 · 옵션 KeyHint 및 공통 탭

기준: develop / 3af4e63d8 + 사용자 이동/레이아웃 변경 및 미커밋 작업. 갱신: 2026-11-14 KST.

승인 범위: 사용자 재배치 PauseMenu/Common의 옵션 KeyHint와 공통 탭 구성. UTerMenuTabWidget은 WBP가 만든 TabButton(UButton)/TabSkin(UTerUIButtonSkin)을 참조하고 Label 및 선택 표시만 전달한다. 옵션 Tab* 바인딩 타입은 UButton에서 UTerMenuTabWidget으로 마이그레이션했으며 이름은 유지했다. 기존 Tabs 배열에는 각 내부 버튼을 넣어 포커스·키보드 래핑·활성 탭 스킨 및 제목 처리 경로를 재사용한다. 옵션 BP는 연결된 실행 노드 없이 기본 이벤트만 있음을 확인했다. 기존 외부 슬롯/카테고리 레이아웃은 보존했다.

하단 3개 UButton 바인딩/중복 스킨 래핑을 제거하고 ResetAllHint/ResetHint/BackHint.OnClicked에 기존 핸들러를 연결했다. 종료 시 해제한다. ConfirmDialog는 사용자 WBP가 이미 삭제한 ConfirmButton/CancelButton 필수 바인딩 때문에 PIE를 막고 있었다. ConfirmHint/CancelHint에 직접 연결하고 종료 시 해제한다. 취소 KeyHint 초기 포커스를 유지하고 해당 모달 인스턴스에만 focusable=true와 좌우 탐색을 적용한다. Enter/Space/패드 확인은 현재 포커스의 확인·취소를 실행한다. 공용 KeyHint 레이아웃/기본 focusable 값은 변경하지 않는다.

자산 편집은 에디터 Python으로 수행하고 사용자 미저장 상태를 백업한 뒤 저장했다. 기존 공용 Panel_Frame/프레임 마스크의 사용자 편집은 그대로 저장했으며 이 작업에서 그래프를 편집하지 않았다. 복제 탭 WBP의 기존 위젯 GUID 관련 ensure는 컴파일러 정리 후 재컴파일 오류0을 확인했다. 최종 재시작 후 세 WBP 컴파일 오류0 및 저장, PIE 실행을 확인했다. 새 Tick/레이아웃 생성/동기 로딩은 없다. FrontEnd 기존 테스트의 탭 타입과 사용자가 이동한 메뉴 경로를 갱신했다.

# 설계

2026-11-14 검증 근거: 최종 빌드와 재시작 후 세 WBP 컴파일 오류0·저장, PIE 7탭 클릭 이벤트→예상 페이지/제목, KeyHint Reset/ResetAll→모달→취소, 기본 취소 포커스, Back→닫힘→재진입 및 glyph 로드를 확인했다. verification.json은 함수/델리게이트 경로 스모크이며 물리 클릭/패드/UMG 전체 외관 검사가 아니다. 기존 AssetBindingsAndImmediateApply는 메뉴와 무관한 시작맵 기대값 불일치로 실패했으며 해당 부분은 보존했다.

목적: 컨트롤러의 락온/Pause 위젯 클래스·소유 참조 제거, 기존 Extension 공급 경로 통일.
락온의 중복 BeginPlay 생성/EndPlay 제거 경로를 삭제하며 기존 Extension 데이터는 보존한다.
Pause는 인벤토리와 동일한 요청 기반 Extension 등록으로 Menu 레이어에 생성한다.

TerUIManagerSubsystem이 플레이어/태그별 마지막 요청 화면을 약한 참조로 추적한다.
FindActiveExtensionWidgetForPlayer는 기본 활성 화면만 반환하며, Pause의 하위 메뉴 일시 비활성화는
bIncludeInactive=true로 조회한다. Pause CloseMenu/NativeDestruct에서 ForgetExtensionWidget을 호출한다.
약한 참조는 위젯/월드를 유지하지 않고 subsystem 종료 시 비우며 새 Push 시 무효 플레이어를 제거한다.
매 프레임 수집/정렬은 추가하지 않는다. 고정 태그 조회만 수행한다.

컨트롤러는 요청 시에만 Pause native 타입을 확인해 CloseMenu/OnClosed 계약을 사용한다.
특정 WBP 경로/클래스 속성·저장 인스턴스는 없다. OnClosed는 AddUniqueDynamic으로 중복 방지한다.
NativeOnDeactivated는 하위 화면 push에도 호출되므로 논리적 닫힘 처리로 쓰지 않는다.
기존 저장/로드, LeaveGame, 사망/리스폰의 ClosePauseMenu 호출은 유지한다.

마이그레이션 백업: Saved/Backups/PauseExtension. 무관한 카메라 왜곡/사용자 MI 수정은 보존한다.

## 공용 UI 뷰포트 배치

기준 develop / 479ccc1e6 · 2026-12-09 KST · 미커밋 변경 포함

UTerUIPolicy::CreateLayout이 로컬 플레이어 1명일 때 AddToViewport를 사용한다. 소유 로컬 플레이어와 CommonUI 스택 및 기존 제거 경로는 유지된다. 여러 로컬 플레이어로 루트를 생성할 때는 기존 per-player 레이어를 사용한다.
