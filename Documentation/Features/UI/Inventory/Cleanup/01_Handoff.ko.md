## 2026-11-14 · 인벤토리 C++ 역할 정리

기준: develop / a15a9fbf3 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

범위는 인벤토리 UI C++와 장비 표시 ViewModel이다. WBP 레이아웃·노드·공개 함수/속성·저장값·머티리얼 및 게임플레이 장비 구현은 이번 정리에서 변경하지 않는다. 기존 전력 위젯 분리와 귀/꼬리/이기어검 수정은 보존한다.

전력 표시/프리뷰 보간은 TerInventoryPlayerPower.cpp, 목록 순차 등장/공용 선택 바/블링크는 TerInventoryPlayerListPresentation.cpp로 분리했다. TerInventoryPlayerEquipment.cpp에는 장비 선택·장착·입력 포커스가 남는다. 전력 프리뷰 판단과 표시 갱신은 각각 한 함수로 통일했고, 세트 효과 비교의 중첩 람다는 이름 있는 비교 함수로 정리했다. 사용법과 BP 설정 변경은 없다.

TerGameEditor 빌드와 PIE 스모크 확인을 완료했다. 모듈 전환/전신 복귀, 선택 바 중간 좌표, 전력 미리보기 텍스트 35→70→35와 실제 게이지35W 유지, 닫기/재진입 및 자식 전력 위젯 VM 공유를 확인했다. 화면 전체의 시각 검증과 패드 실입력은 미실행이다. 사용자는 빠른 모듈 전환·스크롤·장착/해제의 외관을 확인한다. 광범위한 에셋 삭제는 참조/동적 사용 근거가 부족해 수행하지 않았다.

# 인벤토리 리팩터링 정리 인수인계

기준: develop / 649007e8a + 기존 사용자 미커밋 변경 포함. 갱신: 2026-11-11 KST.

## 완료한 정리

사용자가 인벤토리의 미사용 구성·위젯·머티리얼, Refac 이름 및 코드를 정리하도록 승인했다. 인벤토리 UI 범위만 변경했고 게임플레이 장비/인벤토리 시스템과 공용 UI 에셋은 유지했다.

| 항목 | 결과 |
| --- | --- |
| Refac 위젯 | 3개를 기본 이름으로 변경, 메뉴/Experience 참조 갱신 |
| 구형 UI·설정·머티리얼 | 외부 참조가 없는 19개 삭제 |
| BP 로직 | 실행 이벤트와 연결되지 않은 노드 159개, Legacy 함수 그래프 6개, 미사용 변수 30개 제거 |
| C++ | 예전 소켓 컬렉션 데이터·목록 생성·컬렉션 리드라인 제거, 아웃라인 전용 파일로 분리 |
| 머티리얼 연결 | C++ 경로 고정 로딩 제거, WBP에서 MI_Inventory_BodyOutline을 명시적으로 할당 |
| 구형 개발 스크립트 | 폐기한 소켓 컬렉션 UI용 스크립트 4개 삭제 |

현재 에셋 이름은 아래와 같다. 폴더는 모두 /Game/Ter/UI/FrontEnd/Inventory이다.

- WBP_InventoryScreen (부모 UTerInventoryScreen)
- WBP_InventoryPlayerWidget (부모 UTerInventoryPlayerWidget)
- WBP_InventoryPlayerSocketWidget (부모 UTerInventorySocketWidget)

B_MainExperience, B_HUDTestExperience, DA_HUDTestExtensions의 인벤토리 진입점은 WBP_InventoryScreen을 가리키도록 에디터 이름 변경 과정에서 갱신·저장됐다. 현재 인벤토리 폴더에 Refac 파일은 없으며, 옛 세 경로의 redirector도 발견되지 않았다. 현재 모듈 링크·소켓/아이템 목록·정보·세트 효과 위젯과 부위/무기 아이콘, 테스트 아이템 지급, Equipment ViewModel 및 View Binding은 유지한다.

## 에디터 작업 및 검증 상태

수정한 Screen/Player/ModuleLink BP는 정리 후 컴파일과 저장을 완료했다. 이름 변경 및 MI 할당도 저장했다. C++ 빌드·자동 테스트·PIE는 실행하지 않았다.

아웃라인 머티리얼의 미사용 노드를 삭제하는 API 호출 중 에디터가 종료됐다. 해당 편집은 저장 전이었고 M_Inventory_BodyLeaders의 현재 파일 SHA256이 작업 전 백업과 같음을 확인했다. 따라서 기존 아웃라인/미세 픽셀 필터는 보존됐다. 이 머티리얼의 예전 리드라인 입력은 호환 잔여물로 유지하며, C++에서 LeaderCount=0을 초기화할 때 한 번 설정한다. 에디터는 종료 상태로 두었으며 자동 재실행하지 않았다.

사용자는 Rider에서 TerGameEditor / Development Editor / Win64를 빌드한 뒤 에디터를 연다. 새 파일 TerInventoryPlayerOutline.cpp가 프로젝트 파일에 보이지 않으면 Rider 프로젝트 동기화/생성을 갱신한다. UTerInventorySocketConfiguration 등 구형 타입을 제거했으므로 이 빌드를 생략하고 오래된 바이너리만으로 완료 여부를 판단하지 않는다.

WBP_InventoryPlayerWidget → Inventory / Body / Material의 **Body Outline Material**은 /Game/Ter/UI/Style/Materials/Instances/Inventory/MI_Inventory_BodyOutline으로 실제 연결·저장돼 있다. 이 MI의 부모는 기존 M_Inventory_BodyLeaders이다. 기존 BP 직렬화 호환을 위해 내부 속성명 BodyLeaderMaterial, bShowBodyLeaders는 보존했다. 별도 VM 생성·할당이나 View Binding 재연결은 필요 없다.

확인 순서:

1. 새 기본 이름의 WBP 3개 및 ModuleLink를 컴파일하고 경고/오류를 확인한다.
2. 실제 Experience에서 인벤토리가 열리는지 확인한다.
3. 전신샷 → 엘리/무기/버스트/스겟, 빠른 호버·소켓 선택, Esc 복귀를 확인한다.
4. 장착/선택 정보, 카타나 1번·대검 2번, 모듈 장착과 아이콘을 확인한다.
5. 배경 탈색·감광·유리 왜곡/색수차와 몸체 아웃라인을 확인하고, 닫기·재진입으로 상태 복구를 확인한다.

미검증: 빌드 이후 BP 재생성 결과, 실제 플레이/패키징, 에디터 재실행 시 asset recovery 상태. 자동 복구 창이 뜨면 저장 전 아웃라인 머티리얼 편집을 복원하지 않도록 현재 저장본을 기준으로 검토한다. 백업은 Saved/Backups/InventoryCleanup-20261111이며 이전 사용자 변경까지 포함한다. 전체 폴더를 덮어 복원하면 이후 작업을 잃을 수 있으므로 필요한 파일만 복원한다.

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
