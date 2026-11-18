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
