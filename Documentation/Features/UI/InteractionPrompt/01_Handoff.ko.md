# 상호작용 코너·리드라인 안내

범위 안의 상호작용 대상마다 ㄱ자 코너를 동시에 점멸 표시하고 대상 크기로 축소한다.
실행 가능한 대상 중 화면 중앙에 가장 가까운 대상 하나만 리드라인과 입력 키·문구가 표시된다.
범위를 벗어나면 전체가 점멸한 뒤 제거된다. 점멸·선·코너 계산은 기존 UI 공통 함수를 사용한다.

배치는 HUD Full Extension으로 연결한다. 입력 안내의 구성·크기·서체는 위젯 BP가 소유한다.
대상 오른쪽을 우선하며 화면 공간이 부족하면 왼쪽으로 옮긴다.

실제 후보 탐색 범위와 실행 가능 판정은 기존 Interaction Component와 Ability를 따른다.
F는 화면 안내가 표시된 대상의 옵션을 실행한다. 휠은 해당 대상의 복수 옵션을 순환한다.
화면 밖·카메라 뒤 대상은 중앙 선택에서 제외한다. 선택 대상은 별도 강조색을 사용한다.

입력 안내에는 `IA_Interact`를 BP에서 지정한다. Enhanced Input의 현재 키 매핑과 Common Input의
입력 장치를 사용하며, 지원 아이콘이 없거나 로딩 중이면 실제 키 이름을 텍스트로 표시한다.
기존 메인메뉴의 고정 UI 키 힌트는 InputAction을 지정하지 않아 종전 방식대로 동작한다.

## BP 설정

`/Game/Ter/UI/Hud/Interaction/WBP_InteractionTarget`의 Class Defaults:

- Interaction → Layout → Box Scale: 최종 박스 배율. 기본 0.8이며 작을수록 박스가 작아진다.
- Box Padding: 배율 적용 후 추가되는 X/Y 패딩. 음수면 더 안쪽으로 들어간다.
- Interaction → Animation → Start Scale: 등장 시 최종 박스 대비 배율, 기본 1.15.
- Shrink Duration: 블링크 이후 축소 시간(초), 기본 0.12.
- Shrink Curve: Float Curve. X=0~1 진행도, Y=0~1 도착률. 미지정이면 선형.
- Appear Blink Duration / Exit Blink Duration / Blink Count: 등장·소멸 점멸 시간과 횟수.
- Leader Duration: 축소 종료 후 선이 연결되는 시간. 문구는 선이 연결된 뒤 표시된다.
- Interaction → Style → Corner Thickness / Leader Thickness: 각각의 선 두께.

입력 안내 외형은 `WBP_InteractionKeyHint`, 문구 배치는 `WBP_InteractionTarget`의 PromptPanel에서 수정한다.
`WBP_InteractionKeyHint`의 View Bindings에서 `ActionText → InteractionHint.Text`,
`Description → InteractionInfo.Text`를 연결한다. 행동명은 InteractionAction의 Verb,
설명은 대상의 기존 ScannableInfo.Description을 메시지 라우터로 전달한다.
PromptPanel은 위치·알파 적용용이며 배경색은 투명하게 둔다. 별도 어두운 배경을 덧씌우지 않는다.
BP 위젯 트리를 사용하는 키 힌트의 아이콘 크기·텍스트 스타일은 Designer 값을 유지한다.
`DA_HUDTestExtensions`의 HUD.Full에 `WBP_InteractionHUD`를 등록했다. 별도 Experience는 이 Extension
데이터를 사용하거나 동일 위젯을 자신의 HUD.Full에 등록해야 한다.

## HUDTest 테스트

`L_HUDTest` 시작 지점 앞의 `TEST_InteractionPrompt` 폴더에 큐브 3개가 있다.
`TEST_Interaction_A`, `TEST_Interaction_B`는 실행 가능하며 화면 중앙에 가까운 하나에 선·키 안내가 뜬다.
`TEST_Interaction_CornersOnly`는 옵션이 없어 꺾쇠만 뜬다. 접근·거리 이탈·카메라 회전으로 확인한다.
F로 실행하면 `TEST Interaction executed`를 출력한다. 지급·저장·전투 수치는 변경하지 않는다.
테스트 액션은 `UI/Hud/Interaction/TEST/BP_TEST_InteractionAction`이며 기존 액션의 기본 판정을 쓴다.
기존 Ch1 맵의 휴식 오브젝트는 수정하지 않았다.

락온 또는 인벤토리 활성 중에는 상호작용 꺾쇠·리드라인·키 힌트 전체를 숨긴다.
기존 후보 갱신 주기(0.1초)에서 상태를 확인하여 라우터로 전달한다. 둘 다 해제되면 다시 표시한다.
실제 실행 옵션과 입력 판정은 이 표시 제한 때문에 제거하지 않는다.
