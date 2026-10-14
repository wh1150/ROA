# 인벤토리 메뉴 연결 안내

작성: 2026-10-13

## 동작

- `IA_Inventory` 입력으로 인벤토리를 연다.
- 열린 메뉴에서는 같은 액션에 매핑된 키 또는 Esc로 닫는다.
- 메뉴를 열면 게임을 일시정지하고, 닫으면 메뉴가 걸었던 일시정지만 해제한다.
- 화면 디자인은 기존 `WBP_InventoryScreen`을 사용한다.

## 입력 액션 연결

1. `/Game/GASP/Input/IA_Inventory`를 연다. Value Type은 Boolean이다.
2. `/Game/Ter/Input/IMC/IMC_PlayerDefault`에서 해당 액션의 키를 지정한다. 현재는 I다.
3. `/Game/Ter/Input/DA_InputConfig_PlayerDefault`의 Native Input Actions에서
   Input Action을 `IA_Inventory`, Input Tag를 `Ter.Player.Input.Inventory`로 지정한다.
4. `PC_Character`의 Input Config가 위 데이터 에셋을 참조하는지 확인한다.

컨트롤러가 Started 이벤트를 이미 연결한다. BP에 I 키 이벤트나 별도의
`IA_Inventory → Toggle Inventory` 연결을 중복 추가하지 않는다.
`IMC_Sandbox`에도 사용자가 지정한 I 매핑이 있다. 다른 키로 변경할 때는 현재 캐릭터가
활성화하는 두 IMC의 매핑을 확인한다. 메뉴의 닫기 키는 활성 매핑에서 조회한다.

## 화면 연결과 디자인 변경

1. `WBP_InventoryScreen`의 부모 클래스는 `TerInventoryScreen`이다.
2. Class Defaults에서 Is Focusable과 Is Back Handler를 켜고 Input Config는 Menu로 둔다.
3. `PC_Character → Class Defaults → Ter / UI / Inventory → Inventory Widget Class`에
   `WBP_InventoryScreen`을 지정한다.
4. 레이아웃·이미지·버튼은 기존 WBP Designer에서 편집한다.
5. 닫기 버튼이 필요하면 버튼 OnClicked에서 `Deactivate Widget`을 호출한다.
   컨트롤러의 종료 구독이 일시정지를 해제한다.

인벤토리는 TerUI의 `Ter.UI.Layer.Menu` 스택에 표시된다. HUD 상시 주입 목록에
같은 인벤토리를 넣으면 닫아도 다른 복사본이 남는다. 따라서 `DA_HUDTestExtensions`에서는
인벤토리 항목만 제거하고 PlayerState/Charging 항목은 유지했다.

## HUDTest에서 확인하기

`L_HUDTest`를 열고 PIE를 실행한다. I로 열고, I 또는 Esc로 닫는다.
열린 동안 캐릭터와 게임 진행은 멈춰야 한다.

이 맵은 `BP_HUDTestGameMode`를 사용한다. `TerGameMode` 기반으로 Experience를 실행하며,
기존 `GM_Character_Test`의 캐릭터·컨트롤러·PlayerState·HUD 클래스 설정을 복사했다.
World Settings의 기존 `B_HUDTestExperience`가 TerUI Policy와 RootLayout을 만든다.
`WBP_TerUIHUDScreen`의 Input Config는 Game으로 지정해 메뉴 종료 후 게임 입력을 복원한다.

## 검증 범위

TerGameEditor C++ 빌드 성공. HUDTest PIE에서 실제 I 입력 열기, I 닫기, 재열기,
Esc 닫기 및 각 단계의 일시정지 상태를 확인했다. 화면의 세부 디자인과 인벤토리
아이템 데이터 연동은 이번 작업에 포함하지 않는다.

## 2026-10-14 — HUDTest 인벤토리 입력 수정

HUDTest PIE에서 PC_Character, TerUI RootLayout, HUD Game 입력 모드 및 직접 OpenInventory 호출이 정상임을 확인했다. 실제 원인은 IMC_PlayerDefault의 /Game/GASP/Input/IA_Inventory 키가 '('로 저장되어 런타임 QueryKeysMappedToAction에 None으로 나타난 것이었다. IMC_Sandbox의 I 매핑은 정상이었다. 이전 자동화 작업의 FKey import_text 형식 오류이며 사용자 매핑 오류가 아니다.

FKey.import_text('I')로 해당 액션의 잘못된 키를 교체하고 저장했다. 다른 액션 및 IMC_Sandbox, GameMode, Experience, C++는 변경하지 않았다. 재시작한 PIE에서 유효 키 I 조회와 I 열기/I 닫기/I 재열기/Esc 닫기, pause 복원 검증을 통과했다. 검증 후 PIE를 종료했다. /Game/Ter/Input/IA/IA_Inventory는 이름은 같지만 별도 에셋이며, 현재 PC InputConfig의 Inventory 바인딩은 GASP 경로를 사용한다.

백업: Saved/Backups/InventoryInputFix-20261014/IMC_PlayerDefault.uasset.

## 2026-10-14 — 재실행 후 매핑 복귀의 근본 원인과 영구 저장

이전의 저장 완료 판단을 정정한다. InputMappingContext.cpp의 MapKey/UnmapAllKeysFromAction은 메모리 매핑 변경과 런타임 rebuild 요청만 수행하고 패키지를 dirty로 만들지 않는다. EditorAssetLibrary.save_loaded_asset의 기본 only_if_is_dirty=True 때문에 이전 수정은 메모리에서만 I로 바뀌고 디스크 저장이 생략됐다. 저장 함수의 True 반환과 PIE 성공만으로 영구 저장을 판단했던 것이 반복 실패 원인이었다.

save_loaded_asset(imc, only_if_is_dirty=False)로 명시적 저장했다. 파일 수정 시각 갱신과 Git의 IMC_PlayerDefault 변경 상태를 확인했다. EditorLoadingAndSavingUtils.reload_packages로 해당 패키지를 디스크에서 다시 불러온 결과 ['I']를 확인했다. 이후 새 HUDTest PIE의 QueryKeysMappedToAction도 ['I'], 실제 Slate I/I/I/Escape 순서의 인벤토리 활성·pause 검증도 모두 통과했다. 검증 후 PIE를 종료했다. C++·맵·Experience는 변경하지 않았다.
