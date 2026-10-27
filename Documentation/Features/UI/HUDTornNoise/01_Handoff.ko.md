# HUD 가로 찢김 노이즈

피격은 약하게, 쉴드 완전 파괴는 중간, 사망은 강하게 실행한다. 실제 전투 결과에서 Ter.Player.UI.HUD.Noise 메시지를 발행하고 루트 HUD가 자신의 Avatar 메시지만 수신한다. 메뉴·모달·월드 화면은 이 효과에 포함되지 않는다.

## BP 설정

WBP_TerUIRootLayout의 부모 TerHUDNoiseRootLayout → HUD|Noise:
- Noise Material: MI_HUD_TornNoise.
- Shielded Hit Noise: 쉴드가 남아 있는 피격. 네이티브 기본값 0.22 / 0.3초이며 기존 BP 튜닝값을 우선한다.
- Unshielded Hit Noise: 쉴드 없는 체력 피격. 네이티브 기본값 0.35 / 0.4초.
- Shield Break Noise: Strength 0.55 / Duration 0.65초.
- Death Noise: Strength 1 / Duration 1.5초.

BP의 HUDNoiseRetainer 아래에 HUDGroup을 배치한다. MenuLayer/ModalLayer는 바깥에 둔다. C++은 위젯을 생성하거나 재배치하지 않는다.

MI_HUD_TornNoise는 UI/Style/Materials/Instances/HUD에 있다.
- OuterShiftPixels: 주변부 가로 찢김 거리(px).
- RowDensity: 세로 방향 노이즈 행 밀도.
- JitterRate: 초당 패턴 변경 횟수.
- CenterTearCount: 중앙을 가로지르는 얇은 찢김 개수(기본 4).
- CenterTearWidth: 중앙 찢김 두께(px).
- CenterShiftPixels: 중앙 찢김 이동량(px).
- CenterClearRadius / EdgeFullRadius: 중앙 선명 구역과 주변부 강도 범위.
- DropoutStrength: 주변부 가로 조각의 순간 누락 강도.
Runtime 그룹은 재생 코드에서 제어한다.

강한 효과 중 더 약한 메시지는 무시한다. 동일/더 강한 효과는 마지막 이벤트 기준 재시작한다. 월드 일시정지/시간 배율을 따른다. 끝나면 외곽 Retainer를 우회해 평상시 캡처 비용을 없앤다.

BP에서 수동으로 연출을 확인할 때 루트의 Request Noise(Event)를 호출하면 같은 Avatar/메시지 라우터 경로로 실행한다. 게임플레이는 기존 전투 컴포넌트가 자동 발행하므로 추가 연결하지 않아도 된다.

## 색수차

MI_HUD_TornNoise → Chromatic Aberration → ChromaticPixels로 찢김 부위의 RGB 분리 거리(px)를 조절한다. 기본 2.5, 0이면 색수차 샘플을 생략한다. 전체 화면에 색수차를 더하지 않고 주변부 노이즈 조각과 중앙의 얇은 찢김만 따른다. 피격/파괴/사망 강도와 감쇠를 공유한다.

## 쉴드 유무에 따른 피격 단계

HUD|Noise의 Shielded Hit Noise는 기존 Hit Noise의 저장값을 그대로 사용한다. Unshielded Hit Noise는 쉴드가 없는 체력 피격이며 신규 기본값 Strength=0.35 / Duration=0.4초다. Shield Break Noise / Death Noise는 기존 값을 유지한다.
전투 결과의 남은 재생 쉴드로 피격 단계를 구분하며, 쉴드를 소진한 타격은 일반 피격 대신 Shield Break로 발행한다. 치명타는 Death가 우선한다.

## 사망 HUD 종료
WBP_TerUIRootLayout → HUD → Death의 Death Blink Duration(초), Death Blink Count로 조절한다. 소유 플레이어 Death 메시지로 HUDNoiseRetainer 전체를 공통 블링크 후 Collapsed 처리한다. HUDLayer와 HUDWidgets 안의 타겟·아머·락온도 포함하며 Menu/Modal은 유지한다. 사망 후 약한 피격 메시지는 무시하고 새 Pawn으로 교체 시 표시 상태를 초기화한다.

코드 정리 후에도 BP 속성·위젯 계층·연결 방법은 동일하다. 노이즈 MI가 없어도 사망 블링크는 동작한다. 사망 종료가 노이즈 지속시간보다 빠르면 HUD 숨김과 함께 노이즈 캡처도 종료한다.
