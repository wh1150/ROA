# CommonTextStyle 분류와 연결

기준 develop / 0670cb9cc · 2026-11-29 21:01 KST · 미커밋 변경 포함

원본 스타일이 있으면 CDO 서식과 폰트 참조를 복제했다. 인라인 CommonTextBlock은 해당 서식을 새 CTS 기본값으로 옮겼다. 크기 분류는 Micro ≤ 5, Tiny ≤ 10, Small ≤ 15, Normal ≤ 23, Large ≤ 40, Huge > 40 UMG 글자 단위다. 새 스타일은 기존 커스텀 폰트·페이스 에셋을 참조한다.

분류 범위는 /Game/Ter/UI의 실제 CommonTextBlock과 확인된 동적 로그·키 힌트 오버라이드다. 네이티브 TextBlock 16개는 CommonTextStyle 속성이 없어 기존 텍스트 및 바인딩으로 유지한다. NewBlueprint 임시 에셋의 CommonTextBlock 두 개와 공용 런타임 설정은 변경 범위에서 제외했다. 기존 루트 스타일은 다른 에셋·설정의 참조를 보존하기 위해 남겼다.

편집 전 백업은 Saved/TerFontMigrationBackup 아래에 있다. 분류 계획과 원래 위젯 서식은 Saved/TerFontMigrationPlan.json 및 Saved/TerFrontEndFontAudit.json에 있다.

## 분류 간 부모 스타일

기준 develop / 0670cb9cc · 2026-11-29 21:04 KST · 미커밋 변경 포함

서식 9개 속성이 모두 같은 CTS만 그룹화한다. Common과 공용 본문·제목을 우선하며, Common 후보가 없는 그룹은 참조 수와 경로 순으로 부모를 고른다. 계획은 Saved/TerFontParentPlan.json, 백업은 Saved/TerFontParentBackup에 있다.

## Base, 색상, 크기 계층

기준 develop / 0670cb9cc · 2026-11-29 22:36 KST · 미커밋 변경 포함

폰트·페이스·머티리얼·모노스페이스 설정 등을 기준으로 Base 15개, 카테고리/역할/색/베이스의 조합으로 색상 부모 33개를 생성했다. 최종 스타일 96개는 원래 서식 전체를 보존하고 Color를 부모로부터 상속한다. CommonTextStyle.Font는 SlateFontInfo 구조체이므로 Base 변경 후 Font가 오버라이드된 리프의 결과도 확인한다. 비 CTS 버튼·보더 스타일 네 개를 Common·LetterBox로 옮겼다. 옛 공용 CTS의 코드·설정 경로를 갱신했다.

## 미사용 레거시 정리

기준 develop / 0670cb9cc · 2026-11-29 22:58 KST · 미커밋 변경 포함

에셋 레지스트리의 하드·소프트 및 관리·검색 이름 참조를 확인하고 코드와 설정 경로를 대조했다. 참조가 없고 미저장 변경이 없는 CTS_Legacy만 원본 바이트 백업 후 대상으로 삼았다.

## 수동 정리 기준을 다른 영역에 적용

기준 develop / 0670cb9cc · 2026-11-30 00:09 KST · 미커밋 변경 포함

대상 네 폴더의 기존 부모 및 자식 구조를 유지해 78개 이름만 변경했다. 크기 이름은 Font.Size × 4 / 3이며 실제 서식과 부모 기본값은 보존했다. 이동 목록과 원본 서식은 Saved/TerFontFollowupPlan.json이다.
