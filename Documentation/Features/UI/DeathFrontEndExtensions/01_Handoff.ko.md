# Death·Reboot FrontEnd Extension 연결

## 설정
- 두 기존 위젯을 유지하며 Experience → ExtensionDataAssets → WBP_TerUIFrontEndScreen 경로에서 생성한다.
- Main/HUDTest Experience의 InitialWidgets에 FrontEndScreen 호스트를 Menu 레이어로 배치한다.
- DA_HUDTestExtensions에서 WBP_DeathScreen과 WBP_Reboot 모두 `Ter.UI.Extension.MainMenu.Full`에 연결한다. Death Priority=100, Reboot Priority=200.
- 별도 Extension_Death / Extension_Reboot 포인트는 사용하지 않는다.
- FrontEndScreen의 기존 UIExtensionPointWidget_Full: EntryBoxType=Overlay, 엔트리 가로/세로 Fill, 슬롯 Padding=0, SpacingPattern=[(0,0)].
- 엔진은 Overlay의 SpacingPattern이 비어 있으면 Left/Top으로 강제하므로, 0 패턴 한 개를 유지해야 한다.
- WBP_Reboot의 TransitionImage가 TV Off/Reboot 머티리얼을 표시한다. 레이아웃은 BP에서 수정한다.
- TVOffMaterial, RebootMaterial, TVOffDuration, RebootDuration 등 연출값은 WBP_DeathScreen의 Transition 설정을 유지한다.
- Experience의 별도 DeathScreenClass / Death 위젯의 RebootWidgetClass는 더 이상 사용하지 않는다.
- Death: AutoActivate 해제. Set Visibility On Activated/Deactivated 사용. 활성화 시 SelfHitTestInvisible, 종료 시 Collapsed.
- 호스트 InputConfig는 Default로 자체 입력 모드를 요구하지 않는다.

## 동작
GAS State_Dead 감지 → 주입된 Death 활성화 → 리스폰 수락 → Reboot 인스턴스의 TV Off → 덮인 상태 유지 → Pawn/로딩 준비 → Reboot → Collapse.
컨트롤러는 주입된 인스턴스의 약한 참조만 보유하고 상태/진행도를 전달한다. Death/Reboot 직접 CreateWidget·Menu Push·Viewport Add는 제거했다. 일반 세이브 로드의 검정 커버는 기존 경로를 유지한다.
이번 변경은 모든 트리거의 메시지 라우터 이관 작업이 아니다. 기존 사망 GAS 판정과 리스폰 입력 준비·전환 완료 메시지를 유지한다.

## 공용 텍스트 복호화
- WBP_DeathScreen → Class Defaults → Ter / Death / Text Reveal: Text Reveal, Error Text Start Delay, Error Text Interval, Title Reveal Delay.
- WBP_Reboot → Class Defaults → Ter / Reboot / Text Reveal: Text Reveal.
- Text Reveal 구조에서 Duration, Shuffle Interval, Unresolved Opacity, Appear Blink Duration, Blink Interval, Complete Blink Duration, Characters를 조절한다.
- 오류 제목/설명/생성 로그/리스폰 안내 텍스트가 공용 RevealWidgetText를 사용한다. DeathIntro의 해당 텍스트 RenderOpacity 4개 트랙만 제거하여 공용 연출과 충돌하지 않게 했다. 배경·ErrorPulse·HintReveal은 유지한다.
- Reboot 로그는 종료 페이드 시작(진행도 80%) 전에 완료할 수 있도록 줄별 시작 시간을 배분한다. 긴 복호화 설정이 전체 RebootDuration보다 길면 전체 화면 종료가 먼저 올 수 있으므로 RebootDuration과 함께 조절한다.

## Death 월드 노이즈
WBP_DeathScreen → Class Defaults → Ter / Death / World Noise에서 Material, Start Strength, End Strength, Duration(실제 초), Curve를 설정한다. Material=None 또는 Duration=0이면 생략한다. 기본 BP 설정은 1.8→0, 0.9초.
MI_DeathWorldTornNoisePP에서 ShiftPixels(가로 이동), RowDensity(줄 밀도), JitterRate(초당 패턴 교체), CenterInfluence(중앙 노이즈), TearCount/TearWidth/TearShiftPixels(긴 찢김), ChromaticPixels(색수차), DropoutStrength(순간 암전)을 조절한다. 자산 위치는 /Game/Ter/VFX/Screen/DeathNoise.
화면의 월드·캐릭터·하늘을 함께 처리하며 UI는 기존 노이즈 경로를 유지한다. Death 활성화에 맞춰 시작하고 종료/화면 해제 시 정리한다.

### 강한 HUD 피격 계열 스타일
사용자 요청에 따라 TV 점 잡음은 넣지 않고, 기존 HUD 피격 계열의 수평 찢김/RGB 분리/짧은 드롭아웃을 월드 전체에서 강화했다. MI 기본 오버라이드: ShiftPixels=450, CenterInfluence=1, TearCount=8, TearWidth=8, TearShiftPixels=220, ChromaticPixels=9, DropoutStrength=.8, JitterRate=30. Death BP 시작 강도=1.8, 기간=.9초. 머티리얼 알고리즘과 UI 레이어는 유지한다.

## 화면 실행 지연
카메라 메시지 헤더의 구조체 종료 구문 누락을 복구했다. BP 설정과 런타임 연출 동작은 변경하지 않았다.

WBP_DeathScreen → Class Defaults → Ter / Death / Timing → Activation Delay(실제 초). 기본 0초는 기존처럼 즉시 표시한다. 배경·복호화·월드 노이즈가 함께 대기 후 시작한다. 기존 Intro Start Delay는 화면 활성화 후 배경이 완료된 뒤 텍스트를 기다리는 별도 설정이다. 리스폰 입력 준비 시간은 이 속성으로 바뀌지 않는다.

## 리스폰 후 입력 복귀
WBP_TerUIFrontEndScreen의 Class Defaults → UI / Input → Input Config는 Game으로 설정한다. 상시 활성 FrontEnd 호스트는 게임 입력의 기본값을 제공하며 실제 메뉴의 Menu 설정은 해당 메뉴가 우선 적용한다. 사용자가 직접 Game으로 지정한 뒤 리스폰 조작 정상 복귀를 확인했다.
