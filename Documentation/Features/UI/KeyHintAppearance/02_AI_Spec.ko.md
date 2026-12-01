# KeyHint 외형 구현
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:19 KST · 미커밋 변경 포함

수정 범위는 TerKeyHintWidget의 BP 편집 속성과 외형 처리다. WBP_KeyHint의 기존 KeyIcon(UImage)과 Border_102(UBorder)를 사용한다. 배경은 Border_102 이름의 선택적 BindWidget 연결에 의존한다. 다른 레이아웃에는 같은 연결이 필요하다.

NativePreConstruct에서 색을 적용하며, 활성화 전의 색을 보관해 디자이너에서 해제할 때 복원한다. 아이콘 우선순위는 기존 SetIconOverride로 전달한 텍스처, 새 KeyIconOverride 소프트 참조, 기존 입력 매핑이다. 새 소프트 참조는 기존 비동기 로딩과 경로 중복 방지, 완료 시 현재 설정 재평가 및 NativeDestruct 취소를 재사용한다. 외형 변경에는 새 Tick, 동기 로딩, MID가 없다.
## 버튼 상태 및 진행 바 색

기준 develop / 86f9bf48a · 2026-11-27 23:51 KST · 미커밋 변경 포함

TerKeyHintWidget이 UButton의 콘텐츠·배경 색과 UProgressBar의 채움 색에 승산 색을 적용한다. 원본 색을 저장해 상태 변경 시 누적 곱을 방지한다. 버튼 이벤트와 두 위젯의 bIsEnabled FieldNotify를 Construct/Destruct에서 등록·해제한다. 이름이 KeyProgressBar인 위젯을 우선 찾고 기존 진행 바 탐색을 유지한다.

## 요소별 상태 색

기준 develop / 86f9bf48a · 2026-11-28 00:13 KST · 미커밋 변경 포함

이전 버튼 콘텐츠 일괄 곱셈을 요소별 곱셈으로 교체했다. 기존 네 상태 속성은 배경용으로 유지한다. 배경은 Border_102, KeyFrame 또는 버튼 배경에 적용하고, 기존 아이콘·배경 오버라이드는 상태 색의 기준으로 사용한다. KeyLabel과 KeyText의 원래 Slate 색을 각각 복원하며, Progress는 채움에만 적용한다.
