# KeyHint 외형 구현
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:19 KST · 미커밋 변경 포함

수정 범위는 TerKeyHintWidget의 BP 편집 속성과 외형 처리다. WBP_KeyHint의 기존 KeyIcon(UImage)과 Border_102(UBorder)를 사용한다. 배경은 Border_102 이름의 선택적 BindWidget 연결에 의존한다. 다른 레이아웃에는 같은 연결이 필요하다.

NativePreConstruct에서 색을 적용하며, 활성화 전의 색을 보관해 디자이너에서 해제할 때 복원한다. 아이콘 우선순위는 기존 SetIconOverride로 전달한 텍스처, 새 KeyIconOverride 소프트 참조, 기존 입력 매핑이다. 새 소프트 참조는 기존 비동기 로딩과 경로 중복 방지, 완료 시 현재 설정 재평가 및 NativeDestruct 취소를 재사용한다. 외형 변경에는 새 Tick, 동기 로딩, MID가 없다.