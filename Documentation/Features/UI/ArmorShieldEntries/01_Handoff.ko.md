# 아머 쉴드 Dynamic Entry Box

아머 ViewModel의 Shields 목록에 맞춰 C++이 아이콘을 생성·갱신한다.
특수 1·강 2·약 3이면 해당 순서로 6개를 표시한다. 숫자 텍스트용 속성은 추가하지 않는다.
피격 시 기존 아이콘이 파괴·디졸브되고, 완료되면 제거된다. 복구 시 아이콘이 추가된다.

## BP 설정

- WBP_ArmorInfoVerWidget / WBP_ArmorInfoHorWidget: 기존 ShieldEntries를 유지한다.
- ShieldEntries의 Entry Widget Class: WBP_ArmorShieldIcon 또는 원하는 아이콘 위젯 BP.
- 아이콘 BP 내부에는 Image 타입의 `ShieldImage`가 필요하다.
- 크기·패딩·가로/세로·Entry Spacing은 각 BP Designer에서 설정한다.
- WBP_ArmorInfoLayout의 InitializeArmorLayouts → BindArmorLayouts 연결은 유지한다.
- 같은 BP의 기존 RebuildShieldWidgets / Create Entry 루프는 제거했다. 추가 생성 연결은 필요 없다.
- 외형 속성은 ArmorInfoLayout의 Target Info > Armor > Shield 및 Colors에서 조절한다.
- Intact/Broken 텍스처와 ShieldMaterial을 비우면 아이콘 BP ShieldImage에 지정한 브러시를
  그대로 사용한다. 이 경우 종류별 색상과 파괴 페이드만 C++이 적용한다.

C++은 기존 Dynamic Entry Box의 설정으로 엔트리만 생성한다.
SizeBox·ScaleBox·패널을 생성하거나 슬롯 배치를 덮어쓰지 않는다.
