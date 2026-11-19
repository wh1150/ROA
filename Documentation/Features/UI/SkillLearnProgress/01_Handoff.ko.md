# 스킬 습득 연결선/홀드 진행
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-18 KST. 기존 사용자 미커밋 변경 포함.

## 구현
- 홀드 중 선택 노드로 들어오는 선에 시작(부모) 노드의 카테고리/아이콘 색을 진행값만큼 덧그린다.
- 습득 성공 시 이미 끝까지 채운 선은 처음부터 재생하지 않고 도착 연출로 이어진다. 다음 노드 개방 선도 시작 노드 색으로 애니메이션된다.
- 습득 완료된 선의 기본 색도 시작 노드 색으로 유지해 연출 종료 후 청록색으로 돌아가지 않는다. 미습득 기본/선택 경로 색은 기존 스타일 유지.
- 중간에 놓으면 연결선과 LearnHint Progress가 현재 값에서 0으로 복귀한다. 복귀 중 다시 누르면 남아 있는 값에서 이어간다. 노드 변경/뒤로가기/닫기는 잔여 진행을 즉시 정리한다.

## 조정 위치와 연결
C++ 빌드/에디터 재시작 후 /Game/Ter/UI/FrontEnd/Skill/WBP_SkillDetail (부모 TerSkillDetailWidget) > Class Defaults > Skill UI > 1. Learn:
- Hold Duration: 채우는 시간(기존).
- Hold Return Duration: 0으로 복귀하는 시간, 기본0.25초, 0이면 즉시.
- Hold Return Curve: 선택 CurveFloat. X=복귀 시간0~1, Y=복귀한 비율0~1. (0,0)→(1,1)로 작성. 비우면 부드러운 S자.
Curve는 soft reference로 위젯 생성 시 비동기 로드한다. 복귀 시작 시 아직 준비되지 않았으면 기본 S자이고 해당 복귀가 끝날 때까지 곡선을 고정한다.
위젯/에셋/IA/IMC 수정 없음. 기존 WBP_SkillScreen의 SkillDetail/SkillTree와 WBP_SkillDetail의 LearnHint(WBP_KeyHint) 연결을 확인했다. 별도 BP 노드 연결 불필요. 새 OnHoldProgressChanged 델리게이트는 화면 C++이 초기화 때 연결한다.
기존 UTerSkillDetailViewModel 생성/할당 및 HoldProgress FieldNotify를 그대로 사용한다. 기존 View Binding은 변경하지 않는다. KeyHint의 Progress Curve는 기존대로 입력 진행값을 추가 변환하므로 둘의 표시 비율을 같게 하려면 비우거나 선형으로 둔다. 공용 KeyHint 클래스 자체의 정책은 변경하지 않았다.

## 확인 순서
빌드/PIE는 미실행. 정적 참조/호출 경로와 변경 대상 diff를 검토했다.
1. 빌드/재시작 후 습득 가능한 노드를 선택하고 F를 절반 정도 눌러 시작 노드 색 선/힌트가 함께 차는지 확인.
2. 놓으면 둘이 현재 위치에서 0으로 돌아가는지, 복귀 중 재입력하면 남은 값에서 이어가는지 확인.
3. 끝까지 누르면 결제가 한 번만 되고 선이 되감기지 않으며, 새로 열린 자식 선이 시작 노드 색으로 뻗는지 확인.
4. 빨강/파랑/초록 분기, 노드 변경/닫기/재오픈, 재화 부족/습득 실패를 확인.
5. Return Duration=0, 사용자 CurveFloat 할당 후 복귀 속도 변화를 확인.


## 2026-11-19 노드 등장 페이드/배경 원근 라인 블링크 제거 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 기존 사용자 미커밋 포함.
스킬 화면을 열 때 PlayLineIntro로 선이 그려지는 진행도와 같은 비율로 각 노드의 opacity도0에서 원래 값으로 올라간다. 들어오는 선이 없는 루트는 자기 등장 타이밍을 사용한다. 노드와 연결선의 지연/길이/보간은 WBP_SkillTree > Class Defaults > Skill UI > 7. Line FX의 LineIntroDuration/Stagger/DurationJitter/EaseExponent를 공유한다. 추가 BP 연결/필수 커브 할당 없음.
배경 Background_Grid의 전체 opacity 블링크와 참조 Background의 라인 이미지 블링크를 제거했다. 원근 라인은 진행 등장 후 유지한다. 원근 닷은 기존 DotOpacity 파라미터만으로 블링크하며 배경 닷 장식/링 그룹/스킬 연결선의 기존 블링크는 유지한다. 습득/개방의 색 진행 로직은 변경하지 않았다.
닫기/재오픈/RebuildTree/위젯 종료 시 원래 노드 opacity 복구. 빌드/PIE 미실행. 빌드 후 첫 등장 시 노드와 선이 함께 나타나는지, 중간에 닫고 다시 열어 투명 노드가 남지 않는지, 배경 원근 라인만 깜빡이지 않는지 확인한다.


## 2026-11-19 닫기 비순차 블링크 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 변경 포함.
닫기 역재생이 링 그룹의 가장 늦은 등장 종료 시점에 닿으면(첫 링 퇴장 블링크 시작) 스킬 노드와 연결선도 퇴장한다. 노드와 그 노드로 들어오는 선을 한 쌍으로 묶고 쌍마다 무작위 지연을 줘 비순차 블링크/페이드 아웃한다. 기본선/선택 경로/습득 진행선/라인 헤드 모두 같은 퇴장 alpha를 따른다. 노드는 사라져도 선만 남지 않는다.
WBP_SkillTree > Class Defaults > Skill UI > 7. Line FX > Close: LineOutroDuration(기본0.35초), LineOutroStagger(무작위0~0.25초), LineOutroBlinkCount(3), LineOutroBlinkLow(0.05). WBP_SkillScreen의 CloseSpeed가 같은 배속으로 적용된다.
부모 콘텐츠가 먼저 투명해지지 않도록 닫기 시작 시 opacity를 유지하고, 노드/선 퇴장이 끝나야 화면을 비활성화한다. 등장 도중 닫으면 현재 opacity와 선 길이에서 시작한다. 닫기 완료/강제 종료/재구성/다시 열기에 원래 opacity를 복구한다.
추가 WBP 노드/배치/머티리얼/참조 할당 없음. C++ 빌드/PIE 미실행. 빌드 후 완전 열린 상태/열리는 도중 닫기, 링 퇴장과 동기화, 노드/선 전부0, 재오픈/반복 실행, CloseSpeed/Duration0 설정을 확인한다.


## 2026-11-19 스킬 UI 코드 정리 (최신 파일 구조)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 작업 트리 포함.
기존 연출/판정/배치 동작을 유지하도록 역할별 구현 파일을 분리했다.
- TerSkillScreenTransition.cpp: 스킬 화면 열기·닫기 시간축, 헥사/배경/라인/닷 단계와 트리 퇴장 대기.
- TerSkillScreenBackdrop.cpp: 배경/링 그룹 캐시, 등장 및 습득 아크 회전.
- TerSkillScreenDetailPlacement.cpp: 선택 스킬 옆 상세 패널 배치.
- TerSkillTreePresentation.cpp: 스킬 노드·선 등장/퇴장 및 원래opacity 복구.
- TerSkillTreeDetailPlacement.cpp: 관련 노드 거리/가림 비용과 캐시.
중복 단계 시간/커브 진행 계산과 노드opacity setter를 공통 private 함수로 모았다. 이미 정리된 상태의 종료 호출에서 반복 paint 무효화를 줄이고 등장/퇴장 배열을 필요한 크기로 미리 확보한다.
BP 공개 속성/함수/이벤트 이름·타입·기본값과 에셋/레이아웃/View Binding은 변경하지 않았다. 추가 설정이나 에셋 재연결은 필요 없다. 미사용 검토에서 실제 참조된 helper는 유지했으며 에셋을 삭제하지 않았다.
정적 정의 중복/호출 참조/include/공백 검토 완료. 이번 정리 후 빌드/PIE 미실행. 빌드하면 새 cpp들이 기존 TerGame 모듈에서 함께 컴파일되어야 한다. 재시작 후 열기/링·노드 등장, 홀드 취소/습득, 상세패널 좌우회피, 닫기 블링크/중간닫기/재오픈 순으로 회귀 확인한다.


## 2026-11-19 origin 리베이스 후 재정리 (현재 기준)
기준 develop / 4763f7457f6861a9fcf23ff33f5ca86dc201dbbf. 정리 시작 시 clean, 아래 변경은 미커밋.
현재 소스를 다시 읽고 기존 파일 분리가 유지된 것을 확인했다. 리베이스 후 추가된 노드 Learned By Default → DefaultSkillSet 동기화 동작은 변경하지 않았다.
새 TerSkillTreeStates.cpp에 습득 상태 판정/홀드 선 진행/노드 도착 및 연결선 애니메이션 갱신을 모았다. 메인 TreeWidget.cpp에는 트리 구성/기본 스킬 동기화/시점/입력/그리기를 유지한다. 반복되는 종료 복구 순서는 StopLinePresentation으로 통합하고 두 검색 람다는 명명된 함수로 정리했다.
BP 공개 속성·이벤트·기존 함수 이름·기본값과 WBP/머티리얼/입력/View Binding은 그대로다. 에셋 재연결이나 부모 변경은 필요 없다. 빌드에서 새 cpp가 TerGame 모듈에 포함되어야 한다.
정적 함수 비교에서 이동한 도착/색/홀드 함수와 기본 스킬 세트 동기화 본문이 HEAD와 일치함을 확인했다. 상태 판정은 검색 helper 교체 외 문장이 동일하다. 중복 정의/공백 검토 완료. 빌드·UHT·자동테스트·PIE는 미실행이다. 빌드/재시작 후 기본 스킬 지급/미리보기, 홀드·취소·습득/자식 개방, 상세 패널 배치, 열기/중간닫기/재오픈을 회귀 확인한다.

## 2026-11-19 F 해제 시 습득 취소 복구
기준 develop / 452385fe5a7a6b7ca0889bfee7ff80fc26e08ec8. 이번 변경은 미커밋. 사용자 승인 범위: 스킬 습득 홀드의 키 해제 취소와 progress bar의 0 복귀 보간.
F가 UI 확인 키로도 매핑되면 포커스된 SButton이 KeyUp을 소비할 수 있어 화면의 NativeOnKeyUp에 의존하던 취소가 누락된다. 활성 스킬 화면에서 시작 키와 Slate 사용자 번호를 기록하고, 버튼 처리 전 해제 이벤트로 EndHold를 호출하도록 변경했다. 키 판정은 기존 Input.UI.Skill.Learn의 IA/IMC 및 사용자 매핑을 유지한다.
취소하면 습득 요청을 멈추고 기존 EndHold 복귀 타임라인으로 progress bar, LearnHint, 연결선 프리뷰를 현재 값에서 0으로 내려 보낸다. 새 ViewModel이나 View Binding은 필요 없다. WBP/공유 입력 설정 변경 없음.
조절 위치: /Game/Ter/UI/FrontEnd/Skill/WBP_SkillDetail → Class Defaults → Skill UI | 1. Learn → Hold Return Duration(기본 0.25초), Hold Return Curve(선택 CurveFloat). 0초면 즉시 리셋되므로 보간을 원하면 양수로 설정한다. 화면에 배치된 SkillDetail 인스턴스에 별도 override가 있으면 해당 값을 함께 확인한다.
사용자 확인: 빌드/에디터 재시작 후 습득 가능 노드에서 F를 절반 누르고 놓기 → 구매/재화 차감 없이 현재 진행률에서 0으로 복귀. 복귀 중 재입력 → 남은 표시값에서 재개. 끝까지 유지 → 한 번만 습득. F를 확인 키와 함께 매핑한 경우, 습득 키 변경, 반복 열기/닫기, 패드/마우스 기존 홀드도 확인한다.
정적 diff/엔진 이벤트 라우팅/등록·해제와 기존 보간 연결을 확인했다. 빌드·자동 테스트·PIE는 미실행. 실제 재현 및 수정 후 실행 검증은 아직 완료되지 않았다.
에디터 읽기 확인: 현재 Ter 프로젝트의 WBP_SkillDetail 기본값과 WBP_SkillScreen.SkillDetail 인스턴스 모두 Hold Return Duration=0.25초, Hold Return Curve=None. 따라서 별도 설정 없이 기본 S자 보간을 사용한다. 에셋 수정은 하지 않았다.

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

WBP_SkillTree (부모 TerSkillTreeWidget)의 Class Defaults → Skill UI → 7. Line FX → Learn Line Fill Curve에 Curve Float 에셋을 지정한다. 입력 X는 시간 또는 홀드 비율, 출력 Y는 선이 채워진 비율이다. 두 축을 0~1로 구성한다. 홀드 미리보기와 습득 후 부모→노드 및 자식 분기에 적용한다. 비워 두면 기존 속도를 사용한다. WBP 편집 및 View Binding은 자동 적용하지 않았다. 빌드 후 커브 지정 전후에 부분 홀드, 해제, 습득 완료와 분기 도착을 비교한다.


## LearnHint 마우스 홀드
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:49 +09:00 · 미커밋 변경 포함

WBP_SkillDetail (TerSkillDetailWidget)의 기존 LearnHint(WBP_KeyHint)에서 바로 마우스로 홀드할 수 있다. 에셋 할당 및 View Binding 변경은 필요 없다. 습득 가능한 노드에서 F 아이콘을 일부만 누르고 떼어 취소되는지, 끝까지 누르면 습득되는지, 화면을 닫았다 열어도 한 번만 동작하는지 확인한다.


## 습득 성공 후 키 힌트 블링크
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:54 +09:00 · 미커밋 변경 포함

습득 성공 시 WBP_SkillDetail의 LearnHint가 깜빡인 뒤 숨는다. WBP_SkillDetail (TerSkillDetailWidget) Class Defaults의 Skill UI → 1. Learn에서 Learn Hint Blink Duration(기본 0.24초, 0은 즉시 숨김)과 Learn Hint Blink Count(기본 3회)를 조절한다. 별도 에셋 또는 View Binding 연결이 필요 없다. 성공, 홀드 중도 해제, 다른 노드 선택 및 화면 재진입을 확인한다.
