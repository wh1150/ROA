# 인벤토리 메뉴 구현 명세

작성: 2026-10-13

## 요구사항과 범위

기존 IA/WBP를 재사용해 I 입력 토글, Esc 닫기, 메뉴 중 게임 일시정지를 연결한다.
키는 C++에 I로 고정하지 않고 Enhanced Input Mapping Context에서 지정한다.
아이템 표시·장착·저장 로직과 기존 인벤토리 디자인은 수정 범위 밖이다.

## 호출 경로

```text
IMC_PlayerDefault: I → IA_Inventory
DA_InputConfig_PlayerDefault: IA_Inventory → Ter.Player.Input.Inventory
ATerPlayerController::SetupInputComponent: Started → ToggleInventory
OpenInventory → TerUIManagerSubsystem::PushWidget(Ter.UI.Layer.Menu)
WBP_InventoryScreen / UTerInventoryScreen 활성화 → Menu 입력
OpenInventory → SetPause(true)
I 매핑 키 / Esc / DeactivateWidget → OnDeactivated
HandleInventoryClosed → 참조·구독 해제 → 소유한 pause만 해제
CommonUI → 하위 HUD의 Game 입력 설정 복원
```

## 소스 책임

- `Source/TerGame/Player/TerPlayerTags.*`: 기존 태그 네임스페이스에 Input_Inventory 추가.
- `Source/TerGame/Player/TerPlayerController.*`: 위젯 클래스 BP 노출, 메뉴 생성·토글·닫기,
  현재 활성 여부, 해당 IA에 매핑된 키 조회, 종료 시 정리.
- `Source/TerGame/Public/UI/FrontEnd/TerInventoryScreen.h`와 대응 Private cpp:
  UTerUIActivatableWidget의 메뉴용 자식. 자기 자신을 포커스 대상으로 제공하고
  NativeOnPreviewKeyDown에서 매핑 키/Esc를 처리한다. 반복 KeyDown은 소비만 한다.
  NativeOnHandleBackAction도 DeactivateWidget으로 통일한다.

게임 입력이 차단되는 Menu 모드와 pause 중에는 위젯의 Slate 입력으로 닫는다.
직접 SetInputMode를 런타임 코드에 중복 호출하지 않는다. CommonUI 스택이 입력 복원을 맡는다.
기존에 멈춰 있던 게임을 이 메뉴가 임의로 재개하지 않도록 bInventoryPausedGame을 기록한다.
위젯 생성 실패 시 pause를 걸지 않는다.

## 에셋 연결

| 에셋 | 변경 |
| --- | --- |
| `/Game/GASP/Input/IA_Inventory` | Boolean, Trigger When Paused 활성 |
| `/Game/Ter/Input/IMC/IMC_PlayerDefault` | IA_Inventory의 I 매핑 |
| `/Game/Ter/Input/DA_InputConfig_PlayerDefault` | Native Input Actions에 Inventory 태그/액션 |
| `/Game/Ter/Player/PC_Character` | InventoryWidgetClass 설정 |
| `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryScreen` | TerInventoryScreen으로 부모 변경, Menu/focus/back 설정 |
| `/Game/Ter/GameModes/BP_HUDTestGameMode` | 신규 TerGameMode 자식, 기존 테스트 플레이어 클래스 설정 보존 |
| `/Game/Ter/Map/L_HUDTest` | 위 GameMode로 변경, 기존 Experience 유지 |
| `/Game/Ter/UI/Hud/DA_HUDTestExtensions` | 상시 주입 인벤토리만 제거 |
| `/Game/Ter/UI/Hud/WBP_TerUIHUDScreen` | Input Config를 Game으로 지정 |

`GM_Character_Test` 자체는 수정하지 않는다. 기본 Policy 전역 설정도 수정하지 않는다.
HUDTest GameMode 변경은 사용자의 명시적 승인을 받았다.
`IMC_Sandbox`의 사용자 매핑은 수정하지 않았다.

## 도구 주의사항

UE 5.8 Python에서 IMC의 `mappings`는 deprecated 경로다.
`default_key_mappings.mappings`로 실제 매핑을 확인한다.
FKey의 import_text에는 `I`를 사용한다. `(KeyName="I")`는 올바른 키를 만들지 않았다.
FGameplayTag는 `(TagName="Ter.Player.Input.Inventory")` 형식으로 설정한다.
에셋 저장 도구가 시간 초과를 반환해도 실행이 완료될 수 있으므로 로그와 저장값을 재확인한다.

## 검증 계약

1. TerGameEditor Development 빌드가 성공해야 한다.
2. 재실행한 HUDTest PIE에서 TerUI RootLayout이 생성돼야 한다.
3. I → 활성/pause true, I → false, I → true, Esc → false 순서를 확인한다.
4. 메뉴를 열기 전 상시 인벤토리 인스턴스가 없어야 한다.
5. 기존 pause 상태에서 열고 닫으면 pause가 유지돼야 한다.
6. 에셋 연결을 다시 읽고 C++ diff의 관련 없는 변경이 없는지 검토한다.

## 2026-10-14 — HUDTest 인벤토리 입력 수정

HUDTest PIE에서 PC_Character, TerUI RootLayout, HUD Game 입력 모드 및 직접 OpenInventory 호출이 정상임을 확인했다. 실제 원인은 IMC_PlayerDefault의 /Game/GASP/Input/IA_Inventory 키가 '('로 저장되어 런타임 QueryKeysMappedToAction에 None으로 나타난 것이었다. IMC_Sandbox의 I 매핑은 정상이었다. 이전 자동화 작업의 FKey import_text 형식 오류이며 사용자 매핑 오류가 아니다.

FKey.import_text('I')로 해당 액션의 잘못된 키를 교체하고 저장했다. 다른 액션 및 IMC_Sandbox, GameMode, Experience, C++는 변경하지 않았다. 재시작한 PIE에서 유효 키 I 조회와 I 열기/I 닫기/I 재열기/Esc 닫기, pause 복원 검증을 통과했다. 검증 후 PIE를 종료했다. /Game/Ter/Input/IA/IA_Inventory는 이름은 같지만 별도 에셋이며, 현재 PC InputConfig의 Inventory 바인딩은 GASP 경로를 사용한다.

백업: Saved/Backups/InventoryInputFix-20261014/IMC_PlayerDefault.uasset.

## 2026-10-14 — 재실행 후 매핑 복귀의 근본 원인과 영구 저장

이전의 저장 완료 판단을 정정한다. InputMappingContext.cpp의 MapKey/UnmapAllKeysFromAction은 메모리 매핑 변경과 런타임 rebuild 요청만 수행하고 패키지를 dirty로 만들지 않는다. EditorAssetLibrary.save_loaded_asset의 기본 only_if_is_dirty=True 때문에 이전 수정은 메모리에서만 I로 바뀌고 디스크 저장이 생략됐다. 저장 함수의 True 반환과 PIE 성공만으로 영구 저장을 판단했던 것이 반복 실패 원인이었다.

save_loaded_asset(imc, only_if_is_dirty=False)로 명시적 저장했다. 파일 수정 시각 갱신과 Git의 IMC_PlayerDefault 변경 상태를 확인했다. EditorLoadingAndSavingUtils.reload_packages로 해당 패키지를 디스크에서 다시 불러온 결과 ['I']를 확인했다. 이후 새 HUDTest PIE의 QueryKeysMappedToAction도 ['I'], 실제 Slate I/I/I/Escape 순서의 인벤토리 활성·pause 검증도 모두 통과했다. 검증 후 PIE를 종료했다. C++·맵·Experience는 변경하지 않았다.
