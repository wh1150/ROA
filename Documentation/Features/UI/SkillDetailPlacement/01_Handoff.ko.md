# 스킬 상세 패널 관련 노드 회피
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 기존 사용자 미커밋 변경 포함.

## 동작
선택 노드의 왼쪽/오른쪽에 패널 후보를 만들고 화면 여백 안에 제한한다. 실제 보이는 스킬 노드와 겹치는 면적을 비교하되 선택 노드 자체, 부모·자식 등 그래프 연결 거리가 가까운 노드에 높은 비용을 줘 관련 스킬들을 덜 가리는 방향을 고른다. 겹침이 비슷하면 관련 노드가 덜 밀집한 쪽을 우선한다. 같은 노드를 보는 동안 작은 비용 차이에는 좌우를 뒤집지 않는다.
현재 WBP는 DetailBox가 Canvas가 아니라 Overlay 슬롯이다. 기존 FollowNode는 Canvas 슬롯을 요구해서 작동하지 않던 부분도 수정했다. Overlay에서는 SkillDetailOverlay RenderTranslation을 이용해 위치만 바꾸며 WBP 레이아웃/계층/크기는 유지한다. Docked/NodeOffset 수동 모드도 유지한다.
좌우 두 후보 중 더 적게 가리는 쪽을 찾는 방식이며, 패널이 화면보다 크거나 양쪽 모두 노드가 밀집하면 모든 노드를 완전히 안 가릴 수는 없다.

## BP 설정
/Game/Ter/UI/FrontEnd/Skill/WBP_SkillScreen > Class Defaults > Skill UI > Detail Panel:
- Detail Placement: Follow Node. 현재 에디터에서 이미 FollowNode임을 확인했다.
- Detail Avoid Related Skills: 기본true.
- Detail Node Gap / Screen Margin / Vertical Anchor: 노드 간격과 화면 여백, 세로 기준.
- Detail Avoidance Padding: 노드 보호 여백, 기본12 UMG 단위.
- Detail Related Weight: 연결된 가까운 스킬 보호 정도, 기본8.
- Detail Selected Weight: 선택 노드 보호 정도, 기본50.
- Detail Proximity Weight: 겹치지 않을 때 밀집 방향 회피 정도, 기본0.1.
- Detail Side Switch Threshold: 같은 노드에서 방향을 바꿀 최소 비용 차이, 기본0.25.
기존 PreferRight는 자동 모드에서 비용이 같을 때의 우선 방향이다. 자동 회피를 끄면 기존 공간 여유 우선 동작이다.
C++ 빌드/에디터 재시작 후 적용된다. 별도 WBP 노드/슬롯 변경, 부모 교체, ViewModel/View Binding 변경은 없다. 데이터 표시가 아닌 화면 geometry 배치 변경이다.

## 확인 순서
정적 검토와 실제 WBP 배치/모드 조회만 수행했다. 빌드/PIE는 미실행.
빌드·재시작 후 왼쪽/오른쪽/상단 분기에서 노드를 선택해 관련 노드를 덜 가리는 쪽인지 확인한다. 부모/자식/형제 선택, 줌/스크롤 전환 중 좌우 떨림, 화면 가장자리 및 다른 화면비, 반복 열기를 확인한다. 필요하면 RelatedWeight/Padding으로 보호 범위를 조절한다.
