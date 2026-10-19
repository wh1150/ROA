# 인벤토리 소켓 컬렉션 개편 — 구현 설계

작성: 2026-10-15
상태: P1~P4 및 아이콘→상세 전환 구현·검증 완료. 현재 구조/책임 경계는 14절 기준.

요구사항 기준: [01_Requirements_Handoff.ko.md](01_Requirements_Handoff.ko.md).
카메라 전신샷 복귀 시 전체 컬렉션 표시, 선택 화면에서는 소켓 1개만 유지한다는 답변까지 반영했다.

## 1. 현재 소스에서 확인한 구조

| 대상 | 현재 역할 | 개편 시 필요한 변화 |
| --- | --- | --- |
| TerPlayerController | 메뉴 스택 열기/닫기, UICamera 요청 생성·제거 | 메뉴 소유권 유지, 상세 화면의 Back과 메뉴 종료 분리 |
| TerInventoryScreen | CommonUI 메뉴, Esc/Back 즉시 Deactivate | 현재 UI 상태에 따라 상세 복귀 또는 메뉴 종료 |
| TerInventoryPlayerWidget | SocketLeaders 평면 배열, 리드라인 투영, 단일 소켓 선택 | 컬렉션/소켓 계층과 탐색·선택 상태 연결 |
| FTerInventorySocketLeader | 메시 소켓, 끝점, 수평 길이, 모듈 텍스트 | 컬렉션의 연결 위치와 개별 장착 위치 구분 |
| TerInventorySocketWidget | 클릭 선택, 정보 표시, 선택/롤백 BP 이벤트 | 컬렉션의 소켓 엔트리로 연결 가능 여부 검토 |
| TerInventoryBlueprintLibrary | 테스트 지급, 실제 보유 ItemInstance 목록 | 후보 목록 데이터 제공 경로 재사용 |

현재 CreateLeaderWidgets는 C++에서 Canvas 자식 ScaleBox와 소켓 위젯을 생성한다.
새 컬렉션 레이아웃에 이 래핑을 그대로 확장하지 않는다. 위젯 생성·부착·배치·크기와
UI 모드·선택 표시를 BP로 이관한다. C++은 기존 아이템 데이터 기능과 리드라인 알고리즘을
지원하며 UI 상태나 위젯들을 여러 C++ 클래스에서 분산 관리하지 않는다.
기존 래핑 제거는 새 배치 경로가 준비된 뒤 영향 검증과 함께 진행한다.

현재 위치 계산은 리드라인 끝점과 시작점의 좌우 관계에 따라 위젯 너비를 차감한다.
따라서 동일 끝점 X라도 목록 왼쪽이 달라질 수 있다. 새 경로는 컬렉션 Rect를 먼저
결정한 후 그 Rect에서 연결 지점을 얻는다. 리드라인으로 위젯 좌측 위치를 역산하지 않는다.

## 2. 데이터 분리

다음은 필요한 필드의 설계명이다. 별도의 거대한 장비 프레임워크를 먼저 만들지 않는다.
BP 편집용 구조체와 런타임 목록용 UObject가 필요할 때만 추가한다.

### SocketCollection

| 필드 | 의미 |
| --- | --- |
| CollectionId: FName | 배열 재정렬과 무관한 컬렉션 식별자 |
| DisplayName: FText | 머리/상체/손팔/다리발 표시 이름 |
| Array Order | 위아래 탐색 순서. 별도 중복 Order 필드 없이 배열 순서 사용 |
| LeaderMeshComponentName / LeaderSocketName | 컬렉션 대표 리드라인의 메시/소켓 |
| Sockets | 해당 컬렉션의 소켓 목록 |

공통 왼쪽 X와 컬렉션별 Y는 BP 레이아웃 설정이다. C++ 데이터 구조에 배치 책임을 넣지 않는다.

컬렉션 리드라인 소켓과 개별 장착 소켓은 목적이 다르다. 손팔 컬렉션의 대표 리드라인은
한 위치에 연결하고 내부 소켓은 왼손·오른손처럼 각각 다른 장착 위치를 가질 수 있다.

### Socket

| 필드 | 의미 |
| --- | --- |
| SocketId: FName | 장착 슬롯의 안정적인 식별자. 메시 소켓 이름과 구분 |
| DisplayName: FText | 왼손/오른손 등 UI 표시 이름 |
| MeshComponentName / MeshSocketName | 실제 장착 위치 및 향후 카메라 대상 |
| EquippedItem: TerItemInstance reference | 현재 장착 아이템. null은 빈 슬롯 |
| CameraProfileTag | 향후 UICamera 소켓 선택 요청에 사용할 태그 |

소켓은 아이템을 참조하고 소유하지 않는다. 인벤토리/장비 시스템이 인스턴스 수명과 장착
유효성을 관리한다. UI에서 장착물을 별도 생성하거나 보유 아이템을 복제하지 않는다.
정적인 BP 설정과 런타임 장착 참조는 같은 의미로 저장하지 않는다. BP는 슬롯 구성을 편집하고
실제 EquippedItem은 런타임 갱신 함수로 연결할 수 있어야 한다.

CommonListView에는 UObject 항목이 필요하다. 기존 ItemInstance 후보 목록 경로를 유지하고,
소켓 엔트리에는 컬렉션/슬롯 ID와 최신 슬롯 데이터를 담는 최소 항목 객체를 사용한다.
Tick마다 항목 객체를 새로 만들지 않는다.

## 3. 상태와 단일 소유자

WBP_InventoryScreen의 BP 그래프가 전체 UI 모드와 UI 선택 상태의 단일 소유자다.
하위 WBP는 클릭·포커스 이벤트를 전달하고 상위 BP가 상태 전환과 표시를 결정한다.
여러 C++ 클래스에 선택/가시성 관리자를 나눠 두거나 C++이 BP 표시 상태를 덮어쓰지 않는다.

| 상태 | 화면 | 입력 |
| --- | --- | --- |
| Closed | 인벤토리 없음 | Inventory 입력으로 열기 |
| Opening | 스크린 페이드 인, 컬렉션 화면 준비 | 중복 열기 무시, 닫기 요청 정리 |
| Collections | 전체 컬렉션과 리드라인, 전신샷 모드 | 컬렉션/소켓 탐색, 선택, 메뉴 닫기 |
| SocketSelection | 선택한 소켓 정보 1개와 아이템 선택 UI | 후보 선택, B/Esc로 Collections 복귀 |

Opening 완료는 BP 애니메이션 완료 콜백으로 전달한다. 소켓 선택/복귀 중 연출 여부는
필요한 전환 플래그로 관리하고, 카메라 완료를 기다려 UI가 영구 대기하지 않게 한다.
UI 선행 버전에서는 카메라 없는 상태로도 Collections/SocketSelection 전환이 완료된다.

탐색 상태와 확정 선택 상태를 분리한다.

- ActiveCollectionIndex: 현재 탐색 중인 컬렉션.
- 내부 소켓 탐색 인덱스: 컬렉션별로 보관하여 이동 후 돌아와도 해당 위치를 복원.
- SelectedCollectionId / SelectedSocketId: 실제 아이템 선택 화면의 대상.
- CandidateItem: 장착 후보. EquippedItem과 별개이며 선택만으로 장착 완료로 취급하지 않음.

UI 인덱스를 저장용 식별자로 사용하지 않는다. 컬렉션/소켓 목록 갱신 시 ID로 선택을
찾고, 삭제된 선택에 대해서는 상세 모드를 종료해 컬렉션 화면으로 안전하게 돌아간다.

## 4. 호출 계약 제안

| BP 함수/이벤트 제안명 | 책임 |
| --- | --- |
| SetSocketCollections | BP 목록 구성 반영, 항목 캐시/선택 재검증 |
| SetSocketEquippedItem | 기존 데이터 API를 호출하고 BP 표시 업데이트 |
| NavigateCollection / NavigateSocket | BP 탐색 인덱스 이동, 포커스 갱신 |
| SelectSocket(CollectionId, SocketId) | BP에서 단일 대상 확정과 UI 모드 전환 |
| RequestBack | BP에서 상세 복귀 또는 기존 메뉴 종료 API 호출 |
| OnInventoryPresentationChanged | 하위 WBP에 화면 모드와 선택 데이터 전달 |
| OnLeaderHideRequested | BP에서 간단한 블링크를 구동하고 C++ 선 불투명도에 전달 |
| OnCameraPresentationRequested | 기존 카메라 API에 태그와 메시 소켓 전달 |
| OnCandidateItemSelected | 실제 장착 시스템에 연결할 후보 선택 이벤트 |

함수명은 구현 전 기존 프로젝트 API와 중복을 확인해 확정한다. 기존 카메라 요청 API에
연결하며 별도 메시지 버스나 범용 카메라 시스템을 새로 만들지 않는다.

같은 소켓 재선택은 현재처럼 중복 연출을 실행하지 않는다. Collections에서 이전에 선택한
소켓을 다시 선택하는 것은 새로운 상세 진입이므로 허용한다. 단순 ID 동일성만 검사해
복귀 후 재진입까지 막지 않도록 UI 모드도 함께 판단한다.

## 5. BP 구성과 시각 책임

```text
WBP_InventoryScreen
└─ 기존 플레이어 패널
   ├─ BP 컬렉션 배치 영역
   │  └─ 컬렉션 WBP × 설정 개수
   │     └─ 소켓 목록 → 소켓 엔트리 WBP
   ├─ BP 선택 소켓 정보 영역
   └─ 기존 아이템 목록 영역
```

이는 논리적 역할이며 기존 Designer를 자동으로 재구성하라는 지시가 아니다.
선택 소켓 정보는 별도 BP 영역에서 같은 소켓 데이터를 표시하는 방식이 단순하다.
CommonListView가 가상화·재활용하는 엔트리를 떼어 다른 부모로 직접 옮기지 않는다.
외형상 선택한 소켓 1개가 남는 요구사항을 충족하면서 목록의 수명 규칙을 보존한다.

BP에서 페이드 인·컬렉션 가시성·선택 정보·리드라인 블링크를 편집한다.
비활성 컬렉션은 투명도만 0으로 만들지 않고 입력도 차단한다. UI 복귀 시 목록을
통째로 다시 생성해 선택과 스크롤 위치가 초기화되지 않게 한다.

위젯은 BP에서 제작하고 Designer 배치 또는 BP의 Create Widget/Add Child로 부착한다.
CommonListView의 엔트리 생성은 BP에서 지정한 클래스를 엔진이 관리한다.
프로젝트 C++에서 별도의 위젯 생성·부착·레이아웃 관리 경로를 추가하지 않는다.
SizeBox·ScaleBox·Canvas와 슬롯 위치/크기/정렬/패딩은 BP에서만 설정한다.

연출 구현 기준:

- 고정된 표시와 간단한 위젯 애니메이션: BP 애니메이션/그래프.
- 리드라인 같은 절차적 기하 계산: C++ 알고리즘, BP가 연결 대상과 표시 파라미터 지정.
- 조작 파라미터 4개 이상이며 변동성이 큰 연출(예: 스캔 인포): C++ 알고리즘을 사용할 수
  있으나 위젯은 BP에서 부착하고 파라미터·시작·중단·완료 연결도 BP에 노출.

복잡한 연출을 C++로 처리하더라도 UI 모드 전환과 레이아웃은 가져가지 않는다.

## 6. 리드라인과 좌표 계산

1. BP가 전체 플레이어 화면 기준 공통 LeftX와 컬렉션별 Y로 위젯을 배치한다.
2. BP가 배치한 위젯의 크기/연결 지점을 C++ 리드라인 계산에 전달한다.
3. C++이 대표 메시 소켓을 월드 → 플레이어 화면 좌표로 투영한다.
4. 선 계산에 필요한 화면 원점과 DPI 변환을 한 번만 적용한다.
5. 위젯 연결 지점과 시작점을 같은 좌표계로 맞춘 뒤 가상 선을 그린다.
6. 기존 재질의 몸체 내부 가림을 유지해 실제 보이는 선은 몸체 바깥부터 시작한다.

C++은 BP 레이아웃 결과를 읽어 선만 갱신한다. 위젯을 선에 맞추려고 슬롯 위치나 크기를
변경하지 않는다. 단순 블링크는 BP가 진행값/불투명도를 계산해 선 표시 API에 전달한다.

픽셀 좌표, DPI 보정된 Slate 좌표, 정규화 UV를 섞지 않는다. 0,0이 오른쪽 아래로
이동했던 과거 문제를 회귀 항목으로 둔다. 화면 크기·DPI·레이아웃 변경 시 끝점을 갱신하고
카메라/캐릭터 변화에는 투영 시작점을 갱신한다. 메시 탐색과 항목 생성은 매 Tick 반복하지 않는다.

기존 재질 MaxBodyLeaders=16 제약은 확인된 현재 제한이다. 컬렉션 수와 제한을 검증하고
초과 데이터를 조용히 누락하지 않는다. 이번 UI 구성에 16개 초과가 필요하다는 요구는 없다.

## 7. 입력과 카메라 연결

기존 TerUI 메뉴 스택과 Inventory 입력 매핑을 재사용한다. 키 문자열을 하드코딩해
입력 경로를 하나 더 만들지 않는다. B는 CommonUI Back, Esc는 같은 RequestBack으로 모은다.
Inventory 토글은 기존 전체 메뉴 닫기 의미를 유지하는 방안이며 상세 Back과 구분한다.

현재 NativeOnPreviewKeyDown은 Esc를 직접 Deactivate하므로 반드시 변경 대상이다.
NativeOnHandleBackAction과 Esc는 BP RequestBack에 전달하도록 통일한다.
C++은 키 입력을 전달하고 소비할 수 있지만 현재 UI 모드를 보고 가시성을 직접 변경하지 않는다.
중복 입력과 키 반복으로 상세 복귀 직후 인벤토리까지 닫히지 않게 소비 경로를 검증한다.

현재 컨트롤러는 InventoryCameraProfile로 UICamera 요청을 Push하고 닫을 때 제거한다.
이를 유지하면서 UI 모드 전환에서 기존 요청의 태그 변경/요청 수명 관리 경로에 연결한다.
전신샷 태그와 소켓별 태그는 BP에서 지정하며 프로필 이름으로 모드를 역추측하지 않는다.
카메라 포커스/시퀀스 구현은 후속 단계다.

## 8. 연출 중단과 정리

새 모드로 전환하면 이전 블링크/페이드의 타이머·완료 구독을 중단하거나 전환 세대로
무효화한다. 둘 다 도입하지 말고 기존 코드 패턴에 맞는 최소 방법을 선택한다.
예: 선택 → 즉시 Back 뒤 이전 리드라인 숨김 완료 콜백이 Collections의 선을 지우면 안 된다.

메뉴 종료 시 선택 연출과 구독을 정리하고 카메라 요청·아웃라인 상태를 기존 경로로 복구한다.
목록 크기나 애니메이션 기본값을 C++에서 다시 덮어쓰지 않는다.

## 9. 구현 순서

데이터/상태 → BP 컬렉션 목록 → 화면 고정 배치/리드라인 → 상세 선택/Back → BP 연출 →
UI 회귀 검증 순서로 진행한다. 소켓 카메라 실구현과 장착 시스템 통합은 그 이후다.

각 단계의 완료 기준은 [개발 진행도](03_Development_Progress.ko.md)에 기록한다.

## 10. P1/P2 실제 구현 기록

### C++ 데이터 전용 구현

TerInventorySocketData.h:
- ETerInventoryPresentation: BP 화면 모드 값. C++ 상태 관리자는 없음.
- FTerInventorySocketDefinition / FTerInventorySocketCollectionDefinition: BP 편집용 슬롯/컬렉션 설정.
- UTerInventorySocketConfiguration: Collections 설정 에셋.
- UTerInventorySocketCollectionItem / UTerInventorySocketItem: ListView용 런타임 UObject 데이터.
  CollectionId, CollectionIndex, SocketIndex, Definition, EquippedItem을 제공한다.

TerInventoryBlueprintLibrary::CreateSocketCollectionItems는 설정을 런타임 항목으로 만든다.
Owner/Configuration이 유효하지 않으면 빈 배열을 반환한다. None/중복 컬렉션 ID와 컬렉션
내부의 None/중복 소켓 ID는 경고 후 제외하고, 결과 배열 기준 인덱스를 부여한다.
아이템이 없는 슬롯은 제거하지 않는다. TEST 연결이 켜졌을 때만 보유 ItemInstance 중
TESTItemDefinition과 같은 정의의 인스턴스를 참조한다. Shipping에서는 이 TEST 연결을 생략한다.
위젯 생성·부착·레이아웃 변경은 이 함수에 없다. SocketItem.GetDisplayText는 데이터 표시 문자열이다.

### WBP_InventoryScreen — UI 상태의 단일 소유자

멤버: UseTESTSocketCollections, SocketConfiguration, SocketCollections, SocketLists,
SelectedSocket, ActiveCollectionIndex, ActiveSocketIndex, SocketFocusIndices,
CandidateItem, Presentation. SocketFocusIndices는 CollectionId → 마지막 소켓 인덱스 Map이다.

BP_OnActivated → SocketLists/SocketFocusIndices Clear, 선택/후보 null, 탐색 인덱스 -1,
정보 텍스트 초기화 → TEST 분기 → TEST 정의 3종 최소 수량 지급 → CreateSocketCollectionItems →
SocketCollections 보관 → 컬렉션 OnEntryInitialized 바인딩 → Set List Items →
Presentation=Collections → TEST 패널 표시 → 기존 아이템 목록 클릭 바인딩.

초기화 기준은 Construct가 아니라 매번 열릴 때 호출되는 BP_OnActivated다. CommonUI가
같은 스크린을 재사용하므로 Construct만으로 선택·목록 참조 초기화를 보장할 수 없었다.
반복 바인딩은 엔진의 AddDelegate 중복 방지 경로를 사용하고 목록 참조는 활성화마다 비운다.

RegisterCollectionEntry는 새 컬렉션 WBP의 SocketList.OnItemClicked를 스크린의
SelectInventorySocket 함수로 연결한다. 내부 목록 참조는 SocketLists에 AddUnique로 보관한다.
행 위젯 자체를 중앙에서 생성하거나 다른 부모로 옮기지 않는다.

SelectInventorySocket은 타입과 화면 소유 목록 포함 여부를 검사한다. 같은 항목은 무시한다.
SelectedSocket/탐색 인덱스/기억 Map/Presentation=SocketSelection을 갱신하고 각 소켓 목록의
선택을 지운 뒤 해당 항목을 가진 목록에서만 선택을 설정한다. 선택 정보 텍스트도 갱신한다.
P1/P2 디버그 화면은 목록을 계속 표시한다. SocketSelection 모드의 실제 가시성/Back 동작은 P4다.

NavigateCollection과 NavigateSocket은 BP 정수 연산·범위 검사·Clamp·Map으로 구성했다.
탐색은 끝에서 멈추고 확정 선택을 바꾸지 않는다. 컬렉션 이동 시 마지막 소켓 인덱스를 복원한다.
패드 입력과 Slate 포커스 연결은 아직 하지 않았다.

SetSocketEquippedItem은 유효한 슬롯 참조의 EquippedItem을 BP에서 설정하고
RefreshSocketCollections를 호출한다. 이 API는 이 화면에서 받은 슬롯에 사용한다.
RefreshSocketCollections는 내부 목록 RegenerateAllEntries와 선택 정보 텍스트 갱신을 한다.
SelectInventoryCandidate는 실제 ItemInstance를 CandidateItem에 저장하며 장착 참조를 바꾸지 않는다.

### 하위 WBP

WBP_InventoryCollectionWidget: UserWidget + UserObjectListEntry.
OnListItemObjectSet → CollectionItem Cast → CollectionTitle.SetText → SocketList.SetListItems.
Overlay/VerticalBox/SizeBox와 목록 배치는 저장된 Designer 계층에만 존재한다.

WBP_InventorySocketEntry: 기존 모듈 행 디자인을 복제한 UserWidget + UserObjectListEntry.
OnListItemObjectSet → SocketItem Cast → GetDisplayText → 기존 텍스트 SetText.
BP_OnItemSelectionChanged에서 선택 시 불투명도 1, 미선택 시 0.65를 적용한다.
이 BP는 별도의 선택 상태를 소유하지 않고 엔진 목록의 선택 결과만 표시한다.
항목 배정 시에도 IsListItemSelected로 초기 표시를 갱신한다. 변경 이벤트에서는 전달된
bIsSelected를 사용한다. 이벤트의 MemberParent는 직접 구현한 UserObjectListEntry로 지정한다.
상위 UserListEntry를 참조한 이벤트는 도구의 붙여넣기 경로에서 Custom Event로 변환돼
엔진에서 호출되지 않았다. 실제 노드 클래스와 런타임 클릭으로 수정 여부를 확인했다.

### TEST 연결과 이관 경계

TEST 에셋 4개는 SocketCollections/TEST 폴더에 있다. 모든 컬렉션 ID/소켓 ID/표시 이름에
TEST를 포함한다. 기존 정의 에셋은 수정하지 않고 TEST 정의를 복제했다.
WBP_InventoryPlayerWidget의 기존 테스트 지급 Make Array만 새 TEST 정의 3종으로 교체했다.
기존 보유 아이템은 지우지 않는다. 원래 지급되어 있던 test 항목이 함께 보일 수 있다.

기존 TerInventoryPlayerWidget의 C++ 래핑 경로는 이 단계에서 변경하지 않았다.
새 컬렉션 UI는 그 경로를 사용하지 않는다. 이전 리드라인/래핑을 새 BP 배치 경로로 바꾸는
작업은 P3에 남긴다. 상세 화면 표시·Back 입력·연출·카메라는 P4 이후다.

재실행 가능한 PIE TEST: Content/Python/test_inventory_socket_collections_TEST.py.
인벤토리를 연 뒤 목록 생성이 끝난 프레임에서 실행한다. 같은 프레임에서 열기와 실행을
연달아 하면 가상화 목록이 아직 생성되지 않아 준비 상태 assert가 실패할 수 있다.

## 11. P3/P4 실제 구현 — BP 배치와 상세 전환

### 리드라인 알고리즘의 책임 축소

TerInventoryPlayerWidget에서 SocketLeaders/SocketWidgetClass/WidgetHeight/Gap,
Canvas 자동 생성, CreateWidget, ScaleBox 래핑, 슬롯 위치·크기 쓰기와 소켓 선택 분산 관리를 제거했다.
이 클래스는 아웃라인 및 BP 위젯 지점으로의 선 계산만 담당한다.
기존 TerInventorySocketWidget의 SelectionOwner 연결도 제거했다. 기존 정보 WBP 부모는
호환용으로 남아 있으나 새 컬렉션 선택 흐름에서는 사용하지 않는다.

RegisterCollectionLeader(Collection, ConnectionWidget): 약한 참조만 보관한다.
동일 위젯 재등록은 컬렉션 참조를 교체하며 Collection=null은 해당 연결을 해제한다.
ClearCollectionLeaders는 참조와 현재 머티리얼의 선 개수를 비운다.
최대 16개 선. 투영 실패/없는 소켓/0 크기 Geometry/유효하지 않은 참조는 해당 선을 생략한다.

매 Tick: GetPlayerScreenWidgetGeometry → ConnectionWidget의 Slate 절대 좌표를
플레이어 화면의 로컬 좌표로 변환 → 화면 로컬 크기로 나눠 UV 산출 → 셰이더에 전달.
소켓 투영은 bPlayerViewportRelative=true를 사용한다. 별도 DPI 나눗셈이나 창 원점을 더하지 않는다.
끝점은 행 왼쪽 상단, 수평 구간은 행 너비와 소켓까지의 가로 거리 중 작은 값으로 계산한다.
실루엣 내부 가상 선 마스킹과 아웃라인/스텐실 저장·복원은 기존 머티리얼 경로를 유지한다.

### Designer와 ListView 수명

Screen Designer에 SocketCollectionsCanvas를 배치하고 기존 컬렉션 패널을 앵커 열로 옮겼다.
SelectedSocketText는 BP의 SelectedSocketPanel(Border) 안으로 이동했다.
소켓 행의 고정 너비를 제거해 부모 목록 너비를 따른다. 모든 배치 변경은 저장된 BP 소스에만 있다.

OnEntryInitialized → RegisterCollectionEntry:
기존 내부 목록 클릭 바인딩/SocketLists AddUnique → 컬렉션 타입 검사 →
PlayerPanel.RegisterCollectionLeader(Item, Widget) → 선택 항목이 내부 목록에 있으면 선택 표시 복구.
OnEntryReleased → UnregisterCollectionEntry:
해당 내부 목록을 SocketLists에서 제거 → RegisterCollectionLeader(null, Widget).
가상화 행이 재사용되어도 이전 데이터의 선이나 목록 참조를 남기지 않는다.
활성화 시작과 비활성화 때도 연결을 비운다.

### BP 화면 모드와 입력

ApplyInventoryPresentation은 Presentation==SocketSelection 여부로 분기한다.
- 상세: 컬렉션 패널 Hidden(행 배치 유지), 선택 정보 표시, 후보 목록 Visible, 선 불투명도 0.
- 컬렉션: 컬렉션 표시, 선택 정보 Collapsed, 후보 목록 Collapsed, 선 불투명도 1.

SelectInventorySocket의 기존 소유 목록 검증/단일 선택/기억 Map은 유지한다.
동일 항목 무시는 현재 SocketSelection일 때만 적용한다. Back 뒤 동일 항목 재진입을 허용한다.
정상 진입 시 CandidateItem을 비우고 선택 표시 갱신 후 ApplyInventoryPresentation을 호출한다.
소켓 Definition.CameraProfileTag를 Controller.SetInventoryCameraProfile에 전달한다.
빈 태그는 전신 프로필을 유지하며 카메라 연결 실패가 UI 전환을 막지 않는다.

TerInventoryScreen.RequestInventoryBack는 BlueprintNativeEvent로 입력만 전달한다.
NativeOnHandleBackAction과 Esc/게임패드 B → RequestInventoryBack.
Inventory 토글 키 → 전체 DeactivateWidget. 반복 키 입력은 무시한다.
스크린 BP override: 상세이면 ReturnToSocketCollections, 그 외에는 DeactivateWidget.
미구현 파생 BP의 기본 NativeEvent 동작은 기존처럼 전체 메뉴 종료다.

ReturnToSocketCollections: Presentation=Collections → 기존 카메라 요청의 기본 전신 태그 복원 →
ApplyInventoryPresentation. 선택 데이터와 포커스 기억은 지우지 않는다.
Controller.SetInventoryCameraProfile은 이미 존재하는 인벤토리 요청 핸들의 태그만 수정한다.
별도 카메라 요청/모드 상태를 만들지 않으며 실제 포커스/시퀀스는 구현하지 않았다.

BP_OnDeactivated는 Closed 기록과 연결 정리를 한다. BP_OnActivated는 기존 선택/후보/기억
초기화 후 Collections로 돌아온다. TEST 분기가 false여도 설정된 컬렉션 데이터와 UI는 초기화한다.

Python 검증에서 BlueprintNativeEvent를 호출할 때는 call_method('RequestInventoryBack', ())를 쓴다.
Python의 native descriptor 직접 호출은 BP override 대신 native 구현으로 진입할 수 있어
실제 입력과 결과가 달랐다. Esc/B 입력 주입으로 실제 C++→BP 전달을 별도 확인했다.

P5 대기: 페이드/선 블링크/복귀 애니메이션. 현재 P4 가시성 전환은 즉시 적용한다.
실제 장착, 카메라 포커스/시퀀스, 패드 컬렉션 탐색 입력은 별도 후속 범위다.

## 12. 사용자 정정 — 가로 아이콘과 선택 소켓 자체 확장

11절의 최초 UI 해석을 교체했다. 소켓 데이터 배열 자체는 유지하되 세로 텍스트 행으로
표현하지 않는다. Collection.SocketList는 Horizontal이며 WBP_InventorySocketIconEntry를 사용한다.
새 엔트리는 기존 PlayerSocket WBP의 Designer/애니메이션을 복제하고 UserWidget +
UserObjectListEntry로 구성했다. 원본의 native 선택 처리와는 연결하지 않는다.

IconEntry.OnListItemObjectSet: SocketData 보관 → ResetSocketPresentation → 헤더 슬롯 이름/툴팁 갱신.
Reset은 BP에서 애니메이션 중단, Expanded=false, 헤더 폭 128, 이름/정보 숨김, 배경 배율 초기화를 한다.
SetSocketExpanded는 이전 Expanded와 값이 달라질 때만 실행한다. true이면 헤더 폭 500,
이름/정보 표시와 기존 WGA_Selected 재생. false이면 Reset. Expanded는 로컬 연출 상태이며
선택의 소유자는 여전히 Screen.SelectedSocket이다.

Collection.ApplyCollectionPresentation(SelectedSlot, Detail)은 표시 입력을 캐시한다.
축소 목록 높이는 76, 상세 목록 높이는 540이며 Detail에서 그룹 제목을 숨긴다.
현재 생성된 내부 엔트리와 OnEntryInitialized 모두 ApplySocketEntry를 통한다.
상세이면 선택 데이터와 일치하는 엔트리만 표시/확장하며, 나머지는 Collapsed 처리한다.
목록이 행을 재사용해도 오래된 Expanded 상태가 새 소켓으로 전달되지 않는다.

Screen.ApplyInventoryPresentation:
- Collections: 전체 SocketCollections를 외부 목록에 공급, 후보 숨김, 리드라인 불투명도 1.
- SocketSelection: 선택 소켓의 CollectionIndex에 해당하는 컬렉션 하나만 외부 목록에 공급,
  후보 표시, 리드라인 불투명도 0. 선택 컬렉션 안에서도 선택 소켓 하나만 확장해 표시한다.
- 기존 SelectedSocketPanel은 두 모드 모두 Collapsed이며 상세 시각 요소로 사용하지 않는다.
  SelectedSocketText는 기존 정보 갱신/검증 API 호환용으로만 남아 있다.
- 외부 목록 초기화/재사용과 즉시 전환 모두 Collection.ApplyCollectionPresentation을 호출한다.

슬롯/컬렉션 ID, 탐색 기억, 후보와 장착 분리, 기존 Back/카메라 태그 전달은 유지한다.
리드라인/스크린 C++과 원본 PlayerSocket WBP는 이번 정정에서 수정하지 않았다.
확장 WGA_Selected는 기존 사용자 BP 키를 유지한다. 복귀는 현재 축소 상태를 즉시 복원하며
WGA_Unselected를 포함한 복귀 연출의 추가 조율은 P5 범위다.

## 13. 실제 ItemInstance를 UI의 데이터 원본으로 사용

새 데이터 구조/Equipment 객체 없이 IconEntry.ItemInstance에 SocketData.EquippedItem의 실제
TerItemInstance를 저장한다. SocketData는 빈 소켓에도 필요한 위치/슬롯 ID의 데이터이며
별도 아이템 인스턴스가 아니다. 이름/설명/아이콘을 소켓 구조에 복제하지 않는다.

OnListItemObjectSet 마지막에 RefreshItemIcon을 실행한다.
이전 Soft Texture 요청을 빈 SetBrushFromSoftTexture로 취소하고 FallbackIconMaterial을 복구한 뒤,
실제 인스턴스가 있으면 Definition의 이름으로 헤더를 갱신한다. FindFragmentByClass(UI)와
IsValidSoftObjectReference를 통과한 아이콘만 SetBrushFromSoftTexture로 요청한다.
UImage의 스트리밍 수명 처리를 이용하여 가상화 행 재사용 시 과거 요청이 남지 않게 한다.

확장 시 RefreshItemInfo가 같은 인스턴스의 Definition 이름/설명 및 StackCount를
TerInventoryModuleInfoWidget.SetModuleInfo에 전달한다. 빈 참조는 EMPTY/빈 설명/빈 수량을 전달한다.
모든 접힌 아이콘에서 Scan Info 연출을 실행하지 않고 선택 확장 시에만 정보를 복호화한다.
기존 성능 데이터가 없으므로 임의 공격력/속도 값을 생성하지 않는다.

NativeOnInitialized는 현재 BP의 ModuleName/Description_1/Description_2를 데이터 대상 텍스트로
찾은 뒤 CacheRevealWidgets를 호출한다. BindWidgetOptional 이름과 기존 EnemyName/EnemyHP/
ShieldInfo 호환 경로는 유지한다. 위젯 생성이나 배치 변경은 추가하지 않았다.

TerItemInstance 클래스의 Definition/InstanceId/StackCount 및 기존 Equipment 시스템은 변경하지 않았다.
표시용 참조 갱신은 실제 장착/이동/소비/복제/저장 로직을 수행하지 않는다.

추가 확정: 향후 메시지 라우터로 인벤토리 데이터를 공급한다.
표시 입력은 IconEntry.SetItemInstance(InItemInstance)이며 실제 참조를 저장하고 RefreshItemIcon,
펼쳐진 상태면 RefreshItemInfo를 호출한다. 재입력은 표시를 갱신하며 확장 WGA를 재시작하지 않는다.
RefreshItemIcon/RefreshItemInfo는 ItemInstance만 읽고 소켓이나 InventoryManager를 조회하지 않는다.
OnListItemObjectSet의 소켓 어댑터만 SocketData.EquippedItem → SetItemInstance를 수행한다.
메시지 라우터/구독 수명/메시지 타입은 이번에 추가하지 않았다. 스크린의 최초 직접 조회와
TEST 어댑터는 후속 공급 경로 교체 대상이며 표시 함수의 계약과 구분한다.
## 14. 2026-10-15 — 표시 책임 정정: Player Overlay / 아이콘과 상세 분리

현재 구조는 이전 Canvas 및 IconEntry 내부 상세 확장 설계보다 우선한다.

Designer 소유권:

```text
InventoryScreen.InventoryRoot (Overlay)
  InventoryPanels
    PlayerPanel (WBP_InventoryPlayerWidget)
      PlayerLayers (Overlay)
        기존 Player UI
          SocketOverlay (Overlay)
            TESTSocketCollectionsPanel
              TESTCollectionContent
                TESTCollectionHeading
                SocketCollectionsList
                  WBP_InventoryCollectionWidget
                    SocketCollectionOverlay (Overlay)
                      SocketView (WidgetSwitcher)
                        [0] CollectionVerticalBox: Title + SocketList
                        [1] SocketDetail: WBP_InventoryPlayerSocketWidget
```

- Screen의 Canvas를 제거하고 기존 TEST 패널을 Player의 SocketOverlay로 이전했다.
- 기존 비표시 SelectedSocketPanel/SelectedSocketText도 Player로 옮겨 예전 데이터
  표시 API의 호환 참조만 유지한다. 상세 표시에는 사용하지 않는다.
- Screen의 관련 getter는 PlayerPanel을 Target으로 하는 외부 BP getter로 변경했다.
  Screen 데이터·상태·Back·카메라 요청 흐름은 유지했다.
- 사용자 수정으로 비어 있던 Collection/IconEntry EventGraph를 연결했다.
  원본 작은 아이콘 Designer와 원본 소켓 상세 Designer/애니메이션은 유지한다.
- Collection.OnListItemObjectSet은 그룹 제목/소켓 배열을 기존 ListView에 공급하고
  전환기를 목록 상태로 초기화한다. Screen.RegisterCollectionEntry가 현재 상태를 적용한다.
- ApplyCollectionPresentation(SelectedSlot, Detail)은 유효 슬롯 + Detail일 때
  SocketView=1 → SocketDetail.SetItemInstance(SelectedSlot.EquippedItem)
  → ShowModuleInfo를 호출한다. 그 외에는 HideModuleInfo → SocketView=0이다.
- 같은 소켓 상세 재요청은 Screen에서 차단하고, Native 소켓 선택 상태도 중복 재생을 막는다.
- IconEntry는 Slot → 실제 ItemInstance 어댑터만 갖고 SetItemInstance에서 아이콘을 표시한다.
- SocketDetail.SetItemInstance는 Definition 이름/설명, 인스턴스 수량, UI Fragment 아이콘을
  표시한다. null이면 EMPTY와 빈 설명/수량, 기본 아이콘으로 이전 표시를 정리한다.
- C++ 수정 없음. 위젯 생성·전환기·패딩·크기·애니메이션은 모두 저장된 BP에 존재한다.

기존 Python 회귀의 레이아웃 접근도 Screen 직접 참조에서 PlayerPanel 참조로 변경했다.
리드라인 끝점은 새 Player BP의 실제 컬렉션 Geometry를 따라가며 고정 3% X는 폐기했다.


## 2026-10-19 — 삭제된 테스트 컨트롤의 BP 의존성 제거

관측: WBP_InventoryScreen 컴파일 오류에서 플레이어 패널에 TESTSocketCollectionsPanel, SelectedSocketText, SelectedSocketPanel이 없다고 보고하며 ApplyInventoryPresentation의 SetVisibility에서 런타임 None 접근이 발생했다. 사용자가 Designer에서 삭제한 컨트롤을 Screen EventGraph, ApplyInventoryPresentation, SelectInventorySocket, RefreshSocketCollections가 계속 참조한 것이 원인이다.

수정: 존재하지 않는 컨트롤 getter 5개와 해당 컨트롤만 갱신하던 SetText/SetVisibility 5개를 삭제했다. 중간 실행선 4곳을 다음 유효 단계로 연결했다. 초기화의 CollectionsMode → BindCandidates, ResetSlot → TESTBranch, 표시 전환의 함수 진입 → Branch, 소켓 선택의 ForEach Completed → ApplySelection이다. Refresh의 선택 텍스트 갱신은 끝 노드여서 후속 연결이 없다. SocketLayoutOwner 및 선택/목록 보조 노드는 정리 대상에서 제외했다.

초기 휴리스틱 보조 노드 정리안은 자동 승인 검토에서 거절되었다. 실제 적용은 직접적인 삭제 컨트롤 참조만으로 범위를 축소했다. 사용자 미저장 Screen 그래프 11개도 변경 전 T3D/JSON으로 Saved/InventoryDeletedTESTSocketCleanup에 백업했다. C++·위젯 계층·레이아웃은 수정하지 않는다.
