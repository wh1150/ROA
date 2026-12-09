# AI 인수인계
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 기존 사용자 미커밋 변경 포함.

## 범위와 구조
요청은 스킬 상세를 선택 노드 옆의 관련 스킬을 덜 가리는 쪽에 배치하는 것. 수정은 TerSkillScreenWidget/TreeWidget 각 h/cpp. 사용자 WBP 에셋은 읽기만 했고 현재 FollowNode/DetailBox OverlaySlot/SkillDetailOverlay parent Overlay_163을 확인했다. 다른 슬롯/카메라/입력/상세 데이터 정책은 그대로.
Screen::FindDetailFollowPosition은 노드 절대rect를 배치 LayerGeometry 로컬로 옮기고 좌우 후보를 화면 안에 clamp한다. Tree::GetDetailPanelOcclusion은 해당 좌우 박스의 가림 비용(X=left,Y=right)을 반환한다. 선택 노드 변경 시 최저 비용, 동일노드에서는 SideSwitchThreshold를 넘어서 개선될 때만 방향 변경. 타이일 때 기존 PreferRight.
UpdateDetailPlacement FollowNode 경로는 SkillDetailOverlay가 있으면 부모geometry와 DetailBox의 layout rest좌표를 이용해 render translation 적용. Canvas fallback도 동일 후보 선택 함수를 사용. 위치가0.5UMG 이상 바뀔 때만 setter. NodeOffset 수동 배치는 보존.

## 관계/비용/캐시
Tree Entries의 ParentIndex가 항상 부모 선행인 규칙 이용. 선택 노드→조상 거리를 먼저 넣고 나머지를 부모 거리+1로 한 번 순회해 그래프 최단거리 계산. 다른 루트는 INDEX_NONE. 선택 자체 Weight=SelectedWeight, 다른노드=1+RelatedWeight/(1+Distance), 다른루트=1.
노드rect에Padding 추가, 패널 겹침면적/노드면적을 비용으로 사용. 겹치지 않는 배치도 판정하도록 작은 Area/(Area+centerDistanceSquared)*ProximityWeight 추가. 화면 밖/숨김 노드 제외. 노드 절대geometry는 기존 GetLatestNodeGeometry(Painted cache)를 재사용.
관계 거리 배열은 선택 변경/RebuildTree만 갱신. 가림점수는 후보rect/Layer크기·위치·절대크기/paint된 ScrollOffset·Zoom/설정이 그대로면 재사용. 선택/RebuildTree 시 캐시 무효화. 정지 화면에서 매프레임 전체노드 가림 재평가 없음. 노드 배치를 런타임에 외부에서 직접 변경하면 기존 트리 RebuildTree로 레이아웃/캐시를 갱신해야 함.
추가 Tick/Timer/async loading/MID/위젯 생성 없음. 기존 NativeTick 배치 경로에서 동작. 실제 성능은 미측정.

## 후속
기존 CDO DetailPlacement=FollowNode로 확인되어 BP 모드 변경은 필요하지 않음. 신규 BP 속성은 빌드 후 표시. 공개 이름/타입/기존 값 변경 없음. UUserWidget::Padding 이름 충돌을 피해 새 helper 인자는 AvoidancePadding. 엔진 FVector2D Min/Max 및 FGeometry AbsoluteSize, FBox2D 비교 API 정적 확인. 빌드/UHT/PIE 미실행.


## 2026-11-19 코드 정리
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 화면 배치 멤버 구현은 TerSkillScreenDetailPlacement.cpp, 트리 관계/가림 평가 멤버는 TerSkillTreeDetailPlacement.cpp로 이동. 클래스/알고리즘/BP 설정은 그대로. 정리 후 빌드/PIE 미실행.
# 스킬 상세 키 힌트 라우팅

develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

화면 선택 이벤트는 대상 상세 위젯을 포함한 메시지를 보낸다. 상세 위젯은 수명에 맞춰 구독하고 기존 ViewModel의 스킬 정의를 사용한다. `KeyHintText`의 기존 파싱과 리치 텍스트 문법을 유지하며 공백은 전체 힌트 레이아웃을 접는다.

## 스킬 키 연속 입력 횟수

기준 develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

스킬 상세가 기존 key 태그에 skillcount 속성을 붙인다. 데코레이터는 DefaultGame의 스킬 위젯 소프트 클래스를 사용해 중첩 키 힌트에 InputAction과 인덱스를 넘기고 횟수 SkillMultiply를 갱신한다. 상세 위젯이 비동기 로딩 핸들을 소유하고 완료 후 텍스트 레이아웃을 갱신한다.

2026-12-09 KST · develop / 266a89c99 · 미커밋. GSC의 태그 직후 x4와 공백 뒤 X4를 모두 인식하고 Slate가 읽을 수 있는 속성 이름을 사용한다. 실제 Burst4 데이터와 파싱 대조 완료. 빌드·PIE 미실행.

2026-12-09 KST · develop / 266a89c99 · 미커밋. 스킬 엔트리 인스턴스의 기본 mouse_left 아이콘을 해제하고 실제 액션 매핑을 적용한다. Weapon1과 Weapon2가 각각의 아이콘을 표시하는지 PIE에서 확인할 수 있다. 빌드·PIE 미실행.
