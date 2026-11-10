# 장갑 조각 검토

아래 BP는 조각 선택용이며 실제 몬스터 AI/파괴 로직을 사용하지 않는다. 사용자가 원하지 않는 조각 컴포넌트를 삭제하고 저장한 상태를 실제 몬스터에 반영했다.

- A: `/Game/Ter/Enemy/Walker/Blueprint/ArmorReview/BP_Walker_Armor_A_PartsReview` (원본 192조각 중 선택 97조각)
- B: `/Game/Ter/Enemy/Walker/Blueprint/ArmorReview/BP_Walker_Armor_B_PartsReview` (원본 337조각 중 선택 147조각)

BP 뷰포트에서 조각을 클릭하거나 컴포넌트 트리의 `Parts_Body`, `Parts_Left_Arm`, `Parts_Right_Arm`, `Parts_Left_Leg`, `Parts_Right_Leg`, `Parts_Head` 아래 컴포넌트를 선택한다.
`WalkerBody`는 비교용 기본 신체다. 각 조각은 원래 위치에 있으며 자동 분해/폭파되지 않는다.

남길 조각은 `A_Body_001`, `B_Left_Arm_003`처럼 컴포넌트 이름 그대로 전달한다. 머리도 별도로 선택할 수 있다.
현재 저장된 검토용 BP에 남아 있는 모든 조각을 잔류 대상으로 적용했다. 부위별 목록과 실제 메시 경로는 `ArmorRetainedParts.json`에 기록했다.

`ArmorPieceReview.json`은 최초 분리 시점의 목록이다. 메시 저장 과정에서 삼각형 번호가 재배열될 수 있어, 이번 적용은 검토용 조각의 위치·UV·재질을 원본 스켈레탈 메시와 대조해서 대응시켰다. 목록의 옛 삼각형 번호를 현재 메시 번호로 직접 사용하면 안 된다.
같은 A형은 소드 A/스피어 A에, 같은 B형은 소드 B/스피어 B에 공유된다.
검토용 BP는 Editor Only Actor로 설정돼 있다. 실제 몬스터에는 수백 개의 검토용 컴포넌트 대신 6개의 `ArmorRemnant_부위명` 스켈레탈 메시를 추가했다. 선택된 부품은 이 메시에 합쳐져 신체를 따라 움직이며, 기존 `ArmorVisual` 외장 메시에는 선택되지 않은 부품만 들어 있다. A/B의 머리 선택이 서로 달라 헤드기어의 파괴되는 메시도 A/B별로 분리했다.
