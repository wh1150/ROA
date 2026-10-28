# 인벤토리 텍스트 복호화

인벤토리 진입 효과가 끝나면 제목을 복호화한다. 소켓 목록은 각 행의 Open 지연에 맞춰 라벨을 복호화한다.
장착/선택 정보 패널의 이름은 패널 표시 또는 이름 변경 시 재생한다.
인벤토리 아이템 목록은 실제 ItemInstance 이름 설정 다음에 복호화를 호출한다.
설명·성능은 기존 ModuleScanInfo 연출을 유지하며 같은 텍스트에 두 재생기를 붙이지 않는다.
화살표 같은 조작 기호와 위젯 계층·배치는 변경하지 않는다.

## BP 조절

- WBP_InventoryPlayerWidget_Refac: Inventory > Text Reveal > Text Reveal, Reveal Text Names.
- WBP_InventoryModuleSocketEntry: Socket > Text Reveal > Text Reveal. 행 지연은 기존 Stagger Interval.
- WBP_InventoryPlayerSocketWidget_refac: Inventory > Text Reveal > Text Reveal.
- WBP_InventoryPlayerModuleWidget: Class Defaults > Inventory > Text Reveal.
  DisplayName -> Apply Item Name View Binding으로 실행하며 기존 EventGraph 데이터 노드는 제거했다.
- WBP_InventoryModuleScanInfoWidget: 기존 Reveal Duration / Row Start Interval 등의 독립 설정.

공통 설정은 Duration, Shuffle Interval, Unresolved Opacity, Appear Blink Duration,
Blink Interval, Complete Blink Duration, Characters다. 시간은 초 단위다.
다른 BP에서도 원문 SetText 다음 Reveal Widget Text를 호출하면 재사용 가능하다.
Host는 해당 TextBlock을 소유한 UserWidget이다. Delay는 재생 전 대기 시간이다.
위젯 자체 RenderOpacity를 연출 중 별도 제어하면 충돌할 수 있으므로 바깥 패널을 페이드한다.
완료하면 시작 당시 RenderOpacity를 복원한다. 색상 알파와 폰트 스타일은 변경하지 않는다.
