## 2026-11-14 · 인벤토리 C++ 역할 정리

기준: develop / a15a9fbf3 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

범위는 인벤토리 UI C++와 장비 표시 ViewModel이다. WBP 레이아웃·노드·공개 함수/속성·저장값·머티리얼 및 게임플레이 장비 구현은 이번 정리에서 변경하지 않는다. 기존 전력 위젯 분리와 귀/꼬리/이기어검 수정은 보존한다.

완료: Power/ListPresentation 책임 분리, 불필요해진 include 이동, 전력 표시/프리뷰 조건 공통화, 세트 비교 중첩 람다 제거. 공개 API와 BP 연결 보존. 정적 diff 검사 및 TerGameEditor 빌드 성공.

PIE 확인: 버스트→스겟→무기 페이즈 전환, SelectModulePhase(None) 전신 복귀, 단일 인벤 선택 바 1→175 좌표 사이 16개 보간 위치 기록, 전력 미리보기 텍스트 35→70→35 및 실제 fill=35/600 유지, 닫기/재진입 후 active=true·표시35·부모/자식 동일 VM 경로 확인. 증거 Saved/InventoryCleanupVerification.json 및 InventoryCleanupSelectionBar.json. 테스트 스크립트의 Python 메서드 명칭 오류는 수정 후 재실행했다. UMG 화면 캡처가 아닌 실제 런타임 상태/프레임 샘플 검사이며 전체 시각 품질·패드 실입력·패키징은 미검증이다.

전체 BP/셰이더/에셋 미사용 판정은 이번 범위에 포함하지 않는다. 에셋 삭제 없음. 에디터는 열어 두고 테스트 PIE를 종료한다. 아래 2026-11-11 기록은 과거 상태다.

# 인벤토리 정리 진행 현황

기준: develop / 649007e8a + 기존 미커밋 변경, 2026-11-11 KST.

## 완료

- 인벤토리 코드/에셋 및 공유 참조·문자열/동적 연결 조사, 삭제/이름 변경 계획과 백업.
- BP 고립 노드 159개, Legacy 함수 6개, 미사용 변수 30개, 숨긴 구형 패널 제거.
- 관련 BP 편집 후 컴파일 BS_UP_TO_DATE 및 저장 확인.
- 외부 참조 없는 구형 에셋 19개 삭제. 기존 TEST 아이템/실제 VM 지급과 공용 머티리얼은 보존.
- Refac 위젯 3개 기본 이름으로 변경 및 Experience/메뉴/내부 참조 갱신.
- 구형 소켓 컬렉션 C++ 타입/생성/리드라인과 고정 에셋 경로 로딩 제거.
- 아웃라인 전용 cpp 분리, MI_Inventory_BodyOutline 명시 연결·저장.
- 폐기한 편집/테스트 스크립트 4개 삭제. 문서 3종 및 요약 갱신.
- 삭제·이름 변경·새 진입점·남은 구형 심볼 부재·공유 에셋 hash·소스 diff 정적 검사.

## 보존 / 남은 호환 구성

- BodyLeaderMaterial/bShowBodyLeaders 공개 이름과 타입은 기존 BP 직렬화 호환을 위해 유지.
- M_Inventory_BodyLeaders의 legacy 리드라인 입력은 남아 있다. 초기화에서 LeaderCount=0 설정으로 비활성화.
- AdditionalSlots 같은 기존 공개 데이터 속성은 실제 바인딩/향후 사용 가능성이 불분명해 임의로 제거하지 않았다.

## 현재 상태와 미검증

- 머티리얼 노드 삭제 API 중 에디터 종료. 편집 전/현재 parent 머티리얼 hash 동일, 기존 저장본 보존 확인.
- 23시 복구 후 에디터 재실행 완료. 현재 PIE에서 인벤토리를 열어 둔 상태.
- C++ 빌드/패키징 미실행. 복구한 Screen의 BP 컴파일 BS_UP_TO_DATE 및 저장 성공. PIE 신규 인스턴스에서 활성 Screen, 유효 PlayerPanel, HorizontalBoxSlot Fill(1) 확인. 전체 탐색/장착/애니메이션 검증은 미완료.
- 다음: 사용자 빌드 → 에디터 열기 → canonical 위젯 컴파일 → 진입/탐색/장착/정보/PP/복귀·재진입 검사.
- 아웃라인 잔여 입력 제거는 crash 원인을 해결하고 별도로 검토할 후속 항목이며 이번에 재시도하지 않았다.

01_Handoff.ko.md에 현재 경로·실제 적용 설정·테스트 순서가 있다. 백업/증거 경로와 설계 결정은 02_AI_Spec.ko.md를 따른다.


## 23:09 KST 복구 확인

- 대상: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryScreen.
- PlayerPanel의 정식 클래스 참조와 HorizontalBoxSlot Fill(1), 양방향 정렬 Fill, padding 0을 PIE 종료 상태에서 컴파일·저장했다. 로그 saved True 및 BS_UP_TO_DATE 확인.
- 에디터 재시작 이후 신규 PIE에서 인벤토리를 열고 active True, PlayerPanel 유효, 슬롯 Fill(1) 확인. 복구 전 왼쪽 쏠림은 Automatic 슬롯 너비가 원인이다.
- 현재 Inventory 폴더 직속 uasset 18개에서 /Game 패키지 경로의 Refac import 문자열 미검출. 이 검사는 전체 프로젝트/패키징 검증이 아니다.
- 런타임 슬롯 편집 후 PIE 종료 시 TransBuffer 참조로 발생한 크래시는 에디터 재실행으로 복구했다. PIE 객체를 편집하는 검증은 재시도하지 않았다.
- 사용자는 현재 PIE에서 화면 폭에 맞게 인벤토리가 배치되는지 확인하고, 엘리/무기/버스트/스겟 전환 및 닫기·재진입을 확인한다. 전체 동작 검증 완료 주장은 하지 않는다.
