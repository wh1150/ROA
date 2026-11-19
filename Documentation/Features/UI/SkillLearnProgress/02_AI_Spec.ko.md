# AI 인수인계: 스킬 홀드 연결선
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-18 KST. 기존 사용자 미커밋 변경 포함.

## 범위
사용자 승인: 스킬 습득/개방 선을 시작 아이콘 색으로, 습득 홀드 중 선 진행, 취소 시 선/KeyHint 복귀 및 BP 커브. 수정은 TerSkillDetailWidget/ScreenWidget/TreeWidget 각 h/cpp 6개. 기존 작업 트리의 다른 변경은 유지. BP 에셋은 읽기 확인만 했다.

## 흐름/심볼
Detail::BeginHold는 기존 ViewModel HoldProgress에서 시간 재개, EndHold는 bReturningHold/HoldReturnStart/Elapsed 시작. 반복 EndHold는 타임라인 재시작 안 함. NativeTick에서 현재 진행 또는 복귀값을 SetHoldProgress로 공급. 복귀 완료는 정확0이며 ActiveHoldReturnCurve 참조를 해제. ResetHold는 대상/화면 전환 즉시 초기화.
SetHoldProgress -> 기존 ViewModel FieldNotify 및 LearnHint->SetProgress -> 새 OnHoldProgressChanged(Node,Progress) -> Screen::HandleHoldProgressChanged -> Tree::SetLearnHoldProgress.
Tree::HoldPreviewIndex/Progress는 실제 습득 태그를 바꾸지 않는 시각 상태. 같은 대상은 인덱스 재사용. 대상 변경 시만 Entries 검색. RebuildTree/비애니메이션 RefreshSkillStates에서 초기화. NativePaint 최종 선 오버레이에서 TrimPolyline으로 진행 길이만 그림. 별도 타이머/Tick/MID 없음.
Tree::GetLineSourceColor는 ParentIndex Widget GetCategoryColor를 이용하고 상태 LineColor의 alpha를 유지. learned 기본선과 LineAnims overlay에 사용. 미습득 기본/경로 스타일 유지. LineHeadTint는 기존값(라이브 WBP white) 유지.
RefreshSkillStates(true)에서 완료된 HoldPreviewIndex가 Learned로 바뀌면 LearnFillDuration 대신0으로 들어오는 선을 완성 처리. 기존 도착/노드애니메이션/OnLineReachedNode 경로를 유지하고 자식 Delay는 기존 부모Duration+LearnBranchDelay 이용. 홀드 성공 이전에 노드 상태나 게임플레이 태그는 변경하지 않음. Screen 실패 경로도 EndHold 호출해 반환.
Screen HandleBack/CloseScreen/NativeOnDeactivated는 ResetHold. Detail SetSkill 변경 및 NativeDestruct도 ResetHold. 초기화 델리게이트는 NativeOnInitialized에서만 연결(화면 인스턴스당1회). 새로운 입력키 하드코딩 없음.

## 로드/성능
HoldReturnCurve는 EditDefaultsOnly BlueprintReadOnly TSoftObjectPtr<UCurveFloat>. NativeConstruct에서 callback 없는 RequestAsyncLoad를 요청하고 handle은 widget 수명동안 유지. 복귀 시작시 Get()으로 준비된 curve만 ActiveHoldReturnCurve로 고정해 로드완료가 현재 복귀곡선을 바꾸지 않게 함. NativeDestruct에서 CancelHandle/Reset; callback이 없으므로 종료된 작업이 상태를 반영할 경로도 없음. 런타임 대상 변경 API는 노출하지 않음.
기존 NativeTick에서 hold/return 활성 구간만 값을 진행. 리턴 종료 뒤 계속 setter 실행 안 함. Paint 버퍼 재사용. 성능 시간은 미측정. 전체 클래스의 기존 Tick/람다/미사용 코드 정리는 범위 밖.

## 검증/후속
현재 소스/실제 WBP 클래스와 LearnHint 연결을 확인. 엔진 RequestAsyncLoad 단일 경로 기본 delegate API 정적 확인. 빌드/UHT/PIE 미실행. WBP_SkillDetail ClassDefaults Skill UI|1. Learn에서 ReturnDuration/Curve 조정. 새 함수/델리게이트/BP 속성 반영에 빌드/재시작 필요. 공유 KeyHint/다른 UI 사용자에는 취소 타임라인 정책을 추가하지 않음.


## 2026-11-19 노드 등장 페이드/배경 원근 라인 블링크 제거 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 기존 사용자 미커밋 포함.
TerSkillTreeWidget::PlayLineIntro에서 이전 연출 StopLineIntro 후 Entries와 나란한 weakNode/OriginalOpacity 배열을 만든다. GetLineIntroReveal(Index)의 existing ease값을 ApplyNodeIntroFade에서 opacity에 적용. 시작 시 즉시0 반영, 기존 NativeTick의 bLineIntroPlaying 구간에서만 갱신. grow완료시 원래값 복구/배열clear로 블링크 대기 동안 node순회/setter 중단. 변경값만setter.
StopLineIntro는 NativeDestruct/RebuildTree 및 Screen::NativeOnDeactivated에서 호출. Gameplay학습 태그/상태/입력/위젯 Visibility/Layout는 변경하지 않음. 기존 숨김 opacity와 약참조 수명 보존. 추가 Tick/Timer/할당 반복 없음. shared shader 변경 없음.
ScreenBackdrop::ApplyBackdropEntrance에서 Background_Grid와 BackdropLines의 Blink multiplier 제거. BackdropDots와 링 그룹은 기존blink. Screen::ApplyTransition은 원근 DotOpacity에만 BackdropBlink 적용하여 원근닷은 계속 깜빡이고 원근라인은 steady. 기존WBP/MI 수정 없음.
정적경로/diff검토만 수행. C++/UHT/PIE 미실행. 실제 화면/시간변화/개별 BP node애니메이션 동시재생은 확인 필요.


## 2026-11-19 닫기 비순차 블링크 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 변경 포함.
Screen GetRingRevealEnd=max(RingStart+GroupDelay+GroupDuration). TickTransition이 닫는 중 이 시점 이하가 되면 StartTreeExit를1회 호출. Tree::PlayLineOutro가 Node weakref/현재opacity/원래복구opacity/현재LineIntroReveal/무작위 Delay/Duration을 저장. 진행 중 nodeIntro는 현재값에서 넘기며 배열만 넘겨서 복구 순간의 flash를 방지.
Screen TickTransition에서 AdvanceLineOutro(DeltaTime*CloseSpeed)를 직접 호출. Tree Tick에 중복 갱신하지 않으며 위젯 자체 Tick 여부에 의존하지 않음. 종료Time0이라도 IsLineOutroPlaying 중이면 Deactivate 지연. 전환Duration0도 닫기Tick을 거쳐 처리. 부모 ViewportOverlay는 닫기 시작 시 CloseContentOpacity를 캡처해 트리 퇴장 완료까지 유지(등장 도중 닫아도1로 튀지 않음).
GetLineOutroFactor=(1-SmoothStep)*blinkWave. 노드에 StartOpacity*factor, 선에는 기존Tint*캡처한IntroOpacity*factor. 기본 DrawEdge는 GetLineOutroReveal로 닫기 시작 때의 길이 보존. LineAnims/Head/HoldPreview에도 퇴장opacity 적용. 완료되면 bPlaying=false지만 상태배열/0alpha를 유지해 화면 닫기까지 다시 보이지 않음.
StopLineOutro는 weak노드 originalOpacity 복구/배열clear. Tree NativeDestruct/RebuildTree/PlayLineIntro, Screen NativeOnDeactivated/Destruct에서 호출. StopLineIntro와 중복 정리는 무해. 게임 습득/입력/선 형태/공유 MI는 변경 없음.
새 타이머/Tick/MID/동기 로드 없음. 배열은 닫기1회 구성, 진행 중 기존Screen전환 Tick 사용, 완료 뒤 setter/노드순회 중단. 성능/실제 애니메이션 충돌은 미측정. 빌드/PIE 미실행.


## 2026-11-19 스킬 UI 코드 정리 (최신 파일 구조)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 작업 트리 포함.
기존 클래스/공개 API를 유지한 out-of-line 멤버 구현 이동이다. TreeWidget.cpp의 PlayLineIntro~GetLineIntroOpacity 구간은 TerSkillTreePresentation.cpp로, UpdateDetailRelationDistances/GetDetailRectPenalty/GetDetailPanelOcclusion은 TerSkillTreeDetailPlacement.cpp로 이동. ScreenWidget.cpp의 FindDetailFollowPosition/UpdateDetailPlacement는 TerSkillScreenDetailPlacement.cpp, GetTransitionLength/GetRingRevealEnd/StartTreeExit/TickTransition/ApplyTransition은 TerSkillScreenTransition.cpp로 이동. 파일명만 새로 생기고 BP parent/module 변경 없음.
GetBackdropGridEnd/GetBackdropContentStart는 반복 시간 계산을 단일화. GetTransitionLength는 기존 max식의 BaseEnd/LineEnd/ContentEnd/GridBlinkEnd/RingEnd 포함을 그대로 보존. RingEnd는 한 곳에서만 그룹 loop. 기존 local Phase lambda는 BackdropPhase(Time,Delay,Duration,optionalCurve)로 교체하여 Curve의0/1 끝점 고정/미클램프 반환 의미 유지. 참조 이미지 opacity의 기존 clamp는 호출부에 보존.
Tree SetNodeRenderOpacity가 null/동일값 비교를 통합. StopLineIntro/Outro는 상태가 완전히 없을 때 early return, 실제 정리 시 기존opacity 복구·스칼라 초기화·buffer reset. Outro완료뒤 states를닫기완료까지 유지하는 정책 그대로. PlayLineIntro/Outro는 Reserve로 최초 array증가분 줄임. 추가Tick/MID/async loader 없음. 수치 성능 효과는 미측정.
공개 이름 삭제/시그니처 변경 없음. 사용되지 않는 코드 후보도 private CanAffordSkill 등 실제 호출을 확인해 보존. 자산/플러그인 전체 미사용 감사를 수행한 것은 아니다. 사용자 가격표 숨김 등 인접 변경은 정리 범위에서 제외.
정적 확인: Screen멤버53개/Tree멤버70개 정의 이름 중복없음(검토 당시 수). 별도 자동테스트/빌드/UHT/PIE 미실행. 새 cpp는 UBT가 기존모듈에서 탐색해야 함. NativeCtor/Destruct에서 curve soft load handle/복구 호출 경로 유지.


## 2026-11-19 origin 리베이스 후 재정리 (현재 기준)
기준 develop / 4763f7457f6861a9fcf23ff33f5ca86dc201dbbf. 정리 시작 시 clean, 아래 변경은 미커밋.
작업 시작 clean develop HEAD4763f745. 이전36ea 기준 지식을 그대로 사용하지 않고 current source와 기존 docs 대조. 범위는 Source/TerGame/UI/Skill의 최근 작업. 다른 시스템/플러그인/에셋 미사용 감사나 삭제는 수행하지 않았다.
새 TerSkillTreeStates.cpp: GetLineSourceColor, SetLearnHoldProgress, RefreshSkillStates, ApplyLineArrival, PlayNodeArrival을 그대로 이동. NativeTick의 기존 LineAnims 블록을 TickLineAnimations로 추출, 콜백 후 index유효성 검사/이벤트 순서/시간 진행 유지. ASC 의존 include는 새 파일에 옮기고 Pawn/CoreGlobals 직접 include 추가. Tree 메인에서는 불필요해진 ASC include 제거.
RemoveLineAnimation(index)는 기존 RemoveAll 조건과 같은 항목을 뒤에서부터 순서보존 삭제하고 EAllowShrinking::No로 기존 RemoveAll처럼 capacity 유지. FindLineAnimation(index)는 기존 parent FindByPredicate와 같은 첫 일치 반환. 두 lambda 제거 외 RefreshSkillStates 문장 동일. 리베이스로 추가된 Entry.Widget->bLearnedByDefault와 SyncDefaultSkillSet은 과거 에셋 definition 방식으로 되돌리지 않음.
StopLinePresentation은 Outro→Intro 순서의 기존 pair를 한곳으로 통합. Tree NativeDestruct/RebuildTree/PlayLineIntro, Screen NativeDestruct/Deactivated에서 사용. private helper 추가 외 기존 BP API 변경 없음. 새 runtime상태/객체/타이머/로딩 없음.
정적 비교 결과 PlayNodeArrival/GetLineSourceColor/SetLearnHoldProgress/ApplyLineArrival 본문 동일, RefreshSkillStates는 helper 치환 외 동일, SyncDefaultSkillSet 동일. Screen/Tree 중복 정의 없음. 실제 compile/link/runtime은 미검증. 최신문맥은 이번4763 기준이며 이전 경로/line 수는 현재 소스로 다시 확인할 것.

## 2026-11-19 키 해제 누락 대응
기준 develop / 452385fe5a7a6b7ca0889bfee7ff80fc26e08ec8. 미커밋 변경 포함.
수정 파일은 TerSkillScreenWidget.h/cpp. 기존 PreviewKeyDown에서 TerUIInput::IsActionKey(Input_UI_Skill_Learn)로 판정한 실제 FKey/UserIndex를 저장한다. 추가 매핑 키를 동시에 눌러도 최초 키를 덮어쓰지 않는다. FLearnReleaseInputProcessor(IInputProcessor)는 활성 화면에서만 등록되어 SButton/CommonUI가 소비하기 전 동일 키/사용자의 해제를 HandleLearnKeyReleased로 전달한다. 저장 키가 없는 다른 이벤트는 소비하지 않는다. 기존 NativeOnKeyUp도 같은 helper를 사용한다.
엔진 SButton::OnKeyUp은 확인 키라면 bIsPressed가 false인 경우에도 Handled를 반환할 수 있다. Screen PreviewKeyDown이 이미 키 누름을 소비했으므로 노드 버튼 OnReleased와 부모 NativeOnKeyUp 모두 취소를 보장하지 못한다. 인벤토리의 기존 PreEngine input processor 패턴을 같은 스킬 화면 내부에 한정해 적용했다.
EndHold는 bHolding=false로 구매 진행을 중단하고 bReturningHold로 기존 HoldReturnDuration/Curve 타임라인을 사용한다. ViewModel HoldProgress FieldNotify, UProgressBar::SetPercent, LearnHint::SetProgress, Tree::SetLearnHoldProgress 전달은 변경하지 않았다. 구매는 기존 Detail NativeTick Progress>=1 경로에서만 일어난다.
소유자는 weak pointer이며 deactivation/destruction 양쪽에서 processor 해제, 포인터·키·사용자 상태 reset. 이벤트당 상수 비교 외 검색/로딩/할당 추가 없음. IInputProcessor Tick은 필수 구현인 빈 함수이며 별도 타이머나 진행률 polling을 추가하지 않았다. 성능 수치 미측정. 새로운 BP 공개 속성/이름 변경 없음.
시작 시 무관한 변경은 Plugins/NarshaMCP/MCP/config/config.ini만 있었고 보존했다. C++ 빌드/런타임 검증은 요청받지 않아 실행하지 않았다.
Narsha execute_python으로 프로젝트 경로를 재확인하고 WBP_SkillDetail CDO와 Screen.WidgetTree.SkillDetail의 HoldReturnDuration=0.25 / HoldReturnCurve=None을 읽었다. 설정값0으로 인한 즉시 리셋은 현재 저장 상태에서 배제. 에셋 저장/compile/PIE는 수행하지 않았다.

## 2026-11-19 추가: IA Confirm으로 통일 (최신 정책)
기준 develop / 452385fe5a7a6b7ca0889bfee7ff80fc26e08ec8. 위 홀드 취소 수정과 함께 미커밋.
사용자 추가 요청에 따라 습득 시작 판정을 별도 Input.UI.Skill.Learn에서 Input.UI.Confirm으로 변경했다. 키보드/패드 장치 구분 없이 Focus 상태에서 Confirm의 IA/IMC 및 사용자 매핑을 조회한다. Idle 상태는 기존 확인 버튼의 노드 선택/확대 경로를 유지한다. 해제는 시작에 성공한 실제 키/사용자를 기록한 기존 processor로 받아 0 복귀 타임라인을 사용한다.
WBP_SkillDetail의 LearnHint도 상세 데이터 갱신 시 현재 입력 설정의 Confirm 액션을 전달하고 과거 PlayerMappingName override를 해제한다. 공유 KeyHint/입력 설정/다른 UI는 수정하지 않았다. 액션 에셋 변경 없이 기존 SetInputAction API에 참조만 전달한다. 따라서 추가 WBP 설정은 필요 없으며 라벨·스타일·Progress/View Binding은 보존한다.
사용자 검증: 빌드/재시작 후 Confirm에 매핑된 키보드 키와 패드 키 각각 부분 홀드→해제→0 복귀, 끝까지 홀드→1회 구매, Confirm 재매핑 반영 및 힌트 아이콘 일치, Idle에서 최초 확인은 확대만 하는지 확인한다. 빌드/PIE 미실행. 에디터 연결이 닫혀 있어 이번 변경의 라이브 에셋 확인은 수행하지 못했다.

## 2026-11-19 C2248 수정
기준 develop / 452385fe5a7a6b7ca0889bfee7ff80fc26e08ec8. 미커밋 변경 포함.
TerSkillDetailWidget.cpp가 UTerKeyHintWidget의 private PlayerMappingName을 직접 확인하던 부분을 제거하고 공개 SetPlayerMappingName(NAME_None)만 호출하도록 수정했다. 공유 KeyHint의 접근 제어/API는 변경하지 않았다. 매핑 해제 setter는 상세 데이터 갱신 경로에서 실행하며 추가 Tick/타이머는 없다. InputAction 자체는 기존처럼 달라질 때만 setter를 호출한다. 이전의 '설정 변경 때만 모든 아이콘 갱신' 문장은 매핑 해제에는 적용되지 않는다.
정적 확인: KeyHint 헤더에서 InputAction과 두 setter의 public 접근 확인, 스킬 코드의 PlayerMappingName 직접 접근 제거 및 diff --check. 빌드/PIE는 미실행. 사용자 빌드에서 C2248이 사라지는지, 이후 Confirm 부분 홀드/해제 복귀를 확인한다. 추가 에디터 설정 없음.


## 스킬 습득 연결선 채움 커브
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:39 +09:00 · 미커밋 변경 포함

TerSkillTreeStates.cpp의 EvaluateLearnLineFill을 홀드 값 저장, NativePaint의 습득 선 길이, TickLineAnimations의 노드 도착 임계값이 공유한다. 끝점은 정확히 0/1, 중간 출력은 0~1로 제한한다. NativeConstruct에서 선택적 소프트 참조를 비동기 요청하고 NativeDestruct에서 취소·해제한다. 미할당·미로드 시 기존 등속 홀드/습득 ease-out을 쓴다. 신규 Tick이나 동기 로딩은 없다. 화면 등장 선과 배경 그리드는 별도 연출이다.


## LearnHint 마우스 홀드
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:49 +09:00 · 미커밋 변경 포함

UTerKeyHintWidget의 기존 내부 버튼을 C++ 접근자로 제공한다. UTerSkillDetailWidget의 NativeConstruct/NativeDestruct에서 LearnHint 버튼 OnPressed/OnReleased를 기존 HandleCostPressed/Released에 등록·해제한다. 기존 클릭 동작, 표시 조건, 홀드 및 리셋 로직을 재사용한다. 새 Tick, 타이머, 로딩은 없다.


## 습득 성공 후 키 힌트 블링크
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:54 +09:00 · 미커밋 변경 포함

TerSkillScreenWidget은 실제 구매 성공 및 현재 상세 노드 일치 시 PlayLearnHintCompletion을 호출한다. TerSkillDetailWidget은 기존 NativeTick에서만 UTerUIEffectLibrary의 GetToggleBlink와 ApplyOpacity를 사용하고 성공 연출 동안 채운 힌트를 유지한다. Refresh가 힌트를 조기에 숨기지 않도록 하고 종료 또는 ResetHold에서 기존 투명도를 복구한다. 새 Tick, 타이머, 로딩 없음.
