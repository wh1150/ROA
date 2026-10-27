# AI 공유: 인벤토리 소켓 상호작용

## 책임과 데이터

EquipmentManager가 실제 장착·권한·호환성·비동기 로딩을 관리한다.
기존 GameplayMessage → EquipmentViewModel.Refresh 경로를 유지한다.
SelectedInventoryItem FieldNotify는 보유 원본 ItemInstance를 참조하는 후보 Entry VM이다.
소켓 변경·후보 제거·Back에서 선택 미리보기를 초기화한다.
위젯은 Candidates 갱신 완료와 SelectedInventoryItem을 구독하며 소스 교체/Destruct 때 해제한다.
장착 완료를 UI가 낙관적으로 가정해 데이터를 덮어쓰지 않는다.
동일 이름·설명·성능 SetModuleInfo는 생략하여 복호화 재시작을 막는다.

## 표시와 포커스

EquipedSocketInfo 표시 조건: 목록 열림 + 유효 소켓 인덱스 + VM의 슬롯 선택.
SelectedSocketInfo는 위 조건에 더해 SelectedInventoryItem이 있어야 한다.
OnItemSelectionChanged는 연결하지 않는다. CommonListView의 자동 탐색 선택과 사용자 확정을 구분한다.
OnItemClicked/EquipSelectedInventoryItem에서만 후보를 선택하고 실제 장착을 요청한다.
Hidden → 표시 시 기존 ShowModuleInfo → OnModuleInfoShown BP 애니메이션을 실행한다.
Back으로 소켓 단계 복귀 시 선택 미리보기를 비우되 소켓 선택/필터는 유지한다.
Screen.NativeGetDesiredFocusTarget은 화면 자신 대신 PlayerPanel 현재 탐색 대상에 위임한다.
열림/연출 완료 때 RequestNavigationFocus 플래그를 세우고 기존 패널 Tick에서 성공까지 시도한다.
지속적인 포커스 강제·새 레이아웃 생성·위젯 계층 재구성은 하지 않는다.

## TransBuffer GC 오류

기능 검증은 통과했으나 후속 월드 정리에서 Preview World_0/1/2의 GC Ensure가 발생했다.
참조 체인: UnrealEdEngine.Trans → TransBuffer → Refac Screen/Player/SocketEntry 미리보기.
프로젝트 런타임 경로에는 Modify/RF_Transactional 기록이 없었다.
나르샤 HandleExecutePython은 코드에 set_editor_property가 있으면 전체를 Python Execute 트랜잭션으로 감싼다.
이전 검증 호출이 BP 3종 컴파일과 에디터 설정 변경을 섞어 컴파일/재인스턴싱이 트랜잭션 안에서 실행됐다.
이후 BP 컴파일은 설정 변경과 별도 호출한다. 엔진/플러그인 또는 게임플레이 GC 코드는 변경하지 않는다.
이미 오염된 세션은 저장 후 재시작한다. 검증에는 기능뿐 아니라 PIE 종료/월드 정리 로그도 포함한다.

## 문서 복구

이 작업에서 작성한 3종 문서가 모두 NUL 바이트인 것을 발견했다.
손상본은 Saved/InventorySocketFocus_Backup/NulDocuments에 보존하고 대화의 작업 기록으로 복구했다.
다른 파일을 일괄 복구하거나 변경하지 않았다.

## 최신 표시 연결 변경

인벤토리 표시 전달을 BP View Bindings로 이관했다. 이전 수동 FieldNotify 구독과
PlayerWidget.PresentModuleInformation 경로는 제거됐다. 입력/선택/장착 권한 구조는 유지한다.
최신 구조와 연결점은 ../ViewBindings/02_AI_Spec.ko.md를 따른다.
