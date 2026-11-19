## 2026-11-14 · 인벤토리 C++ 역할 정리

기준: develop / a15a9fbf3 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

범위는 인벤토리 UI C++와 장비 표시 ViewModel이다. WBP 레이아웃·노드·공개 함수/속성·저장값·머티리얼 및 게임플레이 장비 구현은 이번 정리에서 변경하지 않는다. 기존 전력 위젯 분리와 귀/꼬리/이기어검 수정은 보존한다.

책임 분리: 기존 ThisClass 멤버 정의만 cpp 간 이동하여 UHT/BP 이름 및 클래스 구조를 보존했다. ListPresentation은 목록 등장·가림 복원·선택 해제/바 좌표·애니메이션 opacity 평가를 소유한다. Power는 이벤트 기반 목표 설정과 움직이는 동안의 보간을 소유한다. 초기 갱신과 보간의 중복 표시 코드는 ApplyEquipmentPowerDisplay, 프리뷰 조건은 HasEquipmentPowerPreview로 공유한다. 같은 전력 복귀 시 이전 프리뷰 색을 유지하는 기존 동작을 보존한다.

VM 세트 비교는 크기·순서·FText.EqualTo·stage 활성/충족 상태를 그대로 비교하되 명명된 함수로 분리했다. 추가 Tick/타이머/객체 생성/에셋 로딩/캐시는 없다. 완료된 전력 애니메이션은 기존 조기 반환을 유지한다. 성능 수치 개선 주장은 없다. 새 파일은 UBT가 자동 발견한다. 삭제 후보는 호환 공개 심볼/동적 BP 사용 근거가 부족하여 유지한다.

검증: TerGameEditor 빌드 성공. PIE 함수 경로로 모듈 전환/전신 복귀/선택 바 프레임 샘플/전력 미리보기/닫기·재진입을 확인했다. Saved/InventoryCleanupVerification.json, InventoryCleanupSelectionBar.json에 런타임 기록이 있다. 선택 바는 1→175 사이16개 좌표, 전력 프리뷰 텍스트35→70→35 중 실제fill35/600 고정. 자식 전력 VM 경로가 부모와 일치하며 재진입 후35 표시를 확인했다. UMG 전체 외관/패드/패키징은 미검증이다. 이전 기록의 미실행 상태는 각 날짜의 기록이며 현재 검증 상태와 구분한다.

# 인벤토리 정리 AI 인수인계

기준: develop / 649007e8a + 기존 미커밋 변경. 2026-11-11 KST.

## 승인 범위와 조사

사용자 요청으로 인벤토리 미사용 에셋/구성, Refac 이름, 코드 정리 및 삭제 가능성이 승인됐다. Source/TerGame 인벤토리 UI, Content/Ter/UI/FrontEnd/Inventory, Inventory 이름의 UI/Style 머티리얼/함수와 그 참조자를 조사했다. 플러그인 소스는 도구 인터페이스 확인용으로 읽기만 했다. 게임플레이 장비 로직, 공용 UI와 별도 프로젝트 지침/도구 설정은 수정하지 않았다.

현재 에디터 경로를 Python u.Paths.project_dir로 검증했다. Narsha의 get_raw_nodes 캐시는 현재 BP를 찾지 못해 get_structure_live와 실제 에디터 기본값/그래프를 사용했다. AssetRegistryDependencyOptions의 hard/soft package·management 및 searchable names를 모두 명시적으로 켰다. /Script/TerGame 참조 패키지의 에디터 uasset/umap에서 구형 native 타입·함수 이름도 검색해 추가 사용처를 확인했다. 단순 registry refs=0만으로 미사용을 확정하지 않았다. BodyLeaders는 ConstructorHelpers 경로로 로드되고 M_Inventory_Icon/MF_InventoryCRTDots는 외부 UI에 공유되므로 보존했다.

## BP와 에셋

Screen EventGraph의 실제 진입 이벤트 2개에서 실행 흐름과 필요한 데이터 입력을 따라 7개 노드를 보존, 나머지 11개 제거했다. Player의 Construct/Destruct 기반 Equipment VM 연결·Start/Stop Listening·조건부 TEST 지급은 10개 노드로 보존, 나머지 148개는 실행 루트가 없는 섬이었다. 여섯 Legacy_Select*/Legacy_ReplayModuleLinks 함수 그래프를 제거했다. Screen/Player/ModuleLink의 unused variables는 각각 10개 제거했다. Screen의 Collapsed SugetBotPanel을 제거했다. BP 편집 후 status BS_UP_TO_DATE 및 save true를 확인했다. 현재 VM View Binding과 공개된 실제 동작 함수는 보존한다.

삭제 19개는 Saved/InventoryCleanupAssetPlan.json, 실제 결과 Saved/InventoryCleanupDeletedAssets.json에 있다. Old 위젯 4개, 구형 컬렉션 위젯 3개/TEST 설정 1개, 구형 스겟 패널 1개, 미참조 AdditionalModuleSlot/PlayerList 위젯 2개, CRT·DotsGradation·GridBack·GridFront 머티리얼 4개, 전용 함수 CRTSweep/GridBack/SquareUV 3개, 구형 Katana MI 1개다. 세 부위 TEST 아이템과 새 슬롯/아이템/정보 위젯, 공용 M_Inventory_ModuleSocket 및 함수 GridFront/CRTDots 등은 유지했다. 대상 집합 외부 참조가 0임을 확인한 뒤 매 단계 refs=0인 패키지부터 에디터 API로 삭제했다.

Refac 세 위젯을 기본 경로로 rename_loaded_asset했다. 세 정식 진입점과 내부 참조가 새 경로로 저장됐음을 AssetRegistry 및 파일 문자열로 확인했다. 위젯 Old 폴더의 구형 에셋은 별도 삭제이며, 기존 root 이름을 덮어쓴 것이 아니다. root에 canonical 에셋이 없는지 검사 후 옮겼다. M_Inventory_BodyLeaders→BodyOutline 이름 변경은 에디터가 거부하여 적용하지 않았다. 기존 base 머티리얼 이름을 유지한다.

Narsha batch send_command에 redirector 기능이 없어 해당 경로는 타임아웃이었다. 로컬 UE_MCP_Bridge 문서화된 fixup_redirectors를 사용해 세 경로만 dry-run했다. 프로젝트 instance identity 및 세션 token-file 인증을 정상 사용했고 토큰 값은 출력/문서화하지 않았다. 결과 redirectorCount=0, no_redirector_found이며 실제 fixup은 불필요했다. 이 dry-run 뒤 옛 파일/에셋 부재와 Experience 참조를 별도로 확인했다.

## C++

TerInventorySocketData.h의 구형 UDataAsset/컬렉션/소켓 UObject 및 struct를 삭제했다. TerInventoryBlueprintLibrary의 CreateSocketCollectionItems와 구형 SocketItem::GetDisplayText를 제거하고 실제 VM이 사용하는 GetInventoryListItems, TEST 지급 GrantInventoryTestItems는 유지했다.

TerInventoryPlayerWidget의 구형 Register/ClearCollectionLeader, 스타일/상태, 고정 선 슬롯 배열/파라미터 캐시와 ResolveSocketMesh를 제거했다. 이전 TerInventoryPlayerBodyLeaders.cpp(263줄)를 TerInventoryPlayerOutline.cpp(118줄)로 바꾸고 사설 Begin/End/Update 함수·캐시 이름을 Outline으로 정리했다. 위치 투영/뷰포트 크기 조회와 컬렉션 선 처리 전체를 제거했다. Outline CustomDepth/Stencil 저장·복원 및 메뉴 수명은 유지한다. 새 loop/timer/cache는 없다. 실제 성능 수치 개선은 미측정이다.

ConstructorHelpers 고정 경로 로딩과 불필요해진 생성자를 제거했다. 새 MI_Inventory_BodyOutline(부모 M_Inventory_BodyLeaders)을 만들고 현재 Player WBP의 BodyLeaderMaterial에 명시적으로 저장했다. 기존 BP 연결 호환상 BodyLeaderMaterial/bShowBodyLeaders 이름과 타입은 보존하고 DisplayName만 Outline으로 정리했다. 에셋 속성의 타입을 soft pointer로 바꾸면 기존 BP 재할당·비동기 수명 설계가 추가로 필요하므로 이번 정리에서 타입은 바꾸지 않았다.

구형 Content/Python create_inventory_body_leaders.py 및 소켓 컬렉션 테스트 스크립트 3개를 백업 후 삭제했다. 현재 Scripts/Editor/CreateInventoryEntryBackground.py와 USH는 유지했다. Screen의 카메라 위치 중심이라는 낡은 주석은 실제 Pawn 위치 중심 동작에 맞췄다.

## 에디터 종료와 보존

M_Inventory_BodyLeaders에서 dead input/parameter 노드를 지우려는 MaterialEditingLibrary.delete_material_expression 호출 중 2026-11-11 22:40:48 KST 에디터가 종료됐다. 원인은 해당 API callstack으로 확인했다. 구체적인 엔진 내부 원인은 미확정이다. 이 수정은 save 전이며 부모 머티리얼 SHA256이 백업과 동일하다. 기존 그래프/outline detail filter를 보존하고 노드 정리 시도는 재실행하지 않았다. MI 생성/Player 할당·이름 변경·기존 BP/에셋 삭제는 종료 전에 이미 저장됐다. Parent shader에 남은 legacy 선은 native 초기화의 LeaderCount=0 한 번으로 끈다. 해당 잔여 입력은 호환 부채로 유지하며 완전 제거라고 주장하지 않는다.

## 증거와 미완료

Saved/InventoryCleanupAuditBefore.json, InventoryCleanupNativeAssetSymbolAudit.json, InventoryCleanupGraphPlan.json, InventoryCleanupGraphApplied.json, InventoryCleanupAssetPlan.json, InventoryCleanupDeletedAssets.json, InventoryCleanupRenames.json, InventoryCleanupRedirectDryRunResult.json, InventoryCleanupRemainingNativeAssetSymbols.json, InventoryCleanupFileVerification.json을 참조한다. 전체 이전 에셋/수정 소스/폐기 스크립트는 Saved/Backups/InventoryCleanup-20261111에 백업했다. 조사 시 인벤토리 dirty content package는 없었다. 저장 결과/정리 완료는 게임 실행 검증과 다르다.

남은 root 인벤토리 에셋의 구형 native 타입/함수 심볼 검색은 빈 결과, Source/Config/Scripts/Content/Python의 Refac/폐기 API 검색도 빈 결과다. FileVerification은 19개 삭제·3개 rename·3개 정식 진입점·부모 머티리얼/공유 아이콘 hash 보존을 확인했다. 기존 사용자 변경을 포함하는 git diff 전체를 이번 작업량으로 해석하지 않는다.

C++ 빌드·자동 테스트·PIE·패키징과 에디터 재실행은 미실행. 사용자가 먼저 빌드 후 새 canonical 위젯을 컴파일하고 동작을 확인해야 한다. 현 에디터는 종료 상태이며 저장되지 않은 부모 머티리얼 편집을 자동 복구하지 않도록 주의한다. 로그/백업을 남겼으며 원복 시 이번 범위의 파일만 복원한다.

## 2026-11-11 23시 인벤토리 진입 회귀 복구

기준: develop / 649007e8a + 기존 미커밋 변경 포함.

정리 후 Screen 저장 파일에 WBP_InventoryPlayerWidget_Refac 패키지 import가 남아 있었다. 에디터 재시작 시 누락 패키지 로드 오류로 PlayerPanel 템플릿이 제거되어 빈 인벤토리가 열렸다. 기존 파일 검사만으로 내부 참조 저장까지 완료했다고 판단한 것은 잘못이었다.

WBP_InventoryScreen의 InventoryPanels 아래 PlayerPanel을 정식 WBP_InventoryPlayerWidget 클래스로 다시 연결했다. 저장 파일의 옛 Refac import 제거와 PIE의 PlayerPanel 및 네 모듈 링크 유효 참조를 확인했다. 재생성한 HorizontalBoxSlot의 Automatic 너비로 왼쪽에 몰리는 추가 문제가 있어 Fill(가중치 1), 가로/세로 Fill, padding 0으로 수정한다. VM 생성/할당과 View Binding은 변경하지 않는다.

PIE 인스턴스 슬롯을 editor property API로 수정한 뒤 종료하면서 TransBuffer가 런타임 위젯을 참조해 GC assertion으로 에디터가 종료됐다. 런타임 편집 재시도는 하지 않는다. 저장/컴파일은 PIE 종료 상태에서 에셋 템플릿만 대상으로 수행한다. 전체 동작 정상 검증으로 해석하지 않는다. 빌드/패키징은 이번 복구에서 수행하지 않았다.

## 23:09 KST 복구 확인

- 대상: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryScreen.
- PlayerPanel의 정식 클래스 참조와 HorizontalBoxSlot Fill(1), 양방향 정렬 Fill, padding 0을 PIE 종료 상태에서 컴파일·저장했다. 로그 saved True 및 BS_UP_TO_DATE 확인.
- 에디터 재시작 이후 신규 PIE에서 인벤토리를 열고 active True, PlayerPanel 유효, 슬롯 Fill(1) 확인. 복구 전 왼쪽 쏠림은 Automatic 슬롯 너비가 원인이다.
- 현재 Inventory 폴더 직속 uasset 18개에서 /Game 패키지 경로의 Refac import 문자열 미검출. 이 검사는 전체 프로젝트/패키징 검증이 아니다.
- 런타임 슬롯 편집 후 PIE 종료 시 TransBuffer 참조로 발생한 크래시는 에디터 재실행으로 복구했다. PIE 객체를 편집하는 검증은 재시도하지 않았다.
- 사용자는 현재 PIE에서 화면 폭에 맞게 인벤토리가 배치되는지 확인하고, 엘리/무기/버스트/스겟 전환 및 닫기·재진입을 확인한다. 전체 동작 검증 완료 주장은 하지 않는다.
