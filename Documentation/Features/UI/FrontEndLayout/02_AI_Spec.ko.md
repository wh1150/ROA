# 레이아웃 구성과 에셋

기준 develop / 26ee79a68 · 2026-11-29 20:09 KST · 미커밋 변경 포함

공통 계층은 기존 루트 Overlay → LayoutHorizontal → 좌측 SizeBox · LayoutCenter Overlay · 우측 SizeBox → LayoutVertical → 위 여백 · LayoutHeader · Body · LayoutFooter · 아래 여백이다. 중앙 Overlay와 Body는 각 방향에서 나머지 공간을 채운다. 구조용 위젯은 자식의 입력을 전달한다.

대상은 PauseMenu/WBP_MainMenu, WBP_PauseMenu, WBP_SystemMenu, WBP_Options, Skill/WBP_SkillScreen, Inventory/WBP_InventoryWidget, Rest/WBP_RestMenu다. 루트 Overlay가 없던 PauseMenu와 SystemMenu는 기존 배경 Border를 형제로 유지한다. Options의 ChoicePopup과 RebindModal은 마지막 Overlay 슬롯으로 보존한다. SkillUIViewport와 SkillDetailOverlay는 전체 화면 레이어로 남긴다. 인벤토리 화면 셸은 본체 WBP를 계속 사용한다.

화면 전체를 차지하는 UI Extension 호스트, 사망·재부팅 연출, 가이드, 모달 팝업 및 개별 행은 별도 구조를 유지한다. C++와 기존 입력·액션 위젯 이름은 유지했다. 저장 전 원본은 Saved/FrontEndLayoutBackup에 백업했다.
