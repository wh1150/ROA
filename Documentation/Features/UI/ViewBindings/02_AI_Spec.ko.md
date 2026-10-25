# UI View Binding 설계

## 요구사항과 범위

- 2026-10-24: UI 코드 정리 및 HUD/TargetInfo/Inventory의 C++ 표시 구독을 BP View Binding으로 이전한다.
- 기존 메시지 라우터, GAS 델리게이트, ItemInstance, EquipmentViewModel을 재사용한다.
- 장착 규칙·게임플레이 객체·BP 레이아웃·디자인은 변경하지 않는다.

## 책임

- ViewModel: 게임 상태 수신, 표시용 데이터와 FieldNotify 제공.
- BP: ViewModel 생성 또는 Manual 주입, 수명 구독 시작/종료, 어느 필드를 어느 위젯/연출 함수에 연결할지 결정.
- C++ 위젯: 입력 상태, 리드라인/위치 계산, 복호화·게이지 보간 등의 알고리즘 제공.

Inventory의 native Candidates 구독과 SetListItems 갱신을 제거한다. EquipmentViewModel.GetInventoryListItems는 전신샷의 전체 원본 ItemInstance 또는 선택 부위의 후보 ItemInstance를 반환한다. 기존 BP 엔트리의 ItemInstance 계약을 유지한다. 출력 배열은 소스·선택 변경 시 계산하고 동일하면 FieldNotify를 보내지 않는다. 모델 소유자는 WBP이며 Destruct의 StopListening에서 소스와 캐시를 해제한다.

TargetInfo는 GetHealthText/GetMarkerSummary/GetShieldSummary를 제공하고, BP View Binding이 native SetTarget… 텍스트 함수에 전달한다. 기존 OnInfoChanged는 대상 변경·기하 상태·BP Manual 소스 주입을 위한 이벤트로 유지한다. 거리 문자열은 움직이는 두 대상에서 계산하는 기존 공간 표시 경로를 유지한다.

ArmorInfo는 모델 소스 교체 이벤트만 BP에 알리고 현재 아머·최대 아머·칸 수·표시 단위·이름·수치 텍스트의 native FieldNotify 구독을 제거한다. BP View Binding은 해당 SetArmor… 함수들을 호출한다. 이 함수들은 기존 복호화/보간 경로를 사용한다. Signal Loss와 가로/세로 레이아웃 전환은 이미 표시 중인 상태에서 계속 진행한다.

기존 deprecated shield 모델/아이콘 호환 API는 현재 아머 게이지와 별도이며 이번 표시 연결 이전의 대상이 아니다. 현재 아머 모델의 Shields는 비어 있고 이 경로는 실행되지 않는다.

## 검증

정상 UHT/C++ 빌드 → 변경 WBP 컴파일 → 기존 TargetInfo 자동화 → 실제 L_HUDTest PIE의 4부위 필터/포커스/장착/Back/목록 갱신을 확인한다. native 단독 알고리즘 검사는 바인딩 목적지 함수를 명시 호출하고, 실제 WBP 검사는 저장된 View Binding이 모델 변경을 수신하는지 확인한다.
