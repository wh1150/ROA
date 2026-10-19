# 인벤토리 소켓 컬렉션 개편 — 요구사항과 인수인계

작성: 2026-10-15
상태: P1~P4 및 아이콘→상세 전환 구현·검증 완료. 현재 배치/사용법은 13절 기준.

이 문서는 소켓 컬렉션 개편의 최신 요구사항이다. 상위 폴더의 문서는 이전 개발 이력이며,
입력·표시 동작이 충돌하면 이 문서를 우선한다. 아래 전체 흐름 중 P3 이후는 목표 동작이며
현재 테스트 화면은 컬렉션/소켓 목록과 선택 데이터 확인용이다.

## 1. 개발 목적과 범위

플레이어 신체의 장착 위치를 컬렉션으로 묶고, 컬렉션의 소켓을 선택해 해당 위치에 장착할
아이템을 고르는 인벤토리 UI를 만든다. 마우스와 향후 게임패드가 같은 선택 상태를 사용한다.

이번 개발 대상은 UI의 상태 전환, 컬렉션/소켓 데이터 연결, 목록 선택, 리드라인 표시,
페이드·블링크 연출이다. 카메라는 현재 UICamera의 태그 호출 방식을 유지하며 호출 지점과
전달 데이터만 준비한다. 실제 소켓 포커스 계산, 시퀀스 제작, 장착 판정·능력치·저장 연동은
이번 UI 선행 개발 범위에 포함하지 않는다.

기존 게임 일시정지 제거 결정은 유지한다. 위젯은 WBP로 제작하고 Designer 또는 BP 그래프에서
생성·부착한다. UI 구성과 표시 상태를 여러 C++ 클래스에 분산 관리하지 않는다.

### BP/C++ 책임 경계 — 필수 규칙

- 위젯 생성·부착·계층·배치·크기·정렬·패딩·가시성과 UI 상태 전환은 BP에서 관리한다.
- SizeBox·ScaleBox·Canvas 등 레이아웃은 전적으로 BP 책임이다. C++에서 생성·래핑·
  부착하거나 슬롯 크기·위치를 덮어쓰지 않는다.
- 고정된 표시와 위젯 애니메이션으로 간단히 처리 가능한 페이드·선택·복귀 연출은 BP로 구현한다.
- 리드라인 투영·경로 계산·절차적 그리기처럼 알고리즘이 필요한 부분은 C++로 처리한다.
  C++이 선을 계산하더라도 연결 대상 위젯의 배치는 BP가 결정한다.
- 스캔 인포처럼 조작 파라미터가 4개 이상이고 애니메이션 변동성이 큰 경우에는 C++로
  연출 알고리즘을 구성할 수 있다. 조절 파라미터와 시작·중단 API를 BP에 노출하고,
  표시할 위젯은 BP에서 제작·부착한다. 파라미터 수만으로 자동 이관하지 않는다.
- 아이템·장착 데이터 등 기존 C++ 기능은 BP에서 호출한다. 데이터 지원이 C++ UI 구성이나
  레이아웃 제어를 허용한다는 뜻은 아니다.

## 2. 용어와 계층

사용자가 말한 소켓 그룹과 소켓 컬렉션은 같은 개념이다. 문서에서는 소켓 컬렉션으로 통일한다.

```text
플레이어 인벤토리
├─ 컬렉션 0: 머리
│  ├─ 소켓 0
│  └─ 소켓 1
├─ 컬렉션 1: 상체
├─ 컬렉션 2: 손팔
│  ├─ 소켓 0: 왼손
│  └─ 소켓 1: 오른손
└─ 컬렉션 3: 다리발
```

컬렉션은 여러 소켓을 하나의 목록으로 묶은 단위다. 컬렉션마다 목록 안에서 소켓 1개를
선택할 수 있으며, 실제 아이템 선택 화면의 대상은 전체에서 소켓 1개다.
‘머리의 두 번째 소켓’, ‘손팔의 첫 번째 소켓’처럼 컬렉션과 내부 소켓을 나눠 식별한다.
화면 설명의 첫 번째는 코드 인덱스 0에 해당한다.

소켓에는 메시 소켓 위치와 현재 장착 아이템 인스턴스가 연결된다.
메시 소켓 이름은 공간상의 위치이고, 아이템 인스턴스는 장착물의 실제 데이터다.
빈 소켓도 유효한 선택 대상이며, 아이템이 없다고 소켓 자체를 삭제하지 않는다.

## 3. 사용자 흐름

### 인벤토리 진입

1. 기존 Inventory 입력으로 화면을 연다.
2. 인벤토리 스크린을 페이드 인한다.
3. 전신샷에 모든 소켓 컬렉션을 표시한다.
4. 각 컬렉션은 지정한 메시 소켓에서 시작하는 가상 리드라인과 연결된다.
5. 컬렉션의 위치는 화면 해상도 기준 고정 위치다. 카메라가 움직여도 UI 끝점은 몸을 따라가지 않는다.

### 소켓 선택과 아이템 선택

1. 컬렉션 목록에서 소켓 하나를 선택한다.
2. 선택한 메시 소켓의 카메라 연출을 요청할 수 있는 태그 호출 지점을 통과한다.
3. 컬렉션 리드라인은 블링크하며 사라진다.
4. 모든 컬렉션 목록과 다른 소켓을 숨긴다. 같은 컬렉션의 다른 소켓도 남기지 않는다.
5. 선택한 소켓 위젯 1개만 정보 역할로 유지하고, 인벤토리에서 장착할 아이템을 선택할 수 있다.

UI가 숨겨져도 컬렉션·소켓 데이터와 선택 대상은 유지한다. 선택한 소켓을 보존하기 위해
원본 목록을 파괴하거나 아이템 인스턴스를 복제하지 않는다.

### B/Esc로 돌아가기

1. 소켓 선택 화면의 B/Esc는 인벤토리를 닫는 대신 컬렉션 화면으로 돌아간다.
2. 카메라는 전신샷으로 복귀한다.
3. 전신샷 상태에서는 모든 소켓 컬렉션이 반드시 보인다.
4. 선택했던 소켓의 선택 표시와 목록 포커스는 유지하고, 나머지 컬렉션들을 다시 표시한다.
5. 컬렉션 화면에서 다시 B/Esc를 누르면 기존 메뉴 종료 경로로 인벤토리를 닫는다.

카메라 전신샷 + 선택한 소켓만 보이는 상태는 허용하지 않는다.
카메라 포커스/시퀀스가 아직 없어도 UI 단독으로 위 흐름을 검증할 수 있어야 한다.

## 4. 화면과 좌표 계약

| 요소 | 위치 기준 | 움직이는 부분 |
| --- | --- | --- |
| 컬렉션 목록 | 전체 플레이어 화면의 고정 위치 | 해상도·DPI 변경에 따른 배치 갱신 |
| 컬렉션 왼쪽 변 | 공통 X 기준 | 리드라인 방향에 따라 옮기지 않음 |
| 리드라인의 가상 시작점 | 지정한 메시 소켓의 화면 투영 위치 | 캐릭터와 카메라를 따라 갱신 |
| 리드라인 끝점 | 컬렉션 위젯의 연결 지점 | 컬렉션 배치와 일치 |
| 선택한 소켓 정보 | BP에 정의한 선택 화면 배치 | 별도 배치 연출은 BP에서 편집 |

공통 X와 컬렉션별 Y로 목록들의 좌측 끝을 정렬한다. 리드라인의 길이나 좌우 방향을
위젯 배치 기준으로 사용하지 않는다. 메시 소켓이 잘못 지정돼도 컬렉션 목록은 표시하고,
해당 리드라인만 숨겨 설정 문제를 진단할 수 있게 한다.

현재 몸체 아웃라인과 몸 내부 리드라인 가림 의도는 유지한다. 새 아웃라인 디자인이나
추가 보더를 이번 개편에 임의로 넣지 않는다.

## 5. BP에서 수정할 항목

| 영역 | 편집 항목 |
| --- | --- |
| 컬렉션 데이터 | ID, 표시 이름, 순서, 연결 메시/소켓, 내부 소켓 목록 |
| 소켓 데이터 | ID, 표시 이름, 메시/소켓, 현재 장착 아이템 인스턴스 |
| BP 레이아웃 | 공통 왼쪽 X, 컬렉션별 Y, 목록 크기와 리드라인 연결 지점 |
| UI 클래스 | 컬렉션 목록 WBP, 소켓 엔트리 WBP, 선택 소켓 정보 WBP |
| 연출 | 스크린 페이드 인, 리드라인 블링크, 컬렉션 숨김·재표시 |
| 카메라 연결 | 전신샷 태그, 소켓별 요청 태그와 대상 메시 소켓 |

P1/P2에서 확정한 실제 속성·함수는 아래 사용법과 구현 명세의 구현 기록을 참고한다.
기존 소켓 정보 위젯과 목록 엔트리 디자인은 재사용 가능성을 먼저 확인한다.

## 6. 향후 게임패드 탐색

컬렉션 순서를 머리 → 상체 → 손팔 → 다리발로 설정할 수 있게 한다.
컬렉션 탐색 인덱스와 컬렉션 내부 소켓 탐색 인덱스를 별도로 관리한다.
패드의 상하 이동은 컬렉션 간 이동을 위한 요구사항으로 남긴다. 내부 소켓의 방향키 배치,
끝에서 순환할지 여부는 별도 입력 설계 때 확정한다. 이번에는 탐색 함수와 상태만 준비한다.

탐색 포커스 이동과 소켓 선택 확정은 구분한다. 포커스만 옮겼을 때 아이템 선택 화면으로
진입하거나 카메라 요청을 반복하지 않는다.

## 7. 완료 판정

- 열기 시 페이드 인 후 전신샷과 모든 컬렉션이 보인다.
- 다른 해상도/DPI에서도 컬렉션의 왼쪽 변과 리드라인 연결 지점이 맞는다.
- 머리의 소켓 1과 손팔의 소켓 0을 구분해 선택할 수 있다.
- 선택 시 리드라인은 블링크 후 사라지고 선택 소켓 1개만 남는다.
- 선택 대상 아이템 인스턴스와 후보 아이템 목록을 서로 혼동하지 않는다.
- B/Esc 복귀 시 전신샷과 전체 컬렉션이 함께 복원되고 기존 선택 표시가 유지된다.
- 빠른 선택·뒤로가기·닫기 후 이전 연출 콜백이 UI를 다시 숨기지 않는다.
- 카메라 포커스 미구현 상태에서도 UI 흐름을 테스트할 수 있다.

## 8. 후속 구현 전에 정할 세부값

다음은 확정된 요구사항이 아니다. 구현 단계에서 BP 기본값/구성을 정하며 핵심 흐름을 바꾸지 않는다.

- 컬렉션별 실제 소켓 이름, 컬렉션 리드라인의 대표 메시 소켓.
- 페이드 인 시간, 리드라인 블링크 횟수·간격, 목록 숨김·재표시 연출.
- 선택 소켓 정보창의 정확한 위치와 현재 목록 행 디자인 재사용 방법.
- 아이템 후보 필터 기준과 선택 확정 후 실제 장착 연동 시점.
- 카메라 전환 중 UI 교체 시점. 최종 전신샷과 전체 컬렉션 동기화는 필수다.

관련 문서: [구현 설계](02_AI_Implementation_Spec.ko.md),
[개발 단계와 검증](03_Development_Progress.ko.md).

## 9. P1/P2 당시 테스트 사용법 — TEST 데이터

1. L_HUDTest PIE에서 기존 Inventory 입력(I)으로 인벤토리를 연다.
2. 왼쪽 TEST SOCKET COLLECTIONS - P1/P2 패널에서 컬렉션별 소켓을 선택한다.
3. 선택한 소켓 이름과 아이템/EMPTY가 상단에 표시된다. 전체 목록에서 선택은 1개다.
4. 오른쪽 실제 보유 아이템 목록의 TEST 아이템을 누르면 CandidateItem이 갱신된다.
   이 동작은 실제 장착을 수행하지 않는다.

테스트 에셋 위치: /Game/Ter/UI/FrontEnd/Inventory/SocketCollections/TEST.

| 에셋 | 용도 |
| --- | --- |
| DA_TEST_InventorySocketCollections | TEST HEAD/TORSO/ARMS/LEGS, 컬렉션별 소켓 2개 |
| DA_TEST_Inventory_HeadModule | 테스트 아이템 정의와 실제 지급 인스턴스 |
| DA_TEST_Inventory_ArmModule | 테스트 아이템 정의와 실제 지급 인스턴스 |
| DA_TEST_Inventory_LegModule | 테스트 아이템 정의와 실제 지급 인스턴스 |

각 컬렉션의 첫 소켓은 TEST 아이템 연결 예시, 두 번째는 EMPTY 예시다. 데이터 에셋의
TEST Item Definition은 보유 인스턴스를 표시용으로 연결하며 장비 시스템을 변경하지 않는다.
메시 소켓/본 이름은 테스트 설정이다. 실제 플레이어 메시와의 위치 연결 검증은 P3에서 한다.

WBP_InventoryScreen Class Defaults의 Inventory > TEST > Use TEST Socket Collections로
테스트 패널과 그 초기화 경로를 끈다. Inventory > Sockets > Socket Configuration에서
컬렉션 구성 에셋을 지정한다. 기존 플레이어 아이템 테스트 지급은 WBP_InventoryPlayerWidget의
Use Test Inventory Items로 별도 제어한다. 완전히 끄려면 두 테스트 토글을 모두 끈다.

BP에서 사용할 함수:

- SelectInventorySocket(Item): 실제 이 화면의 소켓 항목 선택. null/다른 타입/외부 항목은 무시.
- NavigateCollection(Direction), NavigateSocket(Direction): 탐색 인덱스만 변경한다.
  -1/+1로 이동하며 끝에서는 멈춘다. 확정 선택이나 카메라 전환은 실행하지 않는다.
  실제 게임패드 키 연결과 Slate 포커스 연결은 후속 작업이다.
- SetSocketEquippedItem(Slot, Item): 표시용 장착 참조를 갱신한다. Item=null이면 EMPTY.
  실제 장착 가능 여부·권한 검사·장비 반영을 대신하지 않는다.
- RefreshSocketCollections(): 데이터 직접 갱신 후 목록 행과 선택 정보 표시를 갱신한다.

위젯 레이아웃은 WBP_InventoryScreen의 TESTSocketCollectionsPanel,
WBP_InventoryCollectionWidget, WBP_InventorySocketEntry의 Designer에서 편집한다.
기존 소켓 리드라인 UI는 아직 남아 있으며 P3에서 새 컬렉션 배치 경로로 이관한다.
선택 후 목록 숨김, Back 복귀, 카메라 포커스, 페이드/블링크는 아직 적용하지 않았다.

전체 메뉴를 닫고 다시 열면 선택과 탐색 기억을 초기화한다. CommonUI의 화면 재사용에도
BP On Activated에서 초기화하므로 이전 슬롯이나 중복 목록 참조가 남지 않는다.
향후 상세 Back으로 컬렉션에 돌아올 때 선택을 유지하는 동작은 메뉴 재열기와 구분한다.

## 10. P3/P4 사용법과 BP 설정 위치

현재 화면은 다음 순서로 동작한다.

1. I로 열면 전체 TEST 소켓 컬렉션과 플레이어 아웃라인·컬렉션 리드라인을 표시한다.
2. 소켓을 누르면 전체 컬렉션과 리드라인을 숨기고 선택 소켓 정보 1개와 보유 아이템 목록을 표시한다.
3. 아이템을 누르면 CandidateItem만 갱신한다. 실제 장착은 아직 수행하지 않는다.
4. 상세 화면에서 Esc/게임패드 B를 누르면 전신 카메라 프로필을 요청하고 전체 컬렉션을 복원한다.
   기존 선택 표시와 컬렉션별 탐색 기억을 유지한다. 같은 소켓을 다시 눌러 재진입할 수 있다.
5. 컬렉션 화면의 Esc/B 또는 어느 화면에서든 Inventory 토글 키로 전체 메뉴를 닫는다.
   다시 열면 선택과 후보·탐색 기억을 초기화한다.

Designer에서 수정할 곳:

| 에셋/요소 | 책임 |
| --- | --- |
| WBP_InventoryScreen / SocketCollectionsCanvas | 전체 플레이어 화면 기준 앵커 배치 |
| TESTSocketCollectionsPanel | 컬렉션 열: 기본 앵커 X 3~34%, Y 13~87% |
| SelectedSocketPanel / SelectedSocketText | 상세 선택 정보의 BP 디자인·패딩·표시 |
| WBP_InventoryCollectionWidget | 헤더, 소켓 목록 높이와 내부 디자인 |
| WBP_InventorySocketEntry | 목록 행 디자인. 너비는 부모 목록의 배치를 따름 |
| PlayerPanel / CommonListView_88 | 기존 실제 보유 아이템 후보 목록 |

선은 컬렉션 행 위젯의 실제 왼쪽 상단으로 연결하고 그 상단에 수평 구간을 만든다.
BP 앵커나 행 크기를 바꾸면 다음 프레임의 실제 Geometry를 읽어 따라간다.
C++은 위젯을 생성하거나 Canvas/SizeBox/ScaleBox의 배치를 수정하지 않는다.
기존 C++ ScaleBox/소켓 위젯 생성 경로와 평면 SocketLeaders 설정은 제거했다.

WBP_InventoryScreen의 ApplyInventoryPresentation이 컬렉션/상세/후보 목록 가시성과
PlayerPanel.CollectionLeaderOpacity를 함께 제어한다. 이 값은 선에만 적용되며 아웃라인은 유지한다.
리드라인 블링크·화면 페이드 등 단순 연출은 P5에서 이 BP 경로에 연결한다.

SocketConfiguration의 컬렉션별 Leader Socket Name은 대표 리드라인 출발점이다.
내부 소켓의 Mesh Socket Name은 개별 장착/포커스 위치이며 둘은 별개다.
소켓별 Camera Profile Tag는 기존 UICamera 요청의 태그만 변경한다. 비우면 기본 전신 프로필을 쓴다.
Back은 PlayerController.InventoryCameraProfile로 복귀한다. 실제 소켓 포커스/시퀀스는 후속 범위다.

UseTESTSocketCollections는 이제 TEST 아이템 지급·표시용 인스턴스 연결만 제어한다.
실사용 시 SocketConfiguration을 실제 설정 에셋으로 교체하고 이 토글과 PlayerWidget의
Use Test Inventory Items를 끈다. TEST 토글을 꺼도 지정한 실제 컬렉션 UI 초기화는 실행된다.

프레임을 나눠 재실행하는 회귀 TEST:
`Content/Python/test_inventory_socket_collections_P3P4_TEST.py`.
L_HUDTest PIE에서 실행하면 메뉴를 열고 선택/복귀/재열기/목록 행 재사용을 검사한다.
Output Log의 P3P4 TEST PASS 및 Saved/Logs의 해상도별 JSON 보고서를 확인한다.

## 11. 가로 아이콘 목록으로 정정

10절의 최초 P3/P4 텍스트 목록/별도 상세 Border 표현은 잘못된 해석이었다.
현재는 컬렉션마다 소켓 아이콘을 가로 한 줄로 놓는다. 소켓을 선택하면 다른 컬렉션과
같은 컬렉션의 미선택 소켓을 숨기고, 선택 소켓 위젯의 WGA_Selected를 재생해 펼친다.
Esc/B로 복귀하면 전체 컬렉션과 축소된 아이콘을 복원한다. 별도 텍스트 상세 패널은 사용하지 않는다.

- 가로 목록: WBP_InventoryCollectionWidget > SocketList의 Orientation=Horizontal.
- 실제 행 디자인/확장 연출: WBP_InventorySocketIconEntry. 기존 WBP_InventoryPlayerSocketWidget의
  Designer와 WGA_Selected/WGA_Unselected를 복제했으며 원본 디자인·애니메이션은 수정하지 않았다.
- 기본 아이콘 헤더 폭은 128, 펼친 헤더 폭은 500이다. ResetSocketPresentation과
  SetSocketExpanded의 BP Width 노드에서 조절한다. 컬렉션의 목록 높이는
  ApplyCollectionPresentation의 BP Height 노드에서 조절한다.
- 펼쳐지는 소켓 헤더는 슬롯 이름, 툴팁은 장착 아이템/EMPTY 포함 정보를 표시한다.
- Scan Info 내부의 예시 텍스트/장식은 기존 BP 디자인을 유지했다. 이번 변경은 목록과
  선택 확장 구조의 정정이며 모듈 성능 데이터의 새 연결까지 구현했다는 의미는 아니다.

모든 구성·배치·확장 재생은 BP에서 처리했다. C++ 리드라인 코드는 변경하지 않았다.

## 12. 실제 TerItemInstance 표시

소켓 UI는 보유 중인 TerItemInstance 객체를 그대로 참조한다. UI 전용 아이템이나 Equipment
객체를 새로 만들지 않는다. 소켓 데이터에는 위치/슬롯 ID와 해당 인스턴스 참조만 연결한다.

- 이름/설명: ItemInstance.GetDefinition → GetDisplayName/GetDescription.
- 아이콘: 같은 Definition의 TerItemFragment_UI.Icon. UImage가 Soft Texture를 비동기로 읽는다.
- 수량: ItemInstance.GetStackCount. 예시 공격력/속도 수치는 실제 설명과 수량으로 교체했다.
- 아이콘 정보가 없거나 빈 소켓이면 WBP_InventorySocketIconEntry의 FallbackIconMaterial을 표시한다.
- 빈 소켓의 정보는 EMPTY와 빈 설명/수량으로 갱신되어 이전 아이템 정보가 남지 않는다.

WBP_InventorySocketIconEntry의 ItemInstance가 실제 참조다. RefreshItemIcon/RefreshItemInfo는
이 참조에서 표시를 갱신한다. SetSocketEquippedItem의 기존 이름은 유지했지만 Item 인자는
TerItemInstance이며 EquipmentManager/장비 객체 생성이나 실제 장착 동작을 호출하지 않는다.
Module Scan의 현재 텍스트 이름 ModuleName/Description_1/Description_2도 기존 C++ 데이터
연결에서 인식하도록 수정했다. Designer 계층·위치·크기는 변경하지 않았다.

확인용 TEST: Content/Python/test_inventory_item_instance_TEST.py.
아이템 참조 동일성, 이름/설명/수량/아이콘, 다른 인스턴스로 변경, 빈 슬롯 복원을 검사한다.

메시지 라우터 연결을 위한 입력 경계:
- WBP_InventorySocketIconEntry.SetItemInstance(Instance)를 호출하면 표시만 갱신한다.
- 이 함수는 소켓/InventoryManager를 조회하거나 모델의 아이템 참조를 변경하지 않는다.
- 현재 ListView 항목 배정 코드가 소켓의 인스턴스를 꺼내 이 함수에 전달하는 어댑터다.
- 스크린의 최초 인벤토리 조회와 TEST 데이터 생성은 아직 직접 API 호출이다.
  메시지 라우터는 미연결이며, 후속 연결 시 이 공급 부분을 메시지 수신으로 교체한다.
## 13. 2026-10-15 — 아이콘 목록과 실제 소켓 위젯 분리 / Player Overlay 배치

이 절이 앞선 Canvas 배치와 아이콘 엔트리 자체 확장 설명보다 우선한다.

- 컬렉션은 `WBP_InventoryScreen`이 아닌 `WBP_InventoryPlayerWidget`의 기존
  `SocketOverlay`에 배치한다. Screen의 `SocketCollectionsCanvas`는 제거했다.
- 평상시 `WBP_InventoryCollectionWidget.SocketView`의 0번에는 컬렉션 제목과
  가로 `SocketList`가 표시된다. 엔트리는 사용자가 디자인한 작은
  `WBP_InventorySocketIconEntry`이며, 상세 UI나 확장 애니메이션을 갖지 않는다.
- 소켓 선택 시 같은 전환기의 1번 `SocketDetail`로 바뀐다. 이 자식은 실제
  `WBP_InventoryPlayerSocketWidget`이며 선택한 실제 `TerItemInstance`를 받는다.
- 기존 `OnModuleInfoShown → WGA_Selected`가 상세 위젯의 확장 애니메이션을 재생한다.
  해당 소켓 위젯의 Designer와 애니메이션을 수정하면 표시에도 반영된다.
- Back은 전환기를 0번으로 돌리고 전체 컬렉션과 아이콘 목록을 복원한다.
- 목록 위치·패딩·크기는 Player BP의 SocketOverlay 아래에서 수정한다.
  C++에 Canvas/SizeBox/ScaleBox 생성이나 배치 코드가 추가되지 않았다.
- Screen은 메뉴 상태·선택·Back을 관리하고, 배치 위젯은 PlayerPanel을 통해 참조한다.

`SetItemInstance`는 표시 입력이며 인벤토리 조회나 장착을 수행하지 않는다.
메시지 라우터 연결과 실제 장착은 여전히 후속 작업이다.


## 2026-10-19 — 삭제된 테스트 패널 참조 정리

플레이어 위젯 Designer에서 삭제한 TESTSocketCollectionsPanel, SelectedSocketText, SelectedSocketPanel은 복원할 필요가 없다. WBP_InventoryScreen에서 해당 컨트롤을 읽거나 SetText/SetVisibility하던 직접 참조 10개를 제거하고 실행선을 다음 단계로 연결했다. 실제 SocketCollectionsList, 선택 상태, 카메라 프로필, 리드라인 연결은 유지한다.
