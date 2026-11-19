# AI 인수인계
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 2026-11-18 KST. 사용자 미커밋 변경 보존.
수정 범위는 TerSkillNodeWidget.cpp의 PushColors 머티리얼 분기다. ShownIcon RGB, alpha=1로 FrameTint를 만들고 CurrentStyle.CoverTint와 곱해 CoverImage tint로 전달한다. Fill/Outline 파라미터, 비머티리얼 브러시, 선택 후광/연결선은 기존 경로를 유지한다. 기존 ApplyColors/TickColorBlend 호출을 사용하며 새 Tick/로딩/MID 생성은 추가하지 않는다. 공개 속성/이름/타입/기본값 변경 없음.
실행 검증 미실행. 원본 머티리얼이 유색이면 곱셈 결과가 어두워질 수 있다. 사용자 요청은 같은 색상의 multiply 적용이며 원본 에셋을 임의로 변경하지 않았다.

## 2026-11-18 빨강/후광 보정 (최신 구현)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 실제 M_UI_SkillHexFrame 그래프에 VertexColor 입력이 없어 이전 이미지 Tint 방식이 적용되지 않는 것을 확인했다. 현재는 Fill/Outline 벡터 파라미터에 아이콘 RGB를 직접 반영한다. 기존 스타일의 RGB 최대값을 밝기로 사용해 청록 기본색이 빨강과 곱해져 색조가 상쇄되지 않도록 하고 각 alpha는 유지한다. 후광도 SelectionEffectColor를 저장해 Color 파라미터를 같은 아이콘 RGB로 갱신한다. 링/후광은 PushSelectionColors로 갱신하며 색상 보간 경로에서도 함께 반영한다. 기존 공개 설정의 선택 효과 밝기/alpha는 유지된다. 원본 머티리얼/WBP 변경 없음. 라이브 머티리얼 그래프·WBP 참조·스타일 설정과 SelectAnim 트랙을 확인했다. 빌드/PIE는 미실행. 빌드 후 빨강/파랑/초록의 프레임 채움/테두리 및 선택 후광을 확인한다. 이전 이미지 tint만 사용하는 설명은 이 기록으로 대체한다.


## 2026-11-19 개방/구매 가능 색상 (현재 기준)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 사용자 미커밋 변경 포함.
TerSkillNodeWidget h/cpp만 수정. ApplyColors에서 Learned 외 상태의 TargetOutline/TargetIcon을 분리해 결정. CanPurchase는 SkillDefinition/EffectClass 및 Price/UTerCurrencyComponent::CanAffordNux를 사용하며 실제 구매는 하지 않는다. 무료는 재화 컴포넌트가 없어도 가능. NativeConstruct 및 HandleNuxChanged에서 목표색 재평가, 매 프레임 구매 검사 없음. 기존 blend ticker 재사용.
PushColors의 머티리얼 Outline은 미습득일 때 ShownOutline을 직접 공급하여 회색 아이콘이 흰 테두리까지 어둡게 만들지 않게 함. Learned만 기존 TintWithIcon 적용. Fill/후광은 기존 색 정책 유지. 공개 속성 이름/타입 변경 없이 Availability 색3개 추가. BP 에셋 수정/빌드/PIE 없음. 기존 가격표 숨김 사용자 코드와 공백 변경은 보존.


## 2026-11-19 빌드 오류 수정
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 사용자 빌드에서 CanPurchase의 EffectClass 판정 시 TSubclassOf<UGameplayEffect>가 StaticClass를 사용해 완전한 형식 정의가 필요함을 확인했다. TerSkillNodeWidget.cpp에 GameplayEffect.h include를 추가했다. 판정 로직/BP/머티리얼 변경 없음. 수정 후 빌드/PIE는 미실행.
