# AI 인수인계
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST. 미커밋 사용자 변경 포함.

승인 범위: 사용자가 UI 감사 보고서의 후보에 대해 전부 작업하도록 요청했다. Source UI/Player Input, TerUI 공통 스타일, DefaultGame.ini, 새 옵션 팝업 WBP를 변경했다. 기존 사용자 에셋/시퀀스/다른 플러그인 변경은 보존한다.

주요 심볼:
- TerInventoryPlayerWidget: AppliedOutlineColor/Thickness와 bOutlineParametersApplied. EndBodyOutline에서 초기화.
- TerSettingsWidget: NativeOnFocusChanging -> bFocusRefreshPending -> NativeTick의 단일 TrackFocus. 이벤트는 Slate 포커스 적용 전이라 다음 프레임으로 미룬다. FocusPages는 Config TMap<FName,FTerSettingsFocusPage>; FindOptionWidget으로 nested page의 컨트롤을 찾고 옵션 행이면 GetControl로 해석한다. key bindings는 현재 장치에 생성된 버튼만 추가.
- TerSettingsWidget::OpenChoicePopup: UTerUIStyleSettings.OptionPopupEntryClass를 참조해 UserWidget 생성, OptionButton/OptionSkin 주입. 클래스 미로드면 async로 요청. CloseChoicePopup/Destruct에서 취소하고 PendingPopupOwner 해제. 성공 콜백은 현재 owner와 활성 화면 여부 확인.
- TerUISkinWidget: global Slate focus delegate는 Construct에서 AddUObject/Destruct에서 RemoveAll. 마우스·버튼 입력과 enabled 변화에 dirty 처리. Tick에는 geometry 크기 확인/dirty 적용만 남는다. 버튼의 경우 스킨은 HitTestInvisible이므로 외부 UButton hover/press/release 델리게이트도 등록/해제한다.
- TerSkillNodeWidget: TickColorBlend만 활성 ticker. ApplyColors 재호출은 현재 색에서 재시작, 보간 완료와 Destruct는 핸들 정리. WBP 애니메이션 TickFrequency를 Never로 만들지 않았다.
- TerSkillTreeWidget: PaintedNodeBounds/ bHasPaintedNodeBounds. NativePaint의 기존 geometry 수집 루프에서 계산. ComputeViewTarget은 Bounds를 복사해 시점만 계산. 레이아웃 재구축 시 캐시 무효화. 최초 선택은 optional InitialSelection soft reference와 이미 로드된 Definition 비교 후 기존 규칙 fallback.
- TerUIInputSubsystem: PlayerInputConfig async RequestAsyncLoad/CreateUObject, 완료 후 강한 UPROPERTY로 보유. Deinitialize 취소/해제. UI 키는 기존 IA/IMC 조회, 로드 전 임의의 새 하드코딩 키를 추가하지 않았다.
- TerUIStyleSettings: default 머티리얼/메뉴 맵/팝업 클래스 soft refs. GetPreloadPaths에 머티리얼/팝업 포함. MainMenuMap은 이동 시 OpenLevelBySoftObjectPtr로 처리하고 프리로드하지 않는다.
- TerStepSlider/TargetInfo: 기본 머티리얼이 사전 로드되지 않은 경우 개별 async fallback. 기존 GaugeMaterial/LeaderMaterial 속성 타입·이름 유지. 콜백은 현재 값이 없을 때만 적용, Destruct에서 취소. Gauge는 미로드 시 전달된 preview 색을 보관하고 MID 생성 후 복원.
- TerKeyIconSettings(기존 TerKeyHintWidget.h 안의 UDeveloperSettings): KeyIcons soft textures, KeyboardHintKeys/GamepadHintKeys. 기존 고정 아이콘 로직을 DefaultGame.ini로 이관. DirectionIcons의 공개 타입/저장값은 유지. RequestIcon은 논리 힌트도 미로드 시 비동기 요청하며 완료 시 현재 힌트를 다시 조회한다.

에셋: /Game/Ter/UI/FrontEnd/PauseMenu/Options/WBP_SettingsPopupEntry. UserWidget 부모. 기존 공통 버튼 스킨과 OptionRow 스타일 참조. 제작 중 생긴 빈 WBP_OptionPopupEntry는 참조 없음 확인 후 삭제했다. 원본 WBP_OptionsPlaceholder는 복제 원본으로만 읽고 변경하지 않았다.

검증: 새 WBP BP compile success(error_count=0), 저장/구조 재조회, 모든 이관 아이콘/기본 머티리얼 경로 디스크 존재 확인. C++ 빌드/UHT와 런타임은 미실행. UPROPERTY 신규 설정은 아직 실행 중 에디터 리플렉션에 반영되지 않았으므로 source/config 검토와 에셋 제작 결과를 구분한다. Client 번들 메타데이터는 빌드 후 관련 Experience/Feature 에셋 재저장 필요. 개별 비동기 로드를 추가해 오래된 프리로드 목록에서 UI가 사라지는 상황을 방지했다.

정적 개선으로 확정 가능한 것은 호출/검색 감소이며 CPU/GPU ms는 측정하지 않았다. 클래스의 geometry Tick 자체는 유지했다. 화면 이동/월드 투영/시간 연출을 이벤트 하나로 대체하지 않는다.

## 2026-11-18 로딩 화면 컴파일 오류 수정
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 변경 포함. 사용자가 C2065 MenuMap 오류를 보고했다. MenuMap 선언과 미설정 검사가 RefreshReason에 잘못 들어간 것을 확인하고 ReturnToMainMenu의 입력 상태 변경 앞쪽으로 이동했다. 로딩 실패 화면의 포커스 처리는 맵 설정과 무관하게 실행된다. 대상 diff --check와 변수 범위 정적 확인 완료. 재빌드/PIE 미실행. 사용자는 재빌드 후 로딩 실패 화면에서 메인 메뉴 복귀를 확인한다.


## 2026-11-19 KeyHint MakePath 빌드 오류 수정 (최신)
기준 develop / 1affd3a2ef121daa6f4e317d1cbfb037bb2bc536. 시작 clean, 수정은 미커밋.
TerUIKeyIcons::GetPreloadPaths에 없는 MakePath 호출5개가 남았다. hardcoded 문자/숫자/마우스/스틱 경로 생성 블록을 삭제하고 이미 존재하는 UTerKeyIconSettings.KeyIcons 순회 + 논리Hint/DirectionIcons 프리로드 경로를 유지. 기존이 요구하던 텍스처 집합을 Config와 정적 비교하여 Mouse2D, Gamepad_Left2D, Gamepad_Right2D 행만 추가, 기존 실제 에셋7경로 존재 확인. MakePath를 재도입하지 않았다. 런타임 아이콘 resolver/IAIMC/rebind 동작은 이 수정에서 변경하지 않음.
검증: MakePath 잔여 호출 없음, 기존 추가프리로드 텍스처 집합 누락0, 새 soft path7개 디스크 존재, diff whitespace 통과. C++/UHT/쿠킹/PIE 미실행. 기존 review의 UI입력 불일치는 별도 미해결 범위다.


## 2026-11-19 ResolveActionIcon C4702 수정 (최신)
기준 develop / 1affd3a2ef121daa6f4e317d1cbfb037bb2bc536. 앞선 MakePath 수정 포함 미커밋.
UTerKeyHintWidget::ResolveActionIcon에서 문자열 경로 생성 return 뒤 FindKeyIcon return이 unreachable이었다. 전체 구형 키별 if/경로 조립을 삭제하고 기존 FindKeyIcon(Key.GetFName(), device, GamepadName)만 남겼다. FindKeyIcon은 같은 cpp의 이름 있는 namespace 함수로 KeyIcons 표와 PS/Nintendo/Xbox fallback을 사용. 새 sync load/호출경로/객체 생성 없음. 이전 MakePath 수정의 Mouse2D/Left2D/Right2D 등록 및 KeyIcons 프리로드와 일치한다.
정적 검토: 함수에 단일return/구형경로문자열 제거, 기존 설정 참조/프리로드표 존재. 수정 후 compile/PIE는 미실행. IA/IMC 판정과 PlayerMappingName의 미할당 fallback은 이번 수정 범위 밖.
