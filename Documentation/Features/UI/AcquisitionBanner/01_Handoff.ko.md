# 획득 알림 목록 인수인계

2026-11-30 KST · develop `71dce9138` 기준 미커밋 변경.

`/Game/Ter/UI/Hud/Acquisition/WBP_AcquireBanner_MinorEntry`의 부모는 `TerAcquisitionBannerEntryWidget`이다. 이름과 수량은 디자이너의 View Bindings에서 확인할 수 있다. 등장 연출은 `EntryAppear`, 퇴장 연출은 `EntryDisappear`에서 편집한다. 행 높이가 줄어드는 시간은 `EntryDisappear`의 길이를 따르며, 별도 높이 트랙은 필요 없다.

에디터를 닫고 C++를 빌드한 뒤 다시 열어 MinorEntry의 WBP를 컴파일한다. `QuantityText`의 런타임 접근 오류가 해소됐는지 확인한 다음 HUD 동작을 확인한다.

빌드 후 HUD에서 수량 1인 아이템과 수량 2 이상인 아이템을 차례로 획득한다. 이름과 수량이 갱신되는지, 먼저 만료된 행이 위로 빠지며 아래 행이 따라오는지, 이후 재사용된 행이 원래 높이로 나오는지 확인한다.
