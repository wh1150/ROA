# 포션 HUD

퀵슬롯의 남은 사용 횟수를 메시지 라우터로 받아 MVVM으로 표시한다.
충전형 포션은 인벤토리 스택 수(보통 1)가 아니라 CurrentCharges를 표시한다.

- ViewModel: TerQuickBarViewModel, RemainingUses.
- 구독: StartListening(소유 PlayerController, 슬롯 인덱스). 슬롯은 0부터 시작한다.
- 해제: HUD Destruct에서 StopListening.
- 표시 목적지: TerPotionWidget.SetPotionCount. BP에 PotionEntries Dynamic Entry Box를 배치한다.
- 엔트리 클래스·크기·간격·이미지·머테리얼은 BP에서 정한다. C++은 수량 차이만 증감한다.

## BP 설정

- `UI/Hud/MainHUD/WBP_PlayerPosionWidget`의 Class Defaults → `Potion | Quick Slot` →
  `Quick Slot Index`로 표시할 슬롯을 선택한다. 기본값 0, 두 번째 슬롯은 1이다.
- `PotionEntries`의 Entry Widget Class는 `WBP_PlayerPotionEntry`다. 가로 배치, 간격 10,
  Designer Preview Entries 3이다. 런타임에는 실제 수량을 따른다.
- 막대 한 개 외형은 `WBP_PlayerPotionEntry`의 `Image_37` Brush에서 수정한다.
  기존 머테리얼과 Pixel Snapping Disabled를 유지했다. 새 머테리얼도 이 Brush에 지정한다.
- View Binding: `TerQuickBarViewModel.RemainingUses → Self.SetPotionCount`.
  Construct에서 소유 플레이어와 QuickSlotIndex로 구독하고 Destruct에서 해제한다.

HUDTest PIE에서 실제 포션 사용 3→2, 재충전 3, 빈 슬롯 0, 슬롯 복귀 초기 스냅샷을 확인했다.
엔트리 수가 같으면 기존 인스턴스를 유지한다. 패키징 실행 검증은 하지 않았다.

## 생성·소멸 블링크

`WBP_PlayerPosionWidget` Class Defaults → `Potion | Blink`에서 생성/소멸 Duration(초)와
Count(횟수)를 각각 조절한다. 기본값은 각각 0.3초, 3회다. Duration 0은 즉시 전환한다.
새 막대만 생성 블링크하며, 줄어든 막대는 소멸 블링크 완료 후 제거된다.
소멸 도중 충전되면 같은 엔트리의 제거를 취소한다. 월드 정지·시간 배율을 따른다.
