# 아머 게이지 사용법

2026-10-20, develop 기준.

기존 아머의 CurrentArmor/MaxArmor 메시지 및 TargetInfo ViewModel 경로를 그대로 사용한다.
보스 BP의 Armor 컴포넌트 → Combat → Armor → Armor Entries → 각 항목 Max Armor에 실제 최대치를 설정해야 한다. Max Armor=0이면 생성 시부터 파괴 상태이므로 칸은 생성되지 않고 아머 인포는 숨겨진다. UI의 Armor Per Cell은 이 전투 최대치를 대신하지 않는다.
WBP_ArmorInfoLayout의 Class Defaults → Target Info → Armor → Gauge → Armor Per Cell에서 한 칸의 수치를 지정한다. 기본 100, 최소 1이다. 런타임 단위 변경은 Armor Info ViewModel의 SetArmorPerCell을 호출한다.

칸 수는 ceil(MaxArmor / ArmorPerCell)이다. 피해를 받아도 빈 칸 공간은 유지한다.
278 아머는 2칸 전체와 마지막 칸 78%로 표시한다. Class Defaults → Target Info → Armor → Gauge → Animation의 Gauge Fill Duration(기본 0.2초)과 Gauge Fill Curve로 현재 표시량에서 새 수치까지 이동하는 시간을 조절한다. 0초는 즉시 반영, 커브 미지정은 선형이다. 월드 정지 시 보간도 멈춘다.

| 최대 / 현재 | 칸 수 | 왼쪽부터 표시 비율 |
|---|---|---|
| 500 / 500 | 5 | 1, 1, 1, 1, 1 |
| 500 / 450 | 5 | 1, 1, 1, 1, 0.5 |
| 500 / 350 | 5 | 1, 1, 1, 0.5, 0 |
| 550 / 550 | 6 | 1, 1, 1, 1, 1, 0.5 |

M_TileBlock의 Armor Gauge → FillRatio는 1=전체, 0=숨김이다. 오른쪽부터 알파 0으로 잘라내며 흐림/그라데이션을 사용하지 않는다. 기존 텍스처 알파·색상·격자는 보존한다. MI_TileBlock을 사용하는 다른 곳은 기본 FillRatio=1로 기존 모습이 유지된다.

BP 연결:

1. WBP_ArmorInfoLayout의 ApplyArmorGaugeCell 이벤트가 칸 위젯을 WBP_ArmorShieldIcon으로 변환한다.
2. WBP_ArmorShieldIcon.SetArmorFill이 ShieldImage → Get Dynamic Material → Set Scalar Parameter Value(FillRatio)를 실행한다.
3. 크기·간격·브러시는 기존 Designer에서 수정한다. C++은 레이아웃이나 새 MID를 만들지 않는다.

다른 칸 WBP를 사용하면 ApplyArmorGaugeCell 이벤트의 대상 캐스트/함수를 해당 BP에 맞춘다. 0 아머의 Signal Loss 동작은 유지한다.

기본 칸 색상은 MI_TileBlock의 BaseColor에 기존 Weak 쉴드의 파랑(sRGB 56, 183, 248)을 사용한다. 현재 보스 아머 구조에는 쉴드 종류별 데이터가 없다.
L_HUDTest에는 배치된 보스 두 개의 네 부위 각각 300 아머를 테스트 값으로 저장했다. 맵 인스턴스의 ArmorEntries만 변경했으며 BP_BossCrunch 클래스 기본값이나 다른 맵은 변경하지 않았다.

아머 부위 마커의 ㄱ자 여백은 WBP_ArmorInfoLayout → Class Defaults → Target Info → Armor → Marker → Corner Line Padding에서 Left/Top/Right/Bottom을 조절한다. 단위 px, 기본 0, 양수는 바깥·음수는 안쪽이다. 내부 점·배경·리드라인 기준은 유지한다. 축소 중 여백도 함께 줄어들어 기존 중앙으로 수렴한다.
같은 카테고리의 Corner Line Inset Ratio는 렌더박스 크기에 비례하는 안쪽 여백이다. 좌우는 너비, 상하는 높이 기준으로 0.1=10%이며 기본 0이다. 네 값을 모두 0.1로 주면 ㄱ자 상자의 너비·높이가 원래의 80%가 된다. 픽셀 패딩과 합산되며 이 비율 값은 양수=안쪽, 음수=바깥이다. 마주 보는 여백의 합이 1 이상으로 영역이 뒤집히면 ㄱ자는 그리지 않는다.
