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
