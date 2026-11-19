# 스킬 노드 머티리얼 아이콘 색상 연동
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 2026-11-18 KST. 미커밋 변경 포함.
아이콘에 최종 적용된 RGB를 CoverImage의 머티리얼 전체에 곱한다. 파랑/빨강/초록 아이콘에 동일한 곱셈색을 사용하며 상태별 CoverTint와 커버 투명도는 유지한다. 기존 색 전환 보간 중에도 현재 아이콘 RGB와 함께 갱신한다.
추가 WBP 연결이나 ViewModel/View Binding 변경은 필요 없다. 기존 카테고리 색 및 상태 스타일 IconTint 설정을 따른다. 원본 머티리얼 색에 곱하므로 원본이 무채색일수록 해당 색상이 선명하게 나온다.
정적 검토 완료, 빌드/PIE 미실행. 빌드 후 스킬 트리의 빨강/파랑/초록 노드 및 잠금/습득 상태 변경을 확인한다.

## 2026-11-18 빨강/후광 보정 (최신 구현)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 실제 M_UI_SkillHexFrame 그래프에 VertexColor 입력이 없어 이전 이미지 Tint 방식이 적용되지 않는 것을 확인했다. 현재는 Fill/Outline 벡터 파라미터에 아이콘 RGB를 직접 반영한다. 기존 스타일의 RGB 최대값을 밝기로 사용해 청록 기본색이 빨강과 곱해져 색조가 상쇄되지 않도록 하고 각 alpha는 유지한다. 후광도 SelectionEffectColor를 저장해 Color 파라미터를 같은 아이콘 RGB로 갱신한다. 링/후광은 PushSelectionColors로 갱신하며 색상 보간 경로에서도 함께 반영한다. 기존 공개 설정의 선택 효과 밝기/alpha는 유지된다. 원본 머티리얼/WBP 변경 없음. 라이브 머티리얼 그래프·WBP 참조·스타일 설정과 SelectAnim 트랙을 확인했다. 빌드/PIE는 미실행. 빌드 후 빨강/파랑/초록의 프레임 채움/테두리 및 선택 후광을 확인한다. 이전 이미지 tint만 사용하는 설명은 이 기록으로 대체한다.


## 2026-11-19 개방/구매 가능 색상 (현재 기준)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 사용자 미커밋 변경 포함.
미습득 슬롯의 테두리는 개방 시 흰색, 잠김 시 진한 회색이다. 아이콘은 개방+효과 연결+재화 충족 시 흰색, 그 외 진한 회색이다. 습득 완료의 카테고리 색은 유지한다. 재화 변경 시 기존 이벤트에서 색을 보간 갱신한다.
노드 WBP(부모 TerSkillNodeWidget)의 Class Defaults > Skill Node > Availability에서 Unlocked Outline Color / Purchasable Icon Color / Unavailable Color를 조절한다. 기본은 흰색/흰색/Linear RGB 0.12 회색이다. 별도 WBP/ViewModel/View Binding 연결이나 에셋 할당은 필요 없다. C++ 변경이므로 빌드/재시작이 필요하다.
정적 참조 검토만 수행, 빌드/PIE 미실행. 개방+재화 충분, 개방+재화 부족, 잠김, 습득 완료를 확인하고 잔액이 바뀔 때 개방 테두리는 유지되고 아이콘만 바뀌는지 확인한다.


## 2026-11-19 빌드 오류 수정
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 사용자 빌드에서 CanPurchase의 EffectClass 판정 시 TSubclassOf<UGameplayEffect>가 StaticClass를 사용해 완전한 형식 정의가 필요함을 확인했다. TerSkillNodeWidget.cpp에 GameplayEffect.h include를 추가했다. 판정 로직/BP/머티리얼 변경 없음. 수정 후 빌드/PIE는 미실행.
