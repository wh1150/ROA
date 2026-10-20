# 아머 게이지 사용법

2026-10-20, develop 기준.

기존 아머의 CurrentArmor/MaxArmor 메시지 및 TargetInfo ViewModel 경로를 그대로 사용한다.
보스 BP의 Armor 컴포넌트 → Combat → Armor → Armor Entries → 각 항목 Max Armor에 실제 최대치를 설정해야 한다. Max Armor=0이면 생성 시부터 파괴 상태이므로 칸은 생성되지 않고 아머 인포는 숨겨진다. UI의 Armor Per Cell은 이 전투 최대치를 대신하지 않는다.
WBP_ArmorInfoLayout의 Class Defaults → Target Info → Armor → Gauge → Armor Per Cell에서 한 칸의 수치를 지정한다. 기본 100, 최소 1이다. 런타임 단위 변경은 Armor Info ViewModel의 SetArmorPerCell을 호출한다.

칸 수는 ceil(MaxArmor / ArmorPerCell)이다. 피해를 받아도 빈 칸 공간은 유지한다.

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
