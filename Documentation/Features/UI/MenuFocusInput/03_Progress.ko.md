# 진행 현황
기준 develop / 9495a65875cc908f104e936a36885c8d3c8339ba · 2026-11-19 18:08 KST · 미커밋 변경 포함

- 완료. 공통 Confirm 키보드 아이콘을 F로 설정. IMC_UI의 Confirm에서 F, Enter, SpaceBar, 패드 하단 버튼 확인 및 에셋 저장. Pause와 SkillDetail의 기존 WBP Interact 설정을 덮는 C++ 코드 제거.
- 정적 검토. Pause/SkillDetail/Inventory 위젯 속성, 스킬 홀드의 Confirm 입력 및 인벤토리 Slate Accept 경로, F 기본 텍스처 확인.
- 미검증. 빌드, 에디터 재시작 후 설정 반영, PIE 입력과 아이콘 표시. 다음 단계는 01_Handoff의 메뉴별 확인 순서.
- 제약. 전체 Git 상태는 무관한 Git LFS 필터의 쓰기 권한 오류로 확인할 수 없었으며, 소스 및 설정을 범위 지정해 diff를 검토했다.


## 레이아웃 순서 탐색
기준 develop / 5d447a281575d094eb7de811151e8fe203940975 · 2026-11-19 20:22 +09:00 · 미커밋 변경 포함

메인 메뉴·옵션·확인 팝업의 레이아웃 순서 및 방향 순환 구현. 슬롯·위젯 계층 및 대상 소스 diff 정적 검토. 빌드와 PIE 미실행. Pause/System의 초기·복귀 포커스는 별도 동작이다.

## 옵션 화면 확인 바인딩

기준 develop / 86f9bf48a · 2026-11-28 00:28 KST · 미커밋 변경 포함

WBP_Options의 디스크 에셋 이름과 컴파일 로그에서 기존 하단 힌트 및 필수 UButton 두 개의 누락을 확인했다. 선택 바인딩 전환 및 참조 확인 완료. C++ 빌드, WBP 컴파일, Standalone 미실행.
