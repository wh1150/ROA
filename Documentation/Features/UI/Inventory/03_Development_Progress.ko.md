# 인벤토리 메뉴 개발 진행도

## 2026-10-13 — 입력 액션과 TerUI 메뉴 연결

### 결정

- 기존 `IA_Inventory`와 `WBP_InventoryScreen` 재사용.
- I 열기/닫기, Esc 닫기, 메뉴 중 게임 일시정지.
- I는 입력 액션의 IMC에서 설정한다.
- 사용자 승인으로 HUDTest 맵의 Experience/TerUI 실행 경로도 연결한다.

### 구현 완료

- Inventory 네이티브 입력 태그 및 Started 바인딩.
- BP에서 교체 가능한 Inventory Widget Class와 열기/닫기/토글/상태 함수.
- 메뉴용 UTerInventoryScreen 및 기존 WBP 부모 변경.
- CommonUI 메뉴 입력과 현재 활성 매핑 키 조회 기반 닫기.
- 종료 구독 정리와 이 메뉴가 걸었던 일시정지만 해제하는 처리.
- HUDTest 전용 GameMode 생성. 기존 테스트 캐릭터와 PlayerState 설정 유지.
- HUD 상시 주입 인벤토리 제거, HUD Game / 인벤토리 Menu 입력 설정 분리.
- 사람용 안내, AI 구현 명세, 진행도 문서 작성.

### 디버깅 기록

초기 OpenInventory가 null을 반환했다. HUDTest의 GM_Character_Test는 TerGameMode가 아니고
GameStateBase를 사용해 World Settings의 Experience가 실행되지 않았다. 별도
BP_HUDTestGameMode에서 TerGameState/Experience를 활성화해 RootLayout 생성을 확인했다.

두 개의 인벤토리 인스턴스가 발견됐다. 하나는 HUD Extension에 상시 등록된 화면이었다.
해당 항목만 제거하고 메뉴 스택 생성으로 통일했다.

IA 직접 실행은 통과했지만 물리 I 입력은 초기 테스트에서 실패했다.
FKey Python 입력 형식을 수정하고 실제 IMC I 매핑을 재확인했다.
추가로 HUD Input Config가 Default여서 CommonUI 로그상 기본 입력 모드가 Menu였다.
HUD를 Game으로 지정한 뒤 수동 입력 모드 보정 없이 재실행한 PIE에서 I 입력을 검증했다.

### 검증

- `Saved/Logs/InventoryMenu-build.log`: TerGameEditor 빌드 Succeeded.
- 연결한 입력/위젯/컨트롤러 에셋 저장 및 읽기 확인.
- HUDTest PIE RootLayout 1개, 메뉴 열기 전 인벤토리 0개 확인.
- 직접 OpenInventory/CloseInventory와 IA Started 실행 확인.
- 최종 PIE Slate 키 주입: I → true/true, I → false/false,
  I → true/true, Esc → false/false. 값은 활성/pause 순서.
- 기존 pause 중 메뉴 열기/닫기 후 pause 유지 및 중복 OpenInventory 호출 시
  활성 메뉴 인스턴스 1개 유지를 확인했다.
- git diff --check 통과. 검증 후 PIE를 종료하고 에디터는 열어 두었다.
- 에셋 원본 백업: `Saved/Backups/InventoryMenu-20261013`.

인벤토리 아이템 데이터·세부 디자인과 패키지 실행은 검증 범위 밖이다.
