# 인벤토리 소켓 컬렉션 개편 — 개발 단계와 진행도

작성: 2026-10-15
현재 단계: P3/P4 및 Player Overlay/실제 소켓 위젯 전환 검증 완료. P5 페이드·블링크는 미착수.

## 1. 확정한 결정

- 인벤토리 스크린 페이드 인, 전신샷과 전체 소켓 컬렉션 표시.
- 컬렉션은 순서가 있는 소켓 목록. 머리/상체/손팔/다리발 단위로 탐색.
- 각 소켓은 메시 소켓 위치와 실제 아이템 인스턴스를 연결.
- 컬렉션은 화면 기준 고정 위치에 배치하고 왼쪽 변을 정렬.
- 소켓 선택 시 컬렉션 목록을 숨기고, 선택 소켓 1개만 남겨 아이템 선택 대상으로 사용.
- 리드라인은 선택 전환 시 블링크하며 사라짐.
- 상세 화면 B/Esc: 전신샷 복귀 + 전체 컬렉션 복원 + 기존 소켓 선택 표시 유지.
- 전신샷인데 컬렉션이 숨겨진 최종 상태는 허용하지 않음.
- 카메라 태그 호출 경로는 유지. 포커스/시퀀스 실구현은 후속 작업.
- 위젯 제작·생성·부착·레이아웃·UI 모드·선택 표시·간단한 연출은 BP에서 관리.
- SizeBox·ScaleBox 등 레이아웃을 C++에서 생성·연결·수정하지 않음.
- 여러 C++ 클래스에서 위젯/UI 상태를 분산 관리하지 않음.
- C++은 리드라인 등 알고리즘과 기존 데이터 API·입력 전달을 지원.
- 조작 파라미터 4개 이상이며 변동성이 큰 연출은 BP 파라미터와 C++ 알고리즘을 조합 가능.

## 2. 단계별 계획

| 단계 | 작업 | 완료 기준 | 상태 |
| --- | --- | --- | --- |
| P0 | 기존 코드 확인, 요구사항/설계/진행도 작성 | 두 확인 답변 포함, 구현과 설계 구분 | 완료 |
| P1 | 컬렉션/소켓 데이터와 BP UI 모드·단일 선택 상태 | 계층 ID/인덱스 구분, 빈 슬롯·중복 선택 처리 | 구현·검증 완료 |
| P2 | BP 컬렉션·소켓 목록과 장착 정보 연결 | 두 컬렉션의 서로 다른 소켓 선택, BP 디자인 유지 | 구현·검증 완료 |
| P3 | BP 화면 고정 배치와 C++ 컬렉션 리드라인 | 왼쪽 정렬, DPI/해상도 변화, 위젯 지점과 선 일치 | 구현·검증 완료 |
| P4 | 상세 선택 UI와 Back 상태 전환 | 선택 소켓 1개, 후보 목록, 복귀 시 전체 컬렉션 | 구현·검증 완료 |
| P5 | BP 페이드 인·리드라인 블링크·복귀 연출 | 반복 입력/중단에도 모드와 가시성 일치 | 미착수 |
| P6 | 빌드·BP 컴파일·PIE 회귀 검증 | 아래 검증표 통과, 구현 결과와 미검증 범위 기록 | 미착수 |
| 후속 | UICamera 포커스·시퀀스, 실제 장착 연동 | 별도 요구사항과 데이터 계약 확정 후 진행 | 범위 밖 |

P1~P5에서도 해당 변경의 좁은 검증을 수행한다. P6는 통합 회귀 단계이며 마지막까지
컴파일 오류나 BP 연결 문제를 미뤄 두라는 뜻이 아니다. 실제 패드 탐색 키 배치는 후속 입력 설계다.

## 3. 기존 코드와 이관 대상

- TerInventoryScreen의 Esc/Back 즉시 메뉴 종료는 상세 Back과 충돌한다.
- TerInventoryPlayerWidget의 SocketLeaders는 컬렉션 없는 평면 배열이다.
- 리드라인 방향에 따라 위젯 X가 달라지는 기존 계산은 공통 왼쪽 정렬에 맞지 않는다.
- C++ 생성 ScaleBox 래핑은 새로운 BP 컬렉션 배치 경로를 준비한 뒤 교체 대상이다.
- 테스트 아이템 지급과 실제 ItemInstance 목록은 재사용하되 소켓 장착 데이터와 구분한다.
- 기존 단일 소켓 선택·중복 클릭 방지 의도는 유지하며 상세 복귀 후 재진입도 허용한다.

## 4. 통합 검증표

| 시나리오 | 기대 결과 | 현재 결과 |
| --- | --- | --- |
| 메뉴 열기 | 페이드 인, 전신샷 모드, 전체 컬렉션 | 컬렉션 표시 검증. 페이드는 P5 |
| 컬렉션 인덱스 이동 | 순서대로 이동, 내부 소켓 포커스 별도 유지 | BP 인덱스/기억 검증, Slate 포커스는 후속 |
| 머리 두 번째 / 손팔 첫 번째 선택 | 다른 ID와 메시 소켓/아이템 정보 전달 | 데이터·선택 검증 완료 |
| 빈 슬롯 선택 | 소켓 정보와 후보 선택 UI 표시, null 접근 없음 | P4 EMPTY·후보 목록·null 안전성 검증 완료 |
| 소켓 선택 | 선 블링크 종료 후 숨김, 선택 소켓 1개만 표시 | P4 즉시 숨김/상세 정보 1개 검증. 블링크는 P5 |
| 같은 소켓 반복 입력 | 상세 모드의 선택·연출 중복 없음 | 선택 중복 무시 검증, 연출은 P5 |
| 상세 B/Esc | 메뉴 유지, 전신샷과 전체 컬렉션 복원, 선택 표시 유지 | 실제 Esc/B 입력·선택 유지 검증, 카메라 태그 전달 구현 |
| 복귀 후 동일 소켓 선택 | 상세 화면 재진입 정상 | 검증 완료 |
| 컬렉션 화면 B/Esc | 메뉴 종료, 기존 카메라 요청/아웃라인 정리 | 실제 입력 종료·머티리얼 제거 검증 완료 |
| 선택 직후 Back/닫기 | 과거 연출 콜백으로 숨김/재등장하지 않음 | 미검증 |
| 해상도·DPI 변경 | 공통 왼쪽 정렬과 연결 지점 유지, 이중 DPI 보정 없음 | 2560×1354 / 1280×722 시각·파라미터 검증 완료 |
| 소켓 투영 실패 | 해당 선만 숨김, 컬렉션 데이터/목록 유지 | 미검증 |
| 카메라 포커스 미연결 | UI 전환 가능, 전신 모드와 컬렉션 상태 일치 | TEST 빈 프로필 태그로 UI 전환·복귀 검증 완료 |
| 아이템 목록 재진입 | 실제 보유 항목 표시, 테스트 아이템 중복 지급 없음 | 검증 완료 |
| 스겟 인벤토리 전환 | 플레이어 컬렉션 연출이 스겟 패널에 섞이지 않음 | 미검증 |

## 5. 이번 작업에서 수행한 검증

책임 경계 추가 확정: 앞서 작성한 설계의 C++ 선택/배치 담당 표현을 수정했다.
화면 상태의 소유자는 WBP_InventoryScreen BP이며, 위젯 생성·부착·레이아웃 책임도 BP다.
단순 연출과 복잡한 절차적 연출의 구현 기준을 요구사항·설계·진행도에 동일하게 반영했다.
이 기록은 문서 수정이며 기존 C++ 래핑을 이미 제거했다는 의미가 아니다.

2026-10-15 현재 소스의 메뉴 입력, 리드라인 배열/좌표 계산, 소켓 선택 API,
카메라 요청 Push/Remove 경로를 읽어 설계 근거로 사용했다.
문서 링크와 요구사항 반영 여부를 검토했다. C++·BP·에셋·맵은 수정하지 않았으며
에디터 조작, 빌드, PIE 검증도 수행하지 않았다. 이전 버전의 테스트 성공은 개편 완료 증거가 아니다.

## 6. 구현 단계에서 채울 기록

각 단계 완료 시 변경 파일/에셋, BP에서 설정할 위치, 실행한 검증, 남은 제약을 기록한다.
카메라 태그 실제 이름, 대표 메시 소켓, WBP 클래스, 연출 기본값은 확정 후 설계 문서와
함께 갱신한다. 후속 구현이 끝나기 전까지 이 계획의 타입/함수가 이미 존재한다고 안내하지 않는다.

## 7. 2026-10-15 — P1/P2 구현과 TEST 연결

구현:
- 소켓 설정/컬렉션 설정/설정 에셋/런타임 목록 데이터와 BP 호출용 생성 함수 추가.
- 인벤토리 스크린 BP에서 단일 선택, 컬렉션별 탐색 기억, 범위 제한 탐색, 정보 갱신 관리.
- WBP_InventoryCollectionWidget과 WBP_InventorySocketEntry를 Designer/BP 그래프로 구성.
- 스크린 BP에 TEST 패널과 4개 컬렉션·8개 소켓 데이터 연결.
- TEST 아이템 정의 3개 복제, 실제 지급·보유 목록·표시용 장착 참조 연결.
- 재실행 가능한 PIE TEST Python 스크립트 추가. 실제 장착/저장 로직은 실행하지 않음.

중간 검증과 수정:
- 최초 C++ 빌드 성공. 최종 빌드도 InventoryCollections-P1P2-final-build.log에서 Succeeded.
- BP 배열 함수는 CallArrayFunction 노드를 사용해야 와일드카드 타입이 확정됐다.
- CreateDelegate는 객체/시그니처 연결 후 함수 이름을 설정해 실제 BP 함수를 바인딩했다.
- PIE에서 컬렉션 4개/소켓 8개/내부 목록 등록 4개와 실제 ItemInstance 참조를 확인했다.
- 다른 컬렉션으로 선택 전환 후 전체 선택 수 1, 동일 선택/null 무시를 확인했다.
- 첫 캡처의 긴 텍스트 잘림은 새 WBP 폰트/크기/Fill 정렬로 수정했다.
- PIE 중 BP 편집이 겹친 세션의 종료에서 TransBuffer가 GameInstance 참조를 잡아 크래시했다.
  관련 로그를 InventoryCollections-P1P2-authoring-crash.log로 보존했다.
  저장된 에셋으로 재시작해 편집 없는 실행 세션에서 재검증했고 PIE 종료가 정상임을 확인했다.

최종 검증:
- InventoryCollections-P1P2-final-build.log: TerGameEditor 컴파일·링크 Succeeded.
- 새 WBP 2개와 수정 WBP 2개 컴파일 오류 0, 저장 후 재시작 세션에서 정상 로드.
- TEST 스크립트 통과: 4개 컬렉션/8개 소켓, 단일 선택, null/동일 선택 무시,
  탐색 범위 제한과 컬렉션별 마지막 인덱스 복원, 장착 표시 null/아이템 갱신.
- 후보 아이템 선택은 EquippedItem을 바꾸지 않음. 동일 TEST 정의 재지급 반환값 0.
- 실제 Slate 마우스 주입으로 손팔 첫 번째 소켓 선택과 선택 행 불투명도 일치 검증.
- 데이터 함수: None/중복 ID 제외, 빈 슬롯 유지, 잘못된 Owner/Configuration 빈 배열 반환.
- CommonUI 재사용 문제 수정: BP_OnActivated에서 초기화. 재열기 후 컬렉션 4/내부 목록 4,
  SelectedSocket/CandidateItem=None, 탐색 기억 비움, 안내 텍스트 초기화 확인.
- 재열기 전후 보유 항목 수 5 유지. 기존 테스트 항목 2개를 지우지 않고 새 TEST 정의 3종만 보충.
- ScreenShot00028.png에서 TEST 목록과 아이템 표시 시각 확인. PIE 종료 정상.
- 최초 빈 WBP 생성 시도에서 남은 미사용 에셋은 참조 없음 확인 후 Saved/Backups로 보관.

P1/P2 당시 남은 범위(아래 P3/P4 기록에서 갱신):
- P3: 새 컬렉션의 리드라인, 최종 화면 배치, 기존 C++ 래핑 경로 이관.
- P4: 상세 선택 화면의 가시성과 Back 복귀. 현재 TEST 화면은 모든 컬렉션을 계속 표시.
- P5: 페이드 인·블링크·복귀 연출. 실제 카메라 포커스와 장착은 후속 작업.
- TEST 소켓/본의 실제 메시 위치, 게임패드 입력/Slate 포커스, Shipping/멀티플레이는 미검증.

관련 문서: [요구사항](01_Requirements_Handoff.ko.md),
[구현 설계](02_AI_Implementation_Spec.ko.md).


## 8. 2026-10-15 — P3/P4 구현·검증 완료

변경:
- PlayerWidget의 C++ 위젯 생성/Canvas/ScaleBox 래핑/위치·크기 덮어쓰기 제거.
- BP 컬렉션 행의 실제 Geometry를 읽는 리드라인 등록·해제 API와 선 불투명도 추가.
- Screen Designer의 화면 비율 앵커 열과 선택 소켓 정보 패널 구성. 행 고정 너비 제거.
- Screen BP가 가시성, 단일 선택, 상세 Back, 같은 소켓 재진입, 후보 초기화를 통합 관리.
- 가상화 목록 EntryInitialized/EntryReleased에서 선·내부 목록 참조를 등록/해제.
- Screen C++은 Esc/B 입력을 BP NativeEvent로 전달. Inventory 키는 전체 종료 유지.
- Controller에 기존 인벤토리 카메라 요청 핸들의 프로필 태그만 변경하는 함수 추가.
- TEST 데이터·실제 아이템 인스턴스는 P1/P2 것을 재사용. 실제 장착은 수행하지 않음.

검증:
- InventoryCollections-P3P4-build.log 및 InventoryCollections-P3P4-final-build.log: Succeeded.
- 저장 후 새 에디터 세션에서 관련 WBP 4개 로드·컴파일 오류 0.
- CharacterMesh0 및 플레이어 모듈 메시에서 head/spine_03/hand_l/foot_l 본 존재 확인.
- 2560×1354(DPI 1.2537037), 1280×722(DPI 0.6678556)에서 선 4개와 X=3% 정렬 확인.
- ScreenShot00029/00031/00034: 컬렉션 상단 연결, 상세 정보 1개와 후보 목록, 두 해상도 시각 확인.
- test_inventory_socket_collections_TEST.py: 기존 P1/P2 데이터·선택·탐색 검증 통과.
- test_inventory_socket_collections_P3P4_TEST.py: 프레임별 회귀 34개 통과.
  보고서: Saved/Logs/InventoryCollections-P3P4-TEST-1280.json.
- 회귀 범위: 빈 슬롯/동일·null 선택, 전체 컬렉션 숨김, 상세 정보·후보 표시, 선 숨김,
  Back 후 선택 유지·선 복구, 동일 소켓 재진입, 후보와 장착 분리, 후보 초기화,
  닫기/재열기, EntryReleased 후 목록·선 0개, 다시 채운 뒤 4개 복구.
- 실제 Slate 마우스 선택 → 목록 포커스 상태에서 Esc 복귀, 게임패드 B 복귀/종료,
  I 입력 종료 확인. Python native descriptor 대신 BP reflection 호출과 실제 입력으로 검증.
- 최종 PIE 정상 종료 확인. 임시 테스트용 Play 크기를 기존 2560×1352로 복원.
- C++ 리드라인 클래스에서 CreateWidget/ConstructWidget/ScaleBox/Canvas 배치 쓰기와
  기존 SocketLeaders/SelectionOwner 경로가 남지 않았음을 검색 확인.
- git diff --check 통과. 코드 마지막 변경은 100자 초과 줄의 줄바꿈만 적용했다.

검증 중 수정:
- BP 비교 함수 이름은 EqualEqual_ByteByte/NotEqual_ByteByte를 사용해야 했다.
- Detached Designer 텍스트는 도구 재컴파일 시 사라져 같은 이름으로 Border 자식에 재구성했다.
- Python에서 RequestInventoryBack native descriptor 직접 호출 시 BP override를 건너뛰었다.
  call_method와 실제 Esc/B로 C++ → BP 경로가 정상임을 확인했다.
- 회귀 스크립트의 목록 채우기는 Python API bp_set_list_items를 사용하도록 수정했다.

남은 작업:
- P5: BP 페이드 인, 선택 시 선 블링크, 컬렉션 복귀 연출과 중단 처리.
- 실제 소켓 카메라 포커스/시퀀스, 장착 시스템 통합, 패드 컬렉션 탐색/Slate 포커스 설계.
- P6: P5 포함 통합 회귀, 스겟 패널 전환, Shipping/멀티플레이 검증.
- 현재 TEST 카메라 태그는 비어 있어 기존 전신 프로필을 유지한다. 서로 다른 소켓별
  카메라 프로필의 실제 연출은 아직 검증하지 않았다.
- CommonUI 기본 Back Action 미지정 로그가 기존 설정에서 발생한다. Esc/B의 새 입력 전달은
  실제 입력으로 통과했으며, 프로젝트 공통 입력 설정은 이번 범위에서 변경하지 않았다.

설정/인수인계는 01 문서의 10절, 구현과 책임 경계는 02 문서의 11절 참조.

## 9. 2026-10-15 — UI 해석 정정: 가로 아이콘 목록

사용자가 의도한 배열 표시는 세로 텍스트 목록이 아니라 가로 아이콘 줄이었다.
선택 시 별도 텍스트 Border로 교체하는 표현도 폐기하고 선택 소켓 엔트리 자체를 확장한다.

구현:
- 원본 PlayerSocket WBP를 복제한 WBP_InventorySocketIconEntry 추가. 원본은 수정하지 않음.
- 컬렉션 SocketList를 Horizontal로 변경하고 새 아이콘 엔트리를 연결.
- BP ResetSocketPresentation/SetSocketExpanded로 128 폭 아이콘과 500 폭 헤더·정보 확장 처리.
- 기존 WGA_Selected와 정보 패널 디자인 재사용. 중복 선택 시 재생하지 않음.
- Screen BP 상세 모드는 선택 컬렉션 하나만 공급하고, 그 안에서 선택 소켓 하나만 표시.
- Back 시 전체 컬렉션/8개 축소 아이콘 복원. 별도 SelectedSocketPanel은 표시하지 않음.
- C++ 수정/빌드 없음. 목록 구조·디자인·애니메이션 연결은 BP 변경만 수행.

정정 후 최종 검증:
- 새 엔트리/컬렉션/스크린 BP 컴파일 오류 0.
- PIE ScreenShot00036: 컬렉션별 아이콘 2개 가로 배치 확인.
- PIE ScreenShot00037: 선택 소켓 1개 확장과 기존 정보 패널/후보 목록 표시 확인.
- Back 뒤 전체 8개 엔트리 Expanded=false, 폭 128 복구 및 동일 소켓 재진입 확인.
- 원본 HeaderMain의 실제 내용 폭이 128임을 확인해 축소 헤더/클릭 영역을 128로 맞춤.
- ScreenShot00038: 최종 128 폭 아이콘의 가로 정렬과 소켓별 시각 영역 확인.
- 갱신한 프레임별 회귀 41개 통과. 애니메이션 실제 재생 시작, 선택 소켓 하나만 확장,
  축소 폭 128/확장 폭 500, Back/재진입/재열기/행 재사용과 리드라인 정리 포함.
  결과: Saved/Logs/InventoryCollections-P3P4-TEST-2560.json.
- 실제 마우스로 두 번째 아이콘 선택 시 TEST Head 2(neck_01) 선택/확장 확인.
- 실제 Esc 입력으로 전체 4개 컬렉션 복원 확인. 최종 PIE 정상 종료 확인.
- C++은 수정하지 않았으므로 이번 정정에서는 빌드를 실행하지 않음.

현재 설정/책임은 01 문서 11절, 02 문서 12절이 이전 P3/P4 표현보다 우선한다.
Scan Info 내부 예시 텍스트의 실제 모듈 성능 연결은 이번 수정 범위에 포함하지 않았다.

## 10. 2026-10-15 — ItemInstance 기반 정보/아이콘 연결

사용자 확정: Equipment 대신 실제 TerItemInstance 참조를 사용한다.
기존 Definition에 이름·설명, UI Fragment에 Soft Texture 아이콘이 있고 인스턴스에 수량/ID가 있다.

구현:
- IconEntry.ItemInstance는 SocketData의 실제 보유 객체 참조와 동일하다.
- RefreshItemIcon: 실제 Definition 이름과 UI Fragment 아이콘 표시, 없으면 기본 아이콘 복구.
- RefreshItemInfo: 실제 이름/설명/수량을 기존 Scan Info 복호화 연출에 전달.
- 현재 Scan Info BP의 텍스트 이름을 기존 C++ 연결에서 인식하도록 보완.
- 별도 UI 아이템/Equipment 생성 없음. 인스턴스 클래스·장비 시스템·Designer 레이아웃 변경 없음.
- 다른 인스턴스/빈 참조로 갱신할 때 이전 정보/비동기 아이콘 요청 정리.

검증:
- IconEntry/Scan Info BP 컴파일 오류 0.
- InventoryItemInstance-build.log: Succeeded.
- test_inventory_item_instance_TEST.py: 실제 참조 동일성, 이름/설명/수량/아이콘 표시,
  다른 인스턴스/빈 참조 입력, 소켓 모델 불변, 보유 수량 불변 등 19개 검증 통과.
  보고서: Saved/Logs/InventoryItemInstance-TEST.json.

메시지 라우터 후속 연결 경계:
- SetItemInstance(InItemInstance)로 표시 입력 분리. 소켓/InventoryManager 조회·모델 쓰기 없음.
- 소켓 목록 OnListItemObjectSet만 Slot → ItemInstance 입력으로 변환하는 어댑터다.
- 스크린 최초 직접 조회/TEST 생성은 남아 있다. 메시지 라우터는 아직 연결하지 않았고,
  후속 작업에서 스크린의 공급 어댑터를 메시지 수신으로 교체한다.
- 직접 SetItemInstance를 호출해도 소켓 모델과 인벤토리 보유 항목이 바뀌지 않는 것을 PIE 확인.
- ItemInstance 입력 분리 후 기존 가로 소켓/확장/Back/재사용 회귀 41개도 재통과.
- 최종 PIE 정상 종료 확인. 메시지 라우터 연결은 아직 수행하지 않았다.

이 절과 01 문서 12절/02 문서 13절이 이전 예시 정보 표시 기록보다 우선한다.
## 11. 2026-10-15 — 실제 소켓 위젯 전환 / Overlay 소유권 정정

사용자 정정: 작은 아이콘 엔트리에서 실제 소켓 위젯으로 전환하고 그 위젯의 애니메이션을
재생한다. Canvas를 사용하지 않으며 컬렉션은 InventoryPlayerWidget에 배치한다.

구현 완료:
- 사용자 작성 아이콘 디자인 보존. 삭제된 Collection/IconEntry 데이터 연결 복구.
- Collection Designer에 SocketView 전환기와 원본 SocketDetail BP 배치.
- 실제 소켓 BP의 SetItemInstance와 기존 WGA_Selected 연결.
- Screen Canvas 제거, TEST 컬렉션 패널을 Player.SocketOverlay로 이전.
- Screen의 레이아웃 참조를 PlayerPanel 타깃으로 갱신. C++ 수정 없음.
- 기존 회귀 스크립트를 새 소유권/아이콘→상세 전환 계약으로 갱신.

검증 기록:
- Player 이전 전: BP 컴파일 및 PIE 가로 아이콘/상세 회귀 41개, 실제 ItemInstance 검증 19개 통과.
- ScreenShot00040: 실제 소켓 상세 위젯 표시. ScreenShot00041: 사용자 아이콘 목록 복구.
- ScreenShot00042: Player SocketOverlay 내부 컬렉션 표시 및 리드라인 새 위치 추종 확인.
- 관련 인벤토리 Widget BP 11개 재컴파일 시 모두 UpToDate; 기존 컴파일 경고 재현되지 않음.
- Player 이전 후 가로 목록/선택/Back/재사용 회귀 41개와 ItemInstance 검증 19개 재통과.
  보고서: Saved/Logs/InventoryCollections-P3P4-TEST-2560.json,
  Saved/Logs/InventoryItemInstance-TEST.json.
- 최종 BP 검증: 11개 전부 UpToDate, 대상 UI의 Canvas 0개,
  TESTSocketCollectionsPanel의 부모=SocketOverlay 확인.
  보고서: Saved/Logs/InventoryPlayerCollections-BP-Validation.json.
- ScreenShot00044: Player 패널 안에서 실제 소켓 상세/복호화 시작 표시 확인.
- PIE 정상 종료 확인. C++ 수정이 없어 네이티브 빌드는 수행하지 않았다.
- 회귀는 BP 함수 호출로 선택 흐름을 검증했다. 마우스 자동 주입은 선택을 발생시키지 못해
  실제 포인터 클릭 경로는 이번 자동 검증 범위에서 제외했다.

복구 지점:
- Saved/Backups/InventorySocketView-20261015: 아이콘/상세 분리 전 BP 스냅샷.
- Saved/Backups/InventoryPlayerCollections-20261015: Player로 배치 이전 전 Screen/Player BP.

본 절과 01 문서 13절/02 문서 14절이 이전 레이아웃·상세 표현 설명보다 우선한다.


## 2026-10-19 — 삭제된 테스트 소켓 패널 참조 수정 완료

- 구현 완료: WBP_InventoryScreen의 직접 참조/갱신 노드 10개 제거, 실행선 4곳 연결.
- 검증 완료: BP 컴파일 BS_UP_TO_DATE, 저장 성공, 미저장 콘텐츠 없음.
- 검증 완료: Screen의 모든 그래프를 다시 내보내 세 가지 삭제 컨트롤의 MemberName 참조가 0개임을 확인.
- 미검증: 수정 후 PIE 전체 소켓 선택 연출은 재실행하지 않았다. C++ 변경이 없어 빌드는 실행하지 않았다.
- 백업/진단 결과: Saved/InventoryDeletedTESTSocketCleanup. 사용자 머티리얼 이동과 다른 BP 수정은 변경하지 않았다.
