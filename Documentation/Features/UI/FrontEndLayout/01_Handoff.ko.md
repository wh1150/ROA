# FrontEnd 화면 레이아웃

기준 develop / 26ee79a68 · 2026-11-29 20:09 KST · 미커밋 변경 포함

메인 메뉴, 일시정지, 시스템 메뉴, 옵션, 인벤토리 본체, 스킬 및 휴식 화면에 같은 바깥 구조를 적용했다. 디자이너에서 수평 여백과 수직 여백은 LayoutLeftPadding, LayoutRightPadding, LayoutTopPadding, LayoutBottomPadding의 SizeBox에서 편집한다. 초기값은 좌우 각각 96, 위 40, 아래 48 UMG 단위다.

LayoutHeader와 LayoutFooter의 높이는 화면에 따라 조절한다. 중앙 Body는 남는 높이를 채우며, 배치에 필요한 이름은 Header, Footer, LeftSide, MiddleSide, RightSide를 사용한다. 인벤토리의 기존 가로 콘텐츠는 Body 안의 MiddleSide에 있다.

다른 해상도에서 화면별 제목, 내용, 키 힌트가 잘리지 않는지 확인한다. 옵션에서 선택 및 키 재설정 팝업이 열린 상태, 스킬에서 상세 패널이 열린 상태, 인벤토리에서 슬롯 선택 및 조작을 확인한다.
