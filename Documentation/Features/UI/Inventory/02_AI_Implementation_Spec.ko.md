## 2026-11-14 · 귀·꼬리·이기어검 인벤토리 마스크

기준: develop / a15a9fbf3 + 미커밋 변경.

승인 범위: 인벤토리 마스크의 스겟 귀/꼬리 및 이기어검 누락 수정. 귀/꼬리 M_Suget_*는 Translucent이나 깊이 쓰기가 꺼져 있었다. allow_translucent_custom_depth_writes=true, opacity_mask_clip_value=0으로 메시 전체 실루엣을 기록한다. 기본 clip 0.3333에서 스캔라인 저투명 영역이 잘려 내부 아웃라인이 생겼다. BlendMode/Opacity 그래프는 보존하며 전역 PP 필터는 변경하지 않는다. PIE 스겟 확대에서 귀와 꼬리 내부 선 제거 및 외곽선 유지를 확인했다.

BP_CoopBit는 BP_CooperativeAttack(Owner=조종 Pawn)의 소유지만 부착 트리에 없다. Initialize에서 IsOwnedBy(Pawn) 액터를 한 번 수집하고 기존 상태 저장/복원을 재사용한다. AddOnActorSpawnedHandler/CreateUObject로 늦게 생성된 소유 액터도 처리하고 ReleaseBodyMask/BeginDestroy에서 해제한다. 추가 Tick/반복 월드 검색/동기 로딩은 없다. TerGameEditor 빌드 성공. 백업 Saved/Backups/InventoryMask-20261114. 갱신: 2026-11-14, 미커밋 포함.

# 인벤토리 메뉴 구현 명세

> 2026-11-11 정리 이후 현재 경로·삭제 범위·검증 상태는 [정리 인수인계](Cleanup/01_Handoff.ko.md)를 먼저 참고한다. 아래의 Refac 및 구형 소켓 컬렉션 경로는 과거 기록이다.

> 2026-10-15 소켓 컬렉션 개편 설계는
> [개편 구현 설계](SocketCollections/02_AI_Implementation_Spec.ko.md)를 참고한다.
> 아래는 이전 구현 이력이며 새 설계는 아직 구현되지 않았다.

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

## 2026-10-14 — 머지 후 인벤토리 컨트롤러 연결 복원

TerInventoryScreen은 IsInventoryToggleKey를 호출하지만 현재 TerPlayerController에 선언과 구현이 없어 C2039가 발생했다. bCloseKey의 C2737은 후속 오류다. 컨트롤러에 BP 위젯 클래스, 열기/닫기/토글/상태 조회, 매핑 키 조회 및 pause 소유권 정리를 복원했다. 현재 입력 태그 Ter.Player.Input.Inventory와 Ter.Player.Input.UI.Inventory를 모두 지원하며 기존 상호작용·퀵바 입력은 유지한다.

물리 키는 IMC, IA와 태그는 InputConfig에서 지정한다. 태그와 실행 함수의 연결은 SetupInputComponent의 C++ 분기이며 임의의 UI를 태그만으로 자동 매칭하는 구조는 아니다. 위젯 클래스는 BP에서 설정하고 Esc 닫기는 TerInventoryScreen에 고정되어 있다.

소스 선언·호출 경로를 확인했다. 제한된 환경의 UBA 캐시 쓰기 권한 문제를 넘겨 재시도한 빌드는 Live Coding 활성 상태로 중단됐다. 이번 복원 코드의 컴파일·링크 및 PIE 동작은 아직 검증하지 않았다. 이전 PIE 검증 기록은 이번 머지 이후 상태의 검증을 의미하지 않는다. 로그: Saved/Logs/InventoryMergeFix-verified-build.log.

## 2026-10-14 — 현재 인벤토리 입력·카메라 동작

이 절의 동작이 위의 일시정지 및 Native 전용 입력 설명을 대체한다.
현재 설정은 IMC_PlayerDefault의 I → /Game/Ter/Input/IA/IA_UIOpen이며,
DA_InputConfig_PlayerDefault의 Ability Input Actions에서
Ter.Player.Input.UI.Inventory로 연결되어 있다. Native 목록에는 Inventory 항목이 없다.
Native 목록에만 추가했던 처리가 현재 입력을 받지 못한 원인이다.

컨트롤러는 Inventory/UI.Inventory 태그를 Ability 경로에서도 받아 ToggleInventory로 처리한다.
이 입력은 ASC의 GA_UIOpen 순환 실행으로 넘기지 않는다. 다른 Ability 입력은 그대로 전달한다.
닫기 키 조회는 Native와 Ability 두 목록을 읽고, I 및 Esc/Back으로 메뉴를 닫을 수 있다.

메뉴 생성에 성공하면 BP_UICamera와 Ter.Camera.Profile.UI.Inventory1을 UI 우선순위로 요청한다.
Inventory Camera Mode와 Inventory Camera Profile은 PC BP에서 교체할 수 있다.
메뉴가 비활성화되면 해당 핸들만 제거하여 기존 카메라 요청/기본 시점으로 보간 복귀한다.
GA_UIOpen 에셋은 수정하지 않으며 이 인벤토리 입력에서만 실행하지 않는다.

사용자 요청으로 SetPause와 pause 소유권 변수를 제거했다. 열기·닫기 모두 기존 게임 pause 상태를
변경하지 않는다. 따라서 플레이 중 메뉴를 열어도 게임 시간과 카메라 보간이 계속 진행된다.

### 최종 검증

Saved/Logs/InventoryCameraInput-build.log: TerGameEditor Development 컴파일·링크 Succeeded.
새 DLL로 재시작한 HUDTest PIE에서 Slate I/I/I/Escape 입력을 검증했다.
I로 활성 메뉴 1개가 생성되고 카메라 위치가 (-300,0,167.65)에서 (-75,70,147.65)로 전환됐다.
메뉴를 연 동안 pause는 false이며 게임 시간이 28.67초에서 49.67초로 진행됐다.
I 닫기와 Esc 닫기 모두 메뉴 비활성화 및 기존 카메라 위치 복귀를 확인했다.
재열기도 정상이다. 검증 후 PIE만 종료하고 에디터는 열어 두었다.
git diff --check 통과. 패키지 실행과 네트워크 환경은 검증하지 않았다.

## 2026-10-14 — 인벤토리 실루엣·리드라인 구현

UTerInventoryScreen에 FTerInventorySocketLeader 배열과 스타일 속성을 추가했다.
NativeOnActivated에서 플레이어의 활성 카메라, 가시 스켈레탈 메시를 확보한다.
같은 World에서 현재 사용 중인 CustomDepth 스텐실을 확인하여 1..254 중 빈 번호를 선택한다.
각 메시의 기존 CustomDepth 활성/Stencil 값을 보관한 후 해당 번호를 부여한다.
M_InventoryBodyLeaders의 MID를 카메라에 한 번 추가하고 메뉴가 활성화된 동안 갱신한다.
NativeOnDeactivated/NativeDestruct와 표시 off, Pawn 변경 시 원래 설정과 카메라 효과를 정리한다.

매 Tick 소켓의 월드 좌표를 플레이어 화면으로 투영하고 End Position과 수평 구간에서 Elbow를 계산한다.
없는 소켓, 투영 실패 항목은 건너뛰며 최대 16개의 유효 선만 MID에 전달한다.
Custom HLSL은 각 2구간 선을 화면 픽셀 기준으로 그리고 해당 BodyStencil 내부에서는 선을 가린다.
따라서 실루엣이 가상 선과 만나는 곳부터 실제 선이 드러나며 CPU 픽셀 readback은 없다.
단일 포스트프로세스 패스이며 기존 스캔용 M_ScanTargetOutline 자체는 수정하지 않았다.
모든 float4 입력은 VectorParameter의 RGBA 출력에 연결해야 끝점 Y와 색 Alpha가 보존된다.

에셋 생성 스크립트: Content/Python/create_inventory_body_leaders.py.
생성 에셋: /Game/Ter/UI/FrontEnd/Inventory/Materials/M_Inventory_BodyLeaders.
스크립트는 기존 에셋이 있으면 중단하여 사용자 설정을 덮어쓰지 않는다.
CustomDepth/Stencil은 기존 DefaultEngine.ini의 r.CustomDepth=3 설정을 사용한다.

현재 범위는 로컬 단일 플레이어 화면과 Pawn 본체의 스켈레탈 메시다.
ChildActor의 별도 장비 메시, 분할 화면, 게임 중 신규 의상 컴포넌트 추가는 검증하지 않았다.
실루엣 내부의 빈 틈은 실제 마스크 기준으로 처리하므로 그 틈에서도 가상 선 일부가 보일 수 있다.

## 2026-10-14 — 플레이어 패널 클래스 분리와 실제 소켓 수정

현재 설정 위치는 WBP_InventoryPlayerWidget → Class Defaults → Inventory → Body이다.
공통 TerInventoryScreen은 메뉴 입력·닫기만 담당한다. 몸체·리드라인 속성과 처리는
새 TerInventoryPlayerWidget으로 이동했으며 WBP_InventoryPlayerWidget의 부모를 변경했다.
스겟 WBP는 기존 UserWidget 부모를 유지하며 몸체 효과를 소유하지 않는다.
플레이어 패널 숨김/재표시 및 공통 메뉴 활성/비활성에 맞춰 효과를 생성·해제한다.

표시되지 않던 원인은 Mesh Component Name에 본 이름 breast_r/breast_l을 넣은 것이었다.
현재 플레이어의 두 본은 CharacterMesh0가 아닌 SchoolGirlBody 메시 안에 있다.
Socket Name은 유지하고 Mesh Component Name만 SchoolGirlBody로 수정했다.
Mesh Component Name을 비우면 이제 기본 메시를 먼저 검사한 뒤 소켓을 가진 가시 메시도 찾는다.

기존 색·두께·머티리얼·소켓별 끝점을 새 클래스 기본값과 Screen의 PlayerPanel 템플릿에 이전했다.
두 끝점은 사용자 값 (1,1)을 유지하여 모두 우하단으로 향한다. 별도 위치가 필요하면 각각 수정한다.
머티리얼은 사용자가 옮긴 Materials/Elly/M_Inventory_BodyLeaders 경로를 유지했다.
백업: Saved/Backups/InventoryPlayerSplit (기존 WBP 2개와 settings.json).

검증: InventoryPlayerSplit-build.log Succeeded, 리드라인 2개 시각 확인 및 MID LeaderCount=2.
PlayerPanel 숨김 시 blendable=0·기존 Depth 복원, 스겟 패널만 표시할 때 효과 없음,
PlayerPanel 재표시 시 2개 복원, I 닫기와 PIE 종료 정상. 패키지 실행은 검증하지 않았다.

## 2026-10-14 — 리드라인 끝점 기본값 반영 수정

Class Defaults에서 End Position=(0,0)으로 바꿔도 Screen의 PlayerPanel 템플릿과
런타임은 (1,1)을 유지했고 MID의 Leader0.B/A도 1이었다. 분리 작업 중 직접 복사한
인스턴스 설정이 클래스 기본값을 덮어쓴 것이 원인이다.

두 BP의 저장된 끝점을 (0,0)으로 맞췄다. 몸체 설정은 EditDefaultsOnly로 제한하고,
TerInventoryPlayerWidget::NativeOnInitialized에서 자신의 생성 클래스 기본값을 읽어
소켓 목록·색·두께·머티리얼을 초기화한다. 이후 BP 초기화 이벤트나 런타임 변경은 가능하다.
기존 배치 템플릿에 이전 값이 남더라도 실행 시 클래스 기본값이 적용된다.
설정 위치는 WBP_InventoryPlayerWidget → Class Defaults → Inventory → Body 한 곳이다.

검증 완료: Saved/Logs/InventoryLeaderDefaults-build.log Development 빌드 Succeeded.
회귀 검증에서 Screen의 PlayerPanel 템플릿을 임시 (1,1), 클래스 기본값을 (0,0)으로 두고 PIE 실행했다.
런타임의 두 EndPosition=(0,0), MID Leader0/Leader1의 끝점 B/A=0을 assert로 확인했다.
게임 뷰에서 선 2개가 좌상단으로 향하는 것도 시각 확인했다.
검증 후 PIE 종료, 템플릿을 클래스 기본값으로 복원하고 두 BP를 저장했다.
# 소켓 모듈 표시 구현 — 2026-10-14

`FTerInventorySocketLeader`에 ModuleName / ModuleDescription / ModuleStats(FText)를 추가했다.
`UTerInventoryPlayerWidget`은 소켓별 소켓 WBP와 `UTerInventoryModuleInfoWidget`을 생성해
Canvas 레이어에 배치한다. Designer의 LeaderWidgetLayer가 없으면 루트 Overlay에
런타임 전용 Canvas를 추가하고 Destruct에서 제거한다. 소켓이 유효하지 않거나 패널이
비활성이면 컨테이너를 숨긴다. 표시 개수는 기존 리드라인과 같은 최대 16개다.

위치는 포스트프로세스 선과 같은 화면 px 좌표를 사용하며, DPI와 PlayerScreen/Canvas
Geometry를 거쳐 UMG 좌표로 변환한다. 소켓 위젯 너비는 HorizontalLength, 높이는
SocketWidgetHeight다. 정보창은 수평선 방향의 옆에 놓고 화면 가로 경계 밖이면 반대쪽으로 옮긴다.
끝점이 화면 위에 있으면 위젯도 위로 벗어날 수 있으므로 작성자가 위치 여백을 확보해야 한다.

`UTerInventoryModuleInfoWidget`은 TargetInfo의 기존 문자 분리·무작위 복원 순서·행 지연·
블링크 헬퍼를 재사용한다. 이를 위해 TargetInfo에 friend 선언만 추가했다.
원문 캐시는 재생 전 복원하며 임시 문자열이나 점멸 중 알파를 원본으로 다시 저장하지 않는다.
위젯 생성 시 복호화를 시작하고 메뉴 활성화 및 런타임 갱신 시 재생한다.
완료된 행은 100% 불투명도로 유지하고 이미지는 색 알파, 보더는 브러시 알파로 생성 점멸한다.

복제 Scan Info의 기존 EnemyName / EnemyHP / ShieldInfo를 각각 이름 / 설명 / 성능으로
지원하며, 새 디자인에서는 ModuleNameText / ModuleDescriptionText / ModuleStatsText로
바인딩할 수 있다. 소켓 WBP의 ModuleNameText 또는 기존 CommonTextBlock_32도 연결한다.
새 에셋은 TerInventoryModuleInfoWidget 부모이며, 타겟 전용 불필요한 필드는 숨겼다.

## 2026-10-14 — 소켓 소유 Scan Info (이전 생성 방식 대체)

`UTerInventorySocketWidget`은 `ModuleScanInfo`(BindWidgetOptional)를 참조한다.
`SetModuleInfo`는 원문 3개를 저장하고 소켓 이름을 표시하며, 내부 Scan Info가 보이는
경우에만 정보를 공급하고 재생한다. `ShowModuleInfo`는 인스턴스가 있을 때만 표시하고
최신 원문을 공급한다. 인스턴스가 없으면 false를 반환하며 대체 생성은 하지 않는다.
`HideModuleInfo`는 Hidden으로 전환한다. 초기화 및 메뉴 재활성화에서 숨긴다.

소켓의 NativeOnMouseButtonDown은 좌클릭을 처리한다. 자식 Button이 이벤트를 소비할
때는 BP OnClicked에서 ShowModuleInfo를 호출한다. 플레이어 패널은 소켓 WBP에 최신
데이터를 전달할 뿐 Scan Info 인스턴스·컨테이너·배치·자동 재생을 관리하지 않는다.
SocketWidgetClass 타입은 TerInventorySocketWidget으로 제한했다.
기존 리스트 인터페이스는 WBP에 유지하고 부모만 변경한다.

ModuleInfoWidgetClass / ModuleInfoSize / InfoContainers / ModuleInfoWidgets와
소켓 이름을 Scan Info의 복호화 시계에 묶던 LinkedNameText 코드를 제거했다.
복호화·블링크의 기존 헬퍼 및 모듈 정보 WBP 부모는 유지한다.

실제 소켓 WBP에 이미 배치된 정보창의 기본 이름은 WBP_InventoryModuleScanInfoWidget이다.
ModuleScanInfo 바인딩이 없을 때 이 이름을 조회해 같은 인스턴스를 사용한다.

## 2026-10-14 — 캐시 수명과 갱신 비용 정리

ModuleInfoWidget은 CacheRevealWidgets / RestoreRevealContent / StartReveal로 역할을
나눈다. 초기화에서 Text/Image/Border 참조와 행 분류를 저장한다. 각 재생에서는 가시
항목의 인덱스만 모으고 원문이 달라질 때만 글자 경계를 다시 구한다. 새 시드의 복원 순서와
행 지연은 재생마다 계산한다. 임시 문자 목록도 문자열이 달라질 때만 분리한다.
SetModuleInfo와 ReplayReveal은 원문·색상 복원 후 같은 StartReveal을 사용한다.
Tick은 활성 항목만 처리하며 완료 원문을 매 프레임 SetText하지 않는다.
텍스트 없는 이미지/보더 연출도 AppearBlinkDuration까지 재생한다.

PlayerWidget은 프레임당 메시 목록과 Screen/Canvas Geometry·DPI를 한 번 조회한다.
메시 선택은 프레임마다 유지하므로 메시 교체와 가시성 변경을 캐시가 가리지 않는다.
개별 소켓 위치 함수는 주 갱신 루프에 합쳐 반복 인자·화면 조회를 제거했다.
Leader/Elbow의 16개 FName은 생성 시 캐시하며 MaxBodyLeaders 상수로 슬롯 수를 통일한다.
유효한 소켓 컨테이너는 숨김/표시를 반복하지 않고 잘못된 소켓·투영 실패 때만 숨긴다.

## 2026-10-14 — 소켓 표시 BP 이벤트

UTerInventorySocketWidget::OnModuleInfoShown은 BlueprintImplementableEvent다. ShowModuleInfo의 가시성·최신 정보 적용 이후 호출한다. NativeOnMouseButtonDown과 BP Button → ShowModuleInfo가 같은 경로를 사용한다. 정보 위젯이 없어 false를 반환하는 경우와 SetModuleInfo 단독 갱신에서는 호출하지 않는다.

## 2026-10-14 — 소켓 단일 선택 및 롤백

PlayerWidget의 SelectedSocket 약한 참조가 단일 선택을 관리한다. Socket.ShowModuleInfo는
선택 소유자에 요청하고, 같은 포인터이면 성공 반환만 한다. 이전 소켓 해제 → 새 소켓 선택
순서이며, 롤백 BP 이벤트 안에서 재진입한 선택은 최신 요청을 우선한다.
Socket의 선택 상태는 비공개 bSelected와 IsSocketSelected 순수 조회 함수로 관리한다.
별도 외부 BP 쓰기 상태는 두지 않는다.

선택 해제는 OnModuleInfoDeselected BlueprintNativeEvent다. 기본 구현은 BindWidgetAnimOptional
WGA_Selected를 역재생한다. 애니메이션 완료 델리게이트는 기본 롤백 중일 때만 정보 숨김을
완료하므로 커스텀 BP 롤백을 기존 선택 애니메이션 완료가 중단하지 않는다.
CompleteModuleInfoRollback은 현재 선택 상태를 재검사한다. 소켓별 데이터 갱신은 선택된
정보창만 재생하며 롤백 중인 소켓은 원문 캐시만 바꾼다.
메뉴 재활성화와 소켓 컨테이너 재생성 시 선택을 초기화한다.

## 2026-10-14 — 리드라인과 위젯 상단 연결

WidgetMin.Y는 End.Y + ModuleWidgetGap을 사용한다. 기존의 위젯 높이 차감은 제거했다. ScaleBoxSlot의 VAlign은 Top으로 바꿔 내용 높이 변화에도 위젯 상단이 기준이 되게 한다. 기본값과 현재 플레이어 WBP의 ModuleWidgetGap은 0px다. 위젯 X/리드라인 소켓 투영/선택 및 롤백 로직은 변경하지 않았다.

## 2026-10-14 — 정보창 확장 중 소켓 배율 유지

CreateLeaderWidgets의 ScaleBox.Stretch를 ScaleToFit→ScaleToFitX로 변경했다. SScaleBox 엔진 구현상 전자는 min(가용너비/필요너비, 가용높이/필요높이), 후자는 가용너비/필요너비를 사용한다. SocketInfo의 Collapsed→표시로 루트 필요 높이가 달라져도 배율이 영향을 받지 않는다. 상단 정렬과 선 기준 위치, Canvas 컨테이너 크기는 유지한다.

## 2026-10-14 — 테스트 인벤토리 데이터 연결

UTerInventoryBlueprintLibrary는 데이터 함수만 제공한다. GrantInventoryTestItems는
권한 있는 TerPlayerState의 InventoryManager에 정의별 부족 수량만 AddItemDefinition으로
지급한다. null 정의·비양수 수량은 지급하지 않고, Shipping에서는 0을 반환한다.
GetInventoryListItems는 실제 FTerInventoryEntry의 ItemInstance를 UObject 배열로 반환한다.

WBP_InventoryPlayerWidget EventGraph:
Construct → UseTestInventoryItems 분기 → 선택적으로 GrantInventoryTestItems → Set List Items.
분기의 False도 Set List Items로 합류한다. Get Owning Player를 두 데이터 함수에 전달하고
GetInventoryListItems 결과를 CommonListView_88의 InListItems에 연결한다.
CommonListView_88의 bIsVariable만 활성화했으며 기존 엔트리 클래스는 유지했다.

WBP_InventoryPlayerModuleWidget EventGraph:
OnListItemObjectSet → Cast To TerItemInstance → GetDefinition → GetDisplayName →
기존 CommonTextBlock_32.SetText. 기존 Construct와 색상 설정 그래프는 보존했다.
Designer 계층과 스타일은 변경하지 않았고 C++에서는 위젯을 생성하거나 래핑하지 않는다.
현재 갱신 시점은 Construct이며 실시간 변경 구독과 네트워크 복제 추가는 별도 범위다.


## 2026-10-19 — 헤더/구현 불일치 복구

관측: 최신 UBT 로그에서 InventoryScreen, InventoryCamera, InventoryCameraRequest의 C2065와 HandleInventoryClosed의 C2039 발생. Git 미해결 인덱스와 소스 충돌 마커는 없었으나 cpp 구현에 대응하는 private 선언이 누락돼 있었다.

복구: InventoryScreen을 Transient UPROPERTY TObjectPtr로 보관하여 열린 화면의 수명을 추적한다. 카메라는 TWeakObjectPtr, 요청은 기존 FTerCameraRequestHandle을 사용한다. 기존 OnDeactivated AddUObject/RemoveAll 콜백에 맞는 일반 멤버 함수 선언을 복원한다. 중복 Camera/TerCameraComponent.h include도 하나 제거했다. 기존 열기/닫기, 프로필 변경, 입력 및 BP 구성 로직은 변경하지 않는다.


## 2026-10-19 — 컨트롤러 소유 제거와 Extension 화면 열기

컨트롤러의 인벤토리 UI 상태, 직접 생성/카메라 요청, Native Inventory 바인딩 및 Ability 입력 가로채기를 제거한다. 공통 Ability 입력 전달은 유지한다. GA_UIOpen 에셋은 별도 입력의 기존 Ability이므로 수정하지 않으며 Pause 메뉴는 더 이상 이를 실행하지 않는다.

TerUIManagerSubsystem::PushExtensionWidgetForPlayer는 현재 등록된 Extension 데이터에서 정확한 태그를 조회한다. Priority가 높은 항목을 선택하고 ActivatableWidget 클래스인지 검사한 후 기존 PushWidgetForPlayer에 전달한다. Extension 등록 때 이미 비동기 로드/수명 관리한 클래스를 재사용하며 동기 로드를 추가하지 않는다. Extension 등록과 Menu 스택 활성화는 별개의 단계다. 해당 메뉴 태그의 상시 표시용 ExtensionPoint는 새로 만들지 않는다.

Pause 메뉴는 InventoryExtensionTag만 소유한다. InventoryScreen은 NativeOnActivated에서 BP가 지정한 모드와 프로필을 UI 우선순위로 요청한다. BP OnActivated 초기화 전에 요청을 만든다. 화면 종료/파괴 시 요청을 해제한다. 소켓 프로필 변경 API도 화면으로 이동하여 PlayerController 캐스트를 제거한다.

WidgetTree, SizeBox, ScaleBox, Brush, 레이아웃과 위젯 애니메이션은 수정하지 않는다.

## 2026-11-11 — 무기 링크 페이즈·슬롯 연결 복구

기준: develop / 649007e8a + 기존 미커밋 변경 포함. 사용자 승인 범위: 대검 링크 상세 화면 표시 및 클릭 시 대검 장착 정보 선택 복구.

원인: WBP_InventoryPlayerWidget의 WeaponModuleLink는 Weapon 페이즈/GreatSword 슬롯, GreatSwordModuleLink는 None 페이즈/Katana 슬롯으로 저장돼 있었다. 도킹 프레임은 Link.Phase로 표시 대상을 결정하고 클릭은 Link.WeaponSlot을 ActiveWeaponSlot으로 전달하므로, 대검은 무기 상세 화면에서 숨겨지고 슬롯 선택도 잘못 전달됐다.

실제 적용: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget의 두 링크를 모두 Weapon 페이즈로 설정했다. WeaponModuleLink는 Ter.Item.Equipment.Slot.Weapon.Katana[0], GreatSwordModuleLink는 Ter.Item.Equipment.Slot.Weapon.GreatSword[0]으로 연결했다. 서로 다른 슬롯 타입의 인덱스 0이며, UI의 1번/2번 무기 의미를 인덱스 0/1로 변경하지 않았다. 기존 MI_Inventory_Icon_KatanaMesh 및 MI_Inventory_Icon_GreatSword 아이콘 할당도 확인·보존했다. C++/레이아웃/VM 생성과 View Binding 연결 변경 없음.

검증: PIE를 종료하고 에셋 템플릿만 수정했다. BP 컴파일 BS_UP_TO_DATE, save True 및 저장 후 두 링크 설정 재조회 확인. 수정 후 PIE/빌드 미실행. 사용자 확인: 전신샷에서 대검 클릭 → 무기 상세에 카타나·대검 두 아이콘 표시 → 대검 선택 표시 및 대검 장착 정보 → 카타나 클릭 시 카타나 장착 정보 → 빠른 반복 전환. 추가 에디터 설정 필요 없음.

백업: Saved/Backups/InventoryWeaponLinkFix-20261111/WBP_InventoryPlayerWidget.uasset. 현재 에디터는 열려 있고 PIE는 종료 상태이다.
