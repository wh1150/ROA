# UI 하드코딩·반복 실행 정적 점검
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST. 사용자 미커밋 변경 포함.
소스 수정·빌드·PIE·Insights 측정 없음. 아래 우선순위는 정적 개선 후보이며 측정된 병목이 아니다.

## 조사 범위
Source/TerGame/UI, Source/TerGame/Private/UI, Plugins/TerUI/Source를 검색하고 아래 함수 및 호출 경로를 직접 읽었다. Player/Input/TerUIInput.cpp도 확인했다. 모든 Tick의 하위 호출을 전수 검증한 것은 아니다. WBP 이벤트 그래프, 머티리얼 HLSL, Niagara, 다른 플러그인은 이번 조사에서 제외했다. Tests 폴더의 고정 경로는 제품 문제 목록에서 제외했다.

## 우선 개선 후보
|우선|위치|조건/확인된 작업|영향과 최소 개선|검증|
|---|---|---|---|---|
|높음|Source/TerGame/Private/UI/FrontEnd/TerInventoryPlayerOutline.cpp:109, TerInventoryPlayerWidget.cpp:109|인벤토리 아웃라인 표시 중 매 Tick UpdateBodyOutline이 OutlineColor/OutlineThickness를 무조건 MID에 전달|동일 값 setter 반복. 초기화/설정 변경 시에만 전달하거나 마지막 적용값 비교. setter가 GPU 업로드/컴파일을 매번 일으킨다는 의미는 아님|화면 재진입, BP 값 변경, Pawn 교체 시 복구 확인|
|높음|Source/TerGame/Private/UI/FrontEnd/TerMainMenuWidget.cpp:1068,1524,978|옵션이 바인딩된 동안 매 Tick TrackFocus. 탭/항목/팝업 순회 전 GetFocusWidgetsForTab이 TArray 생성 또는 복사|포커스가 그대로여도 목록 구성/검색. 포커스 변경 이벤트로 갱신하고 페이지 변경 때 목록 준비. 스틱 연속 스크롤은 연속 갱신 유지|키보드/패드/마우스 전환, 팝업/키 재설정/복귀 확인|
|중간|Source/TerGame/UI/Skill/TerSkillTreeWidget.cpp:468,731|정지 시점 보정과 이동 보간에서 ComputeViewTarget 호출. 함수가 Entries 전체의 geometry를 순회해 Bounds 재계산|노드 수에 비례하는 작업이 정지 화면에도 남음. 노드/표시/레이아웃/DPI 변화 시 Bounds를 dirty 처리하고 재계산. 지난 Paint 좌표 동기화 정책 보존 필요|확대/축소/팬, Idle-Focus, 노드 표시 변경, 해상도 변경 확인|
|중간|Plugins/TerUI/Source/TerUI/Private/UI/Style/TerUISkinWidget.cpp:101 및 TerUIPanelFrame.cpp:148|스킨마다 크기/포커스 확인, 패널마다 프레임 연속성/크기/인트로 대기 확인|각 호출은 작아도 다수 행에서 누적 후보. 이벤트로 포커스 처리, 크기 변경 감지는 유지하거나 별도 layout 갱신 지점 검토. 실제 동시 위젯 수와 Slate 비용 측정 후 결정|DPI, 레이아웃 변경, 숨김 후 재표시 인트로 보존|
|낮음|Source/TerGame/UI/Skill/TerSkillNodeWidget.cpp:316|노드마다 NativeTick, bBlending=false면 즉시 반환|블렌드 밖에도 dispatch는 존재. 노드 수가 많을 때 활성 애니메이션만 갱신하는 방식 검토. 현재 색상 보간 자체는 필요|대량 노드 화면에서 Slate/CPU 측정|

## 하드코딩/구조 결합
- TerMainMenuWidget.cpp:1124~1129: 옵션 팝업의 Option/SizeBox를 C++에서 생성하며 높이 56, 패딩 4 고정. 재사용 WBP 옵션 엔트리로 외형/레이아웃 이동하고 C++은 데이터·이벤트 전달. 팝업 열 때 실행하며 매 Tick 생성은 아니다.
- TerMainMenuWidget.cpp:978: Language/Camera/Screen/Audio/Controls 이름별 포커스 목록이 C++ 고정. WBP 구조 변경마다 목록 누락 위험. 페이지별 등록된 컨트롤 목록을 주입하는 최소 방식 검토.
- TerKeyHintWidget.cpp:24,462: 아이콘 폴더 경로/파일명 조합 고정. 위치·명명 변경에 취약. 아이콘 세트 DataAsset 또는 BP 할당 soft reference 표로 이동. 현재 EKeys 비교 대부분은 아이콘 선택이며 입력 하드코딩과 다름.
- TerStepSlider.cpp:20: Gauge 머티리얼 ConstructorHelpers 고정 경로. TerTargetInfoWidget.cpp:50: Leader 머티리얼 동일. CDO 초기화 시 하드 의존/로드 후보이며 매 프레임 디스크 로드는 아님. BP/스타일 데이터에서 참조 주입 검토. soft pointer로 바꿀 경우 사전 비동기 로드·취소·해제 설계 포함.
- TerLoadingScreenWidget.cpp:27: 기본 로딩 머티리얼 soft 경로 고정. :213: 메인 메뉴 OpenLevel 경로 고정. UI 설정/Experience에서 목적지와 머티리얼 참조를 제공하는 방식 검토.
- Player/Input/TerUIInput.cpp:194: GameInstance 초기화에서 PlayerInputConfig.LoadSynchronous. 매 프레임은 아니지만 첫 UI 준비 시 동기 로드 후보. 기존 Client 번들 사전 로드와 초기화 순서 대조 후 변경.
- TerSkillTreeWidget.cpp:429: 최초 Available 노드, 없으면 첫 노드 선택 규칙 고정. 기본 스킬을 지정하려면 편집 속성/데이터 기반 초기 선택 정책 필요.
- IA/IMC 외 직접 입력: 대화창 임의 키 진행, 옵션/소켓 마우스 클릭, 슬라이더 드래그, 스킬 트리 휠/드래그. 임의 키 캡처/포인터 제스처는 목적상 직접 이벤트가 자연스러울 수 있다. 상세는 Features/UI/MenuFocusInput/02_AI_Spec.ko.md 참조.

## 이미 제한되어 있거나 연속 갱신이 필요한 부분
- TerPotionWidget.cpp:56: 60Hz 점멸 타이머는 EntryBlinks가 비면 ClearTimer, Destruct에서도 정리한다. 상시 타이머로 분류하지 않음.
- TerInventoryItemEntryWidget.cpp:404: 글리터는 활성 중 왕복 점멸, 비활성 fade 완료 시 ticker 종료. 사용자 연출 의도상 연속 갱신. 다수 동시 활성일 때만 shader 시간 기반 방식 검토하며 pause/커브 semantics 보존 필요.
- TerMenuTabWidget.cpp:52: 선택 효과 ticker는 연출 중만 등록, 완료 시 종료. 우선 개선 대상 아님.
- TerSkillScreenWidget.cpp:426: 배경 좌표 계산은 매 프레임이지만 MID setter는 이전 shift/zoom/center와 다를 때만 호출.
- TerSkillScreenWidget.cpp:495: 설명창 위치는 geometry로 계산하지만 위치 차이를 검사한 후 render translation 갱신. 무조건 레이아웃 재생성은 아님.
- TerInventoryModuleLinkWidget.cpp:243: 월드 대상 투영은 필요 조건 뒤에 수행하고 변화 시에만 Paint invalidate. 카메라가 움직일 수 있어 무조건 이벤트화하면 추적 정확도가 떨어질 수 있음.
- PlayerState 게이지는 보간 값이 바뀔 때만 MID를 갱신한다. 연속 HUD 모션/월드 투영/아웃라인 추적은 화면 특성에 따라 Tick이 필요하므로 존재만으로 과사용 판단하지 않음.

## 권장 진행 순서
1. 인벤 아웃라인 동일 값 setter 제거, 옵션 포커스 목록/검색 이벤트화.
2. 옵션 팝업 WBP화, 키힌트 아이콘 데이터화, 고정 머티리얼/레벨 경로 설정화.
3. 스킬 Bounds 캐시 및 다수 스킨 idle Tick 비용을 대표 화면 Insights로 측정하고 필요 항목만 수정.
성능 개선 수치, 실제 hitch 또는 병목 여부는 측정하지 않았다. 수정 시 사용자 WBP 참조·MVVM·애니메이션·일시정지 동작을 함께 검증해야 한다.
