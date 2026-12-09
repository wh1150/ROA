# 스킬 상세 키 힌트

develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

GSC Skill의 `KeyHintText` 열을 사용한다. 공용 키 힌트 데코레이터 문법은 `<key id="Guard"/>` 형식이다. 값이 있는 스킬과 빈 스킬을 번갈아 선택해 문구 표시와 `SkillKeyHintLayout` 여백 제거를 확인한다.

## 스킬 키 연속 입력 횟수

기준 develop / 266a89c99 · 2026-12-09 KST · 미커밋 변경 포함

KeyHintText에서 <key id="Weapon1"/> X4의 X4는 Weapon1 엔트리에만 표시된다. WBP_SkillKeyHint의 SkillMultiply에서 배율 스타일을 편집한다. Weapon1과 Weapon2의 Input Action 연결은 BP_KeyHintRichTextDecorator의 Actions에서 관리한다.

2026-12-09 KST · develop / 266a89c99 · 미커밋. GSC의 태그 직후 x4와 공백 뒤 X4를 모두 인식하고 Slate가 읽을 수 있는 속성 이름을 사용한다. 실제 Burst4 데이터와 파싱 대조 완료. 빌드·PIE 미실행.

2026-12-09 KST · develop / 266a89c99 · 미커밋. 스킬 엔트리 인스턴스의 기본 mouse_left 아이콘을 해제하고 실제 액션 매핑을 적용한다. Weapon1과 Weapon2가 각각의 아이콘을 표시하는지 PIE에서 확인할 수 있다. 빌드·PIE 미실행.
