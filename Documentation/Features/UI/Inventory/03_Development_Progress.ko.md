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

## 2026-10-14 — HUDTest 인벤토리 입력 수정

HUDTest PIE에서 PC_Character, TerUI RootLayout, HUD Game 입력 모드 및 직접 OpenInventory 호출이 정상임을 확인했다. 실제 원인은 IMC_PlayerDefault의 /Game/GASP/Input/IA_Inventory 키가 '('로 저장되어 런타임 QueryKeysMappedToAction에 None으로 나타난 것이었다. IMC_Sandbox의 I 매핑은 정상이었다. 이전 자동화 작업의 FKey import_text 형식 오류이며 사용자 매핑 오류가 아니다.

FKey.import_text('I')로 해당 액션의 잘못된 키를 교체하고 저장했다. 다른 액션 및 IMC_Sandbox, GameMode, Experience, C++는 변경하지 않았다. 재시작한 PIE에서 유효 키 I 조회와 I 열기/I 닫기/I 재열기/Esc 닫기, pause 복원 검증을 통과했다. 검증 후 PIE를 종료했다. /Game/Ter/Input/IA/IA_Inventory는 이름은 같지만 별도 에셋이며, 현재 PC InputConfig의 Inventory 바인딩은 GASP 경로를 사용한다.

백업: Saved/Backups/InventoryInputFix-20261014/IMC_PlayerDefault.uasset.

## 2026-10-14 — 재실행 후 매핑 복귀의 근본 원인과 영구 저장

이전의 저장 완료 판단을 정정한다. InputMappingContext.cpp의 MapKey/UnmapAllKeysFromAction은 메모리 매핑 변경과 런타임 rebuild 요청만 수행하고 패키지를 dirty로 만들지 않는다. EditorAssetLibrary.save_loaded_asset의 기본 only_if_is_dirty=True 때문에 이전 수정은 메모리에서만 I로 바뀌고 디스크 저장이 생략됐다. 저장 함수의 True 반환과 PIE 성공만으로 영구 저장을 판단했던 것이 반복 실패 원인이었다.

save_loaded_asset(imc, only_if_is_dirty=False)로 명시적 저장했다. 파일 수정 시각 갱신과 Git의 IMC_PlayerDefault 변경 상태를 확인했다. EditorLoadingAndSavingUtils.reload_packages로 해당 패키지를 디스크에서 다시 불러온 결과 ['I']를 확인했다. 이후 새 HUDTest PIE의 QueryKeysMappedToAction도 ['I'], 실제 Slate I/I/I/Escape 순서의 인벤토리 활성·pause 검증도 모두 통과했다. 검증 후 PIE를 종료했다. C++·맵·Experience는 변경하지 않았다.
