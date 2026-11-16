## 2026-11-14 · 메뉴와 HUD 공통 연출 갱신

기준은 develop / 3af4e63d8 및 기존 미커밋 변경이다. 갱신 2026-11-14 KST.

퍼스메뉴의 강조는 기존 공용 스킨 WBP의 Anim_Highlight에서 편집한다. 인벤토리 선택 바의 점멸은 WBP_InventoryWidget의 WGA_SelectionBar_Appear/Disappear에서 편집한다. 선택 바 이동은 기존 커브와 현재 목록 행 좌표를 따른다. HUD 및 TargetInfo는 기존 월드 시간 기준을 사용한다. 새 BP 작업이나 View Binding 변경은 필요 없다.

# 공통 UI 연출 — 사용 안내

`TerUIEffectLibrary`는 타겟·아머·인벤토리에서 공유하는 계산 함수 모음이다.
BP 노드는 `UI > Effects > Text / Blink / Curve / Line / Corner Scan`에서 찾는다.
위젯 생성, 레이아웃, 자동 Tick, 대상 탐색은 하지 않는다. 기존 UI의 BP 구성은 그대로 사용한다.

## 블링크

- `Get Blink Pulse`: 진행도 0~1, 횟수 → 부드러운 알파. 시작과 끝은 1이다.
- `Get Toggle Blink`: 진행도, 횟수, Start Visible → 0/1 알파. 마지막 상태는 호출자가 확정한다.
- `Get Text Appear Alpha`: 경과 초/지속 초/주기 → 생성 알파. 시작 전 0, 완료 후 1이다.

반환값을 Text/Image/Border/애니메이션 대상 위젯의 `Set Render Opacity`에 연결한다.
여러 오브젝트에 같은 시간을 주면 동기화되며, 시작 지연을 빼서 넘기면 시간차가 난다.
기존 불투명도를 유지해야 하면 원래 알파에 반환값을 곱한다. 부모 알파와 중복 곱하지 않도록 한다.
이미지/텍스트 선택이나 위젯 구성은 BP가 담당한다.

## 복호화

1. 원문·셔플 문자·시드가 바뀌거나 재시작할 때 `Prepare Text Decode`를 호출한다.
2. 반환 `TerUITextDecodeCache`를 해당 위젯 BP 변수에 보관한다.
3. 셔플 갱신 시각에 `Evaluate Text Decode(Cache, Progress)`를 호출하고 Text에 반영한다.
4. Progress=1에서 최종 문자열을 반영하고 다음 시작까지 갱신을 중단한다.

유니코드 글자 경계를 유지하고 공백은 복호화하지 않는다. 복원은 30%부터 시작한다.
같은 시드는 복원 순서를 유지한다. 간단한 `Make Scrambled Text`도 있지만 매 호출 글자 분리가
필요하므로 지속적으로 갱신할 때는 캐시 방식을 사용한다. 기본 미복원 알파와 완료 블링크 정책은
각 UI 설정에 남겨두었다. 공통 함수가 서로 다른 UI의 값을 강제로 같게 만들지 않는다.

## 선·코너·점

- `Build Leader Line`: 시작→꺾임→끝점의 현재 진행도 좌표를 반환한다. 역방향 지우기는 진행도를
  1에서 0으로 내린다. 화면/위젯 로컬 좌표를 섞지 말고 같은 좌표계로 전달한다.
- `Build Corner Stroke`: Min/Max, 모서리 0~3(좌상→우상→우하→좌하), 길이, Growth, Erase를 전달한다.
  Growth가 생성 길이를, Erase가 시계방향 소멸을 제어한다. Erase=1이면 빈 배열이다.
- `Evaluate Inner Dots`: 확장 시작 기준 경과 초와 `TerUIInnerDotSettings`를 전달한다.
  Expansion/Opacity를 사용해 점을 확장·점멸·소멸시킨다. 커브는 설정 구조체에서 지정한다.
- `Build Diamond Dots`: 반경으로 네 꼭짓점 오프셋을 얻는다. 외부 박스보다 큰 반경도 허용한다.

좌표 반환 노드는 그리기 데이터만 제공한다. 기존 NativePaint/드로잉 호출에서 사용하거나 BP가
이미 배치한 요소에 적용한다. 공통 함수가 SizeBox/ScaleBox나 위젯 계층을 만들지 않는다.
C++ 호출자는 출력 배열을 멤버로 보관해 용량을 재사용한다.

## 시간·완료·취소

호출자가 시계를 관리한다. HUD는 기존 월드 DeltaSeconds/일시정지 규칙을 사용하고,
메뉴는 기존 메뉴 시계를 유지한다. 공통 함수는 타이머나 월드 참조를 만들지 않는다.
재생별 경과 시간/시드/캐시는 위젯 인스턴스마다 독립적이다. 동일 대상 중복 요청, 취소,
복귀 완료, 부모 숨김 시점은 기존 UI 상태 머신에서 관리한다.
