# 획득 알림 목록 구현 인수인계

2026-11-30 KST · develop `71dce9138` 기준 미커밋 변경.

MinorEntry는 수동 소스 `AcquiredItem`을 사용한다. `UTerAcquisitionBannerEntryWidget::SetEntry`가 행 단위 `UTerItemEntryViewModel`을 생성하거나 재사용한다. 이름은 `NameText.Text`, 수량은 `Conv_IntToText`를 거쳐 `QuantityText.Text`에 단방향 연결한다. 수량 1에서는 곱셈 기호와 수량을 숨긴다.

`QuantityText`는 텍스트 바인딩 경로의 위젯 참조이므로 네이티브 `BindWidgetOptional`에 `BlueprintReadOnly`를 지정한다. 이벤트 그래프에서 계속 접근하는 `EntryHeightBox`에도 같은 접근 지정자를 둔다.

`PlayDisappear`는 WBP 퇴장 애니메이션을 재생하기 전에 현재 행 높이를 측정한다. 재생 중 `NativeTick`은 재생 진행률을 SmoothStep에 적용해 `EntryHeightBox`의 레이아웃 높이를 줄인다. 완료 델리게이트가 행을 제거하고, 재사용 시 높이 오버라이드를 해제한다. 위치와 투명도 키프레임은 WBP에서 관리한다.
