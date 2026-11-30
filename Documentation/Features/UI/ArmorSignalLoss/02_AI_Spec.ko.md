# 아머 Signal Loss 구현 설계

## 요구

사용자 확정: 전체 타겟이 아닌 각 아머의 모든 쉴드가 소진될 때 해당 인포에 표시한다.
복호화 완료 이후 1초를 유지하고 Collapsed로 끝낸다. 부모 업데이트로 재표시하지 않는다.
UI 계층과 배치 구성은 변경하지 않는다.

## 데이터

UTerArmorInfoViewModel.bDepleted는 FieldNotify 속성이다.
SetArmorData 마지막에 실제 엔트리의 3종 잔여 수로 계산한다.
깨져 디졸브 중인 Shields 배열의 길이와 구분하여 파괴 즉시 상태가 반영된다.
기존 게임플레이 → TargetVM → ArmorVM 갱신 경로를 그대로 사용한다.

## 표시 상태

UTerArmorInfoWidget.UpdateSignalLoss를 부모 UpdateArmorWidgets의 일반 배치 처리보다 먼저 호출한다.
정상은 false를 반환하여 기존 경로를 유지한다.
파괴 전환은 기존 ArmorName의 원문을 변경하고 텍스트 시계만 초기화한다.
GetTextRevealDuration의 가상 함수 재정의로 Signal Loss만 별도 시간을 적용한다.
SignalLossElapsed는 부모의 월드 delta로 갱신하며 UpdateTextReveal(0)에서 이 시각을 사용한다.
기존 복호화/글자별 알파/블링크를 재사용하고 별도 텍스트 위젯을 만들지 않는다.

SignalLossColor는 EditAnywhere/BlueprintReadWrite이며 기본 빨강이다.
실제 ArmorName에 최초 적용하기 전 FSlateColor를 캐시하고 안내 중 BP 색상 변경도 매 프레임 반영한다.
모델 교체/재생/Ver-Hor 전환/Destruct에서 원래 색을 복원한다.
캐시는 약한 위젯 참조를 사용하며 Common Text의 스타일이나 위젯 계층을 수정하지 않는다.

유지 시작은 복호화+완료 블링크와 생성 블링크+글자 지연 중 늦은 종료 시점이다.
이후 HoldDuration이 지나면 InfoPanel/자기 위젯/외부 HUDRoot를 모두 Collapsed로 전환한다.
SetTargetInfoEnabled는 완료된 아머의 재활성화를 막는다.
진행 중 안내 패널은 회피 장애물로 유지하며 완료 후 합류 행 높이와 HP lift에서 제외한다.
모델 교체와 쉴드 재생은 상태를 초기화한다. 최초부터 소진된 모델은 새 연출 없이 숨긴다.

## 수정 위치

- UI/Viewmodel/TerArmorInfoViewModel.h/.cpp: 소진 데이터.
- UI/TargetInfo/TerArmorInfoWidget.h/.cpp: 상태, BP 속성, 복호화 및 Collapse.
- UI/TargetInfo/TerTargetInfoWidget.h/.cpp: 부모 갱신/재표시 방지/회피 및 행 높이 처리.
- UI/TargetInfo/Tests/TerArmorInfoViewModelTest.cpp: 소진·복호화·유지·재표시 방지·회복 회귀 검사.

## 리드라인 파괴 연출

기준 develop / 18dac38c5 · 2026-11-29 17:00 KST · 미커밋 변경 포함

보이는 리드라인 아머의 소진이 감지되면 GlitchBreakBox의 기존 파괴 연출이 끝날 때까지 도킹과 Signal Loss 재배치를 보류한다. 파괴 중에는 바의 채움 값을 유지한다.

## 아머 파괴 직후 선택 변경

기준 develop / 18dac38c5 · 2026-11-29 17:11 KST · 미커밋 변경 포함

UpdateArmorFocusSelection이 소진된 이전 선택에 ReturnArmorFocus를 호출하지 않는다. 이 경로가 LeaderAlpha와 InfoLineProgress를 0으로 덮어쓰면 파괴 연출보다 먼저 선이 사라진다. 소진 위젯은 기존 파괴와 Signal Loss 경로가 정리한다.

## 실제 아머 WBP 파괴 재현

기준 develop / 18dac38c5 · 2026-11-29 17:25 KST · 미커밋 변경 포함

CurrentArmor FieldNotify가 bDepleted 갱신보다 앞서 도착한다. 진행 중인 파괴에서는 CurrentArmor로 채움 갱신을 막는다. 락온 중 블링크가 꺼진 프레임에도 패널과 유효한 선을 표시한 뒤 기존 파괴 연출 종료를 기다린다.

## 최초 락온 중 파괴

기준 develop / 18dac38c5 · 2026-11-29 17:31 KST · 미커밋 변경 포함

최초 락온의 파괴 자격은 리드라인 슬롯과 시작 상태로 판단한다. 프레임의 선 알파나 패널 가시성은 자격에 사용하지 않는다. 미완료 선은 기존 경로 검증을 거쳐 목적지까지 그린다.

## 배치별 폭과 공통 파괴 연출

기준 develop / 18dac38c5 · 2026-11-29 17:34 KST · 미커밋 변경 포함

아머 폭은 ArmorDockPhase만 따른다. 배치된 개별 게이지는 공통 GlitchBreakBox가 완료된 뒤 SignalLossPlacement를 처리한다. 합산된 개별 패널은 다시 노출하지 않는다. 일반 정보 갱신에서 아머 패널을 숨기지 않는다.

## 파괴 처리 코드 정리

기준 develop / 18dac38c5 · 2026-11-29 17:37 KST · 미커밋 변경 포함

UpdateArmorWidgets는 고갈 항목을 UpdateDepletedArmorPresentation으로 넘긴다. KeepArmorBreakVisible은 파괴 중 위치와 폭을 유지한다. 파괴가 끝나면 Signal Loss 위치를 처리한다.

## 본 옆 파괴 안내 위치 고정과 종료 블링크

기준 develop / 18dac38c5 · 2026-11-29 17:46 KST · 미커밋 변경 포함

Combined와 BesideBone에서는 SignalLossElapsed가 시작됐으면 이후 위치 투영을 생략한다. 같은 조건에서 유지 시간이 끝난 후 공용 GetToggleBlink를 실행하고 기존 Fade에 진입한다.

## 글리치와 Signal Loss 동시 시작

기준 develop / 1af4023ff · 2026-11-30 16:01 KST · 미커밋 변경 포함

UpdateDepletedArmorPresentation은 글리치가 진행 중이어도 프로필이 허용하면 같은 프레임에 UpdateSignalLoss로 이어진다. Signal Loss는 글리치가 재생되는 동안 이미 표시된 선을 유지하고, 유지 시간이 짧아도 글리치 완료 전 행을 접지 않는다.

## 리드라인 패널의 Signal Loss

기준 develop / 1af4023ff · 2026-11-30 17:05 KST · 미커밋 변경 포함

위치가 잡힌 리드라인 패널은 합류 행 판정보다 우선한다. UpdateDepletedArmorPresentation에서 현재 위치를 사용하고, UpdateSignalLoss에서 리드라인 표시를 유지한다. Disabled는 명시적인 비표시 옵션이다.
