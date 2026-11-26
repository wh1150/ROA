# UI 하드코딩·반복 실행 정리
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신: 2026-11-18 KST. 기존 사용자 변경을 포함한 미커밋 상태.

## 완료한 변경
- 인벤토리 아웃라인의 색·두께 MID setter는 최초/값 변경 시에만 수행한다.
- 옵션 포커스 목록 검색은 Slate 포커스 변경 이후 다음 프레임에 한 번 수행한다. 스틱 스크롤은 연속 갱신을 유지한다.
- MenuTab은 형제 탭 전체 순회를 제거하고 자신의 포커스/호버 이벤트로만 갱신한다.
- 공통 스킨은 포커스·호버·클릭 상태 이벤트 및 enabled 변경 시 강조 상태를 갱신한다. 크기/DPI 확인용 Tick은 유지한다.
- 스킬 노드 색상 보간은 상시 NativeTick 대신 보간 중에만 core ticker를 등록하며 완료/파괴 시 제거한다.
- 스킬 트리 Bounds는 기존 Paint의 노드 순회에서 수집한다. Tick의 시점 계산은 저장한 영역을 사용하고, 재구축/첫 Paint 전에는 직접 계산한다.
- 기본 게이지/연결선/로딩 머티리얼과 메인 메뉴 맵 경로를 설정으로 이동했다. 기존 BP 명시 할당은 유지된다.
- 입력 설정의 LoadSynchronous를 비동기 요청으로 바꾸고 종료 시 취소한다.
- 키힌트의 아이콘 파일명/폴더 조합을 키별 soft reference 데이터로 옮겼다. 기존 키 그림은 모두 현재 파일로 연결했다.
- 옵션 팝업의 SizeBox/버튼/스킨 생성은 WBP_SettingsPopupEntry로 이동했다. 카테고리별 탐색 순서도 설정 데이터로 변경했다.
- 스킬 최초 선택을 지정하는 InitialSelection 속성을 추가했다. 미지정 시 기존 Available/첫 노드 규칙 유지.

## 설정 위치
1. Project Settings에서 `Ter UI Style` 검색: DefaultGaugeMaterial, DefaultTargetLeaderMaterial, DefaultLoadingIndicatorMaterial, MainMenuMap, OptionPopupEntryClass. Config/DefaultGame.ini에 기존 경로와 새 WBP 연결을 반영했다.
2. Project Settings에서 `Ter Key Icons` 검색: KeyIcons의 KeyName과 Keyboard/Xbox/PlayStation/Nintendo soft reference, KeyboardHintKeys/GamepadHintKeys. 전역 공용 설정이다. 방향 조합 아이콘의 기존 DirectionIcons 설정은 유지한다.
3. WBP_Options(`/Game/Ter/UI/FrontEnd/PauseMenu/WBP_Options`, 부모 TerSettingsWidget)의 Class Defaults > Ter | Settings | Navigation > FocusPages: 페이지별 컨트롤/옵션 행 이름과 탐색 순서, 키 설정 버튼 포함 여부. 기본 목록은 Config/DefaultGame.ini에 이관했다.
4. `/Game/Ter/UI/FrontEnd/PauseMenu/Options/WBP_SettingsPopupEntry`, 부모 UserWidget: EntryRoot > EntryBounds(높이56, 상하패딩4) > OptionButton(TerSettingsPopupOption) > OptionSkin(WBP_Button_Base). 외형/높이/패딩은 여기서 편집한다. OptionButton/OptionSkin 이름과 타입은 C++ 연결 계약이다.
5. `/Game/Ter/UI/FrontEnd/Skill/WBP_SkillTree`, 부모 TerSkillTreeWidget > Skill UI | Selection > InitialSelection: 트리 안에 있는 스킬 Definition을 지정한다. 별도 추가 로드를 하지 않고 노드가 보유한 에셋과 비교한다.

새 ViewModel은 만들지 않았고 기존 MVVM 데이터 연결은 변경하지 않았다. 팝업은 기존 선택 모델/OnPicked 이벤트를 사용하며 WBP에는 레이아웃과 공통 스킨을 둔다. 새 WBP와 설정 연결은 도구로 반영했다. 사용자에게 남긴 에디터 연결 작업은 없다.

## 검증과 사용자 확인
새 WBP의 BP 컴파일 오류 0, 저장 후 구조·높이·패딩·스킨 참조 재조회, 아이콘 파일 경로 존재, 대상 소스 diff 정적 검토를 수행했다. C++ 빌드/UHT, PIE, Insights 성능 측정은 미실행이다. 새 속성은 C++ 빌드 후 에디터를 재실행해야 표시된다.

사용자 확인 순서:
1. 에디터를 닫고 TerGameEditor 빌드 후 다시 연다.
2. 메인 메뉴/옵션에서 키보드·패드·마우스로 포커스를 옮기고 호버 연출, disabled 상태, 메뉴 재진입을 확인한다.
3. 옵션 각 탭과 키 설정 페이지에서 상하/좌우 탐색, 언어·해상도 등 선택 팝업의 라벨/강조/선택/뒤로가기를 확인한다.
4. 인벤토리 색상·전력 게이지 프리뷰와 타겟 연결선, 화면을 반복해서 열고 닫는 동작을 확인한다.
5. 키보드/패드 장치 전환과 리맵 후 키힌트 그림을 확인한다.
6. 스킬 Idle/Focus·줌·드래그·해상도 변경·노드 상태 보간, InitialSelection 지정/미지정을 확인한다.
7. 별도 실행의 로딩 화면 표시와 오류 화면의 메인 메뉴 이동을 확인한다. 패키징 전 UI Experience/Feature 데이터의 Client 에셋 번들을 새 설정으로 재저장해 프리로드/쿠킹 참조를 갱신한다. 미리 로드되지 않은 게이지/연결선/팝업/로딩표시는 개별 비동기 로드도 지원한다.

계속 움직이는 월드 투영·게이지 보간·글리터와 이미 종료되는 물약/선택 효과 타이머는 유지했다. 실제 비용을 측정하지 않았으므로 성능 향상 수치를 제시하지 않는다.

## 2026-11-18 로딩 화면 컴파일 오류 수정
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 변경 포함. 사용자가 C2065 MenuMap 오류를 보고했다. MenuMap 선언과 미설정 검사가 RefreshReason에 잘못 들어간 것을 확인하고 ReturnToMainMenu의 입력 상태 변경 앞쪽으로 이동했다. 로딩 실패 화면의 포커스 처리는 맵 설정과 무관하게 실행된다. 대상 diff --check와 변수 범위 정적 확인 완료. 재빌드/PIE 미실행. 사용자는 재빌드 후 로딩 실패 화면에서 메인 메뉴 복귀를 확인한다.


## 2026-11-19 KeyHint MakePath 빌드 오류 수정 (최신)
기준 develop / 1affd3a2ef121daa6f4e317d1cbfb037bb2bc536. 시작 clean, 수정은 미커밋.
사용자 빌드의 C3861 MakePath 5곳은 아이콘 설정 테이블 이관 후 남은 구형 경로 생성 프리로드 코드였다. 구형 반복문을 제거하고 기존 KeyIcons soft reference 순회를 사용한다. 기존 프리로드 목록과 대조해 빠져 있던 Mouse2D/좌우스틱3행(텍스처7개)을 DefaultGame.ini의 TerKeyIconSettings.KeyIcons에 추가해 참조를 유지했다.
추가 WBP/IA/IMC 설정 변경은 없으며 개발자 설정 Ter Key Icons에서도 같은 표를 확인할 수 있다. 수정 후 빌드/PIE 미실행. 재빌드 후 키보드/패드 힌트, 마우스 이동/좌우스틱 아이콘을 확인한다. 별도 ArmorGaugeTest C4457 경고는 이번 실패 원인이 아니며 수정하지 않았다.


## 2026-11-19 ResolveActionIcon C4702 수정 (최신)
기준 develop / 1affd3a2ef121daa6f4e317d1cbfb037bb2bc536. 앞선 MakePath 수정 포함 미커밋.
구형 하드코딩 경로 return 다음에 설정 조회 return이 남아 접근 불가 코드 오류가 발생했다. ResolveActionIcon의 구형 경로 생성 분기를 제거하고 KeyIconSettings의 실제 키/장치별 아이콘 조회만 사용하도록 통일했다. 앞선 프리로드 설정 이관과 같은 표를 사용하며 WBP 재연결은 필요 없다.
수정 후 빌드/PIE 미실행. 재빌드 후 일반 키힌트와 InputAction/PlayerMappingName 기반 힌트의 키보드·패드 아이콘 표시를 확인한다. 이전 UI 입력 검토의 아이콘 설정 우회 항목은 이 변경으로 해소되며 리맵 등록/미할당 표시 항목은 별개다.
