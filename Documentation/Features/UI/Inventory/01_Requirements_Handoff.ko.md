## 2026-11-14 · 귀·꼬리·이기어검 인벤토리 마스크

기준: develop / a15a9fbf3 + 미커밋 변경.

인벤토리 배경 효과에서 스겟 귀/꼬리와 플레이어 이기어검 비트를 제외하는 연결을 보완했다. M_Suget_Ear/M_Suget_Tail의 반투명 Custom Depth 쓰기를 켜고, InventoryEntry modifier가 직접 부착되지 않은 플레이어 소유 액터(소유자 체인 포함)의 보이는 메시도 수집한다. 다른 플레이어/적은 제외한다. 인벤토리 종료 후 기존 스텐실 복구 경로를 사용한다. 사용자는 인벤토리를 열어 귀/꼬리/비트 색상 유지, 닫은 뒤 원상복구를 확인한다. 필수 수동 에디터 설정은 없다.

# 인벤토리 메뉴 연결 안내

2026-11-14 추가: 귀/꼬리의 Opacity Mask Clip Value를 0으로 변경하여 화면 홀로그램 투명도는 유지하고 깊이 마스크에는 메시 전체를 채운다. PIE 확대 화면에서 내부 줄무늬 아웃라인이 사라지고 외곽만 남는 것을 확인했다. 인벤토리 진입 후 생성된 소유 장비도 이벤트로 처리하며 종료 시 구독을 해제한다. 최신 C++ 빌드 성공. 필수 수동 설정은 없다. 기준 develop/a15a9fbf3 + 미커밋 변경.

> 2026-11-11 정리 이후 현재 경로·삭제 범위·검증 상태는 [정리 인수인계](Cleanup/01_Handoff.ko.md)를 먼저 참고한다. 아래의 Refac 및 구형 소켓 컬렉션 경로는 과거 기록이다.

> 2026-10-15 소켓 컬렉션 개편의 최신 요구사항은
> [개편 요구사항](SocketCollections/01_Requirements_Handoff.ko.md)을 참고한다.
> 아래는 기존 구현·요구사항 변경 이력이며, 초기 일시정지 안내 등은 최신 동작과 다르다.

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

## 2026-10-14 — 플레이어 실루엣·소켓 리드라인

인벤토리의 플레이어 몸체는 사각 마커가 아닌 실루엣 아웃라인으로 표시한다.
소켓→화면 끝점의 가상 선은 몸 안에서도 계산하지만, 실제 선은 몸체 마스크 밖에만 표시한다.
모듈 교체, 끝점의 아이템 위젯, 입장 애니메이션은 이번 범위에 포함하지 않는다.

WBP_InventoryScreen의 Class Defaults → Inventory → Body에서 설정한다.
- Show Body Leaders: 표시 켜기/끄기.
- Outline: 아웃라인 색(Alpha 포함)과 픽셀 두께.
- Leaders: 선 색·두께 및 Socket Leaders 배열(최대 16개의 유효 항목).
- Socket Name: 기본 플레이어 메시의 소켓 또는 본 이름.
- Mesh Component Name: 비우면 CharacterMesh0, 다른 메시라면 해당 컴포넌트 이름.
- End Position: 플레이어 화면의 정규화 끝점. (0,0) 좌상단, (1,1) 우하단.
- Horizontal Length: 끝점 직전 수평 구간의 픽셀 길이.

실제 모듈 소켓 이름이 아직 지정되지 않아 저장된 목록은 비워 두었다.
head, upperarm_l, upperarm_r, pelvis를 이용한 4개 선은 PIE 검증용 임시 목록이며 저장하지 않았다.
아웃라인은 플레이어 Actor의 현재 가시 SkeletalMeshComponent들을 함께 사용하므로 의상도 포함한다.
기본 CharacterMesh0가 숨겨진 SchoolGirl 캐릭터에서도 가시 의상/몸체에 아웃라인이 적용된다.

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
# 소켓 모듈 위젯 연결 — 2026-10-14

플레이어 리드라인 끝의 수평선 위에는 `WBP_InventoryPlayerSocketWidget`, 그 옆에는
`WBP_InventoryModuleScanInfoWidget`을 표시한다. Scan Info는 기존 타겟 정보 디자인을
복제한 별도 에셋이며, 원본 타겟 Scan Info의 표시 동작은 변경하지 않는다.

설정은 `WBP_InventoryPlayerWidget`의 Class Defaults에서 한다.
- `Inventory > Body > Leaders > Socket Leaders`: 소켓별 Module Name / Description / Stats.
- `Inventory > Module Widgets`: 두 위젯 클래스, 소켓 위젯 높이, 정보창 크기, 위젯 간격.
- `WBP_InventoryModuleScanInfoWidget > Class Defaults > Inventory > Module Info`:
  복호화 시간, 행별 시작 간격, 임시 문자 교체 주기, 미복원 불투명도, 생성·완료 블링크.

게임 중에는 플레이어 패널 참조에서 `Set Socket Module Info`를 호출한다.
Socket Index는 Socket Leaders 배열의 0부터 시작하는 인덱스이며, 이름·설명·성능을
입력하면 두 위젯의 이름과 정보가 갱신되고 복호화 연출을 다시 실행한다.
잘못된 인덱스는 false를 반환한다. 현재 정보는 BP 임시 값이며 실제 장비 데이터 연결은 후속 범위다.

현재 두 끝점은 위젯이 화면 안에 보이도록 (0.70, 0.35), (0.70, 0.60),
수평선 길이는 각각 360px로 저장했다. 기존 (0,0) 디버그 값은 사용하지 않는다.

## 2026-10-14 — Scan Info를 소켓 BP 내부에서 제어 (최신 방식)

이 절이 앞의 C++ 별도 Scan Info 생성·배치 방식을 대체한다.
`WBP_InventoryPlayerSocketWidget`의 부모는 `TerInventorySocketWidget`이다.
Designer에서 기존 `WBP_InventoryModuleScanInfoWidget`을 원하는 곳에 직접 배치하고,
위젯 이름은 `ModuleScanInfo` 또는 기존 `WBP_InventoryModuleScanInfoWidget`을 사용한다.
Visibility는 Hidden 또는 Collapsed로 둔다.
C++는 이 위젯을 생성하거나 위치·크기를 배치하지 않는다.

소켓 영역을 좌클릭하면 내부 정보창을 표시하고 현재 모듈 정보를 넣어 복호화·블링크를
시작한다. 소켓 내부에 Button이 입력을 처리한다면 Button의 OnClicked에서
자신(Self)의 `Show Module Info`를 호출한다. 닫기는 `Hide Module Info`를 호출한다.
같은 소켓을 다시 누르면 복호화를 다시 실행하며 자동 토글은 하지 않는다.
다른 소켓의 정보창을 강제로 닫지는 않는다.

`WBP_InventoryPlayerWidget > Socket Leaders`의 BP 정보 입력과 런타임
`Set Socket Module Info`는 유지한다. 숨긴 정보창은 데이터만 보관하고 클릭 시 최신 값을
표시한다. 열린 정보창은 갱신 즉시 새 정보로 다시 재생한다. 메뉴 재활성화 시 정보창은 숨긴다.
이전에 노출했던 Module Info Widget Class / Module Info Size 속성은 제거했다.

정보창 배치와 클릭 버튼은 사용자 Designer 작업 범위다. 현재 소켓 WBP에 이미 배치된
WBP_InventoryModuleScanInfoWidget을 그대로 연결하며 별도 추가는 필요 없다. 선택 전 소켓 모양이 늘어나지 않도록
Hidden으로 자리를 유지하거나, Canvas/Overlay 안에 정보창을 겹쳐 배치한다.

## 2026-10-14 — 소켓·Scan Info 코드 정리

BP 함수 이름·핀·속성 및 Designer 배치 방식은 유지한다. 클릭 시 최신 정보로 복호화,
숨김 중 갱신, 메뉴 재활성화 시 숨김의 사용법은 이전과 같다.
재생마다 원문·색상을 복원하고 초기화하되, Designer 위젯 참조와 같은 원문의 글자 경계는
재사용한다. 복원 순서는 매 재생 랜덤이며 행 시작 간격은 재생 시작 시 계산한다.
동적 위젯 추가·제거는 현재 범위 밖이며 고정된 Designer 계층을 전제로 캐시한다.

## 2026-10-14 — 소켓 표시 BP 이벤트

WBP_InventoryPlayerSocketWidget의 Event Graph에서 Event On Module Info Shown을 추가하고 Play Animation에 연결한다. 소켓 클릭 또는 Show Module Info 성공 직후 실행하며, 같은 소켓 재클릭에도 실행한다. 열린 정보의 데이터 갱신만으로는 이 이벤트를 실행하지 않는다.

## 2026-10-14 — 소켓 단일 선택 및 롤백

인벤토리 패널에서 한 소켓만 선택한다. 같은 소켓 재클릭은 선택·복호화·애니메이션을
다시 실행하지 않는다. 다른 소켓을 선택하면 이전 소켓은 롤백하고 새 소켓은 선택 연출을 실행한다.
처음부터 선택되지 않은 소켓에는 불필요한 롤백을 재생하지 않는다.

기존 On Module Info Shown → WGA_Selected 연결을 유지한다. 기본 롤백은 WGA_Selected
역재생이며 완료 후 Scan Info를 숨긴다. 별도 롤백이 필요하면 BP에서
On Module Info Deselected를 구현하고 애니메이션 완료 후 Complete Module Info Rollback을
호출한다. 다시 선택된 소켓은 이전 롤백의 완료 요청으로 숨겨지지 않는다.
선택 조회는 Is Socket Selected를 사용한다. 임시 IsSelected 쓰기 변수는 제거했다.

## 2026-10-14 — 리드라인과 위젯 상단 연결

리드라인 수평선에 소켓 위젯 상단을 맞추고 위젯을 아래쪽에 표시한다. Module Widget Gap=0이면 선과 위젯 상단이 붙고 양수이면 아래로 간격을 둔다. Socket Widget Height와 기존 BP 애니메이션은 유지한다.

## 2026-10-14 — 정보창 확장 중 소켓 배율 유지

소켓 내부 SizeBox가 고정이어도 바깥 ScaleBox의 ScaleToFit은 정보창 표시로 전체 필요 높이가 달라지면 전체 배율을 변경했다. 가로 기준 ScaleToFitX로 변경하여 HorizontalLength가 전체 표시 너비를 결정하고 높이 변화는 아래쪽 확장으로 처리한다. BP 애니메이션과 내부 SizeBox는 변경하지 않는다.

## 2026-10-14 — 테스트 아이템 지급과 목록 표시

인벤토리를 열면 기존 DA_TestItem, DA_TestItem1, DA_HealingPotion을 각 1개까지 보충하고
플레이어의 실제 보유 목록을 표시한다. 다시 열어도 같은 정의의 아이템을 중복 지급하지 않는다.
현재 정의의 표시 이름은 test, test, 테스트 아이템이다.

WBP_InventoryPlayerWidget의 Inventory > Testing > Use Test Inventory Items를 끄면
테스트 지급만 중단하고 기존 보유 목록은 계속 표시한다. 지급 대상은 EventGraph의
Make Array, 수량은 Grant Inventory Test Items의 Quantity Per Definition에서 변경한다.
테스트 함수는 Shipping에서 지급하지 않는다. 보유 목록은 화면을 열 때 갱신한다.

목록 표시와 항목 이름 연결은 BP 그래프에 작성했다. 기존 Designer 배치·크기·색상·
애니메이션은 유지했다. 아이템 사용·장착·필터링은 이번 범위에 포함하지 않는다.


## 2026-10-19 — 충돌 후 인벤토리 빌드 복구

TerPlayerController.h에서 누락된 인벤토리 화면 참조, 카메라 참조, 카메라 요청 핸들과 닫힘 콜백 선언을 복구했다. 기존 BP의 Inventory Widget Class / Inventory Camera Mode / Inventory Camera Profile 설정 및 위젯 디자인은 변경하지 않는다. 새로 연결할 BP 속성은 없다.


## 2026-10-19 — 현재 연결 방식: 메뉴 → Extension → 인벤토리 화면

이 절은 위의 컨트롤러 직접 연결 안내를 대체한다. 컨트롤러의 Inventory Widget Class / Camera Mode / Profile 및 직접 열기·닫기는 제거했다. Esc 메뉴의 인벤토리 버튼에서 등록된 Extension 태그를 사용해 Menu 레이어에 화면을 연다.

- Experience에서 사용하는 TerUIExtensionData: Extension Point Tag = Ter.UI.Extension.Menu.Inventory, Widget Class = WBP_InventoryScreen. HUD의 위치 태그에 인벤토리를 등록하지 않는다.
- WBP_PauseMenu → Class Defaults → Ter / Pause / Inventory → Inventory Extension Tag: 같은 태그 지정.
- WBP_InventoryScreen → Class Defaults → Inventory / Camera → Inventory Camera Mode: 기존 BP_UISequenceCamera, Inventory Camera Profile: Ter.Camera.Profile.UI.Inventory1.
- 소켓 포커스/전신 복귀는 WBP_InventoryScreen 자신에게 Set Inventory Camera Profile 호출.

C++에는 위젯 경로나 디자인을 고정하지 않는다. 새 화면은 Extension에서 교체하고 카메라 선택은 화면 BP에서 바꾼다. 화면이 닫히면 카메라 요청을 해제하며 게임을 일시정지하지 않는다. Esc/B의 상세 → 컬렉션 → 종료 분기는 기존 BP가 유지한다.

현재 실제 등록 에셋은 `/Game/Ter/UI/Hud/DA_HUDTestExtensions`이며 MainExperience와 HUDTestExperience가 함께 사용한다. 기존 MainMenu.Full의 내부 플레이어 패널 항목을 인벤토리 전체 화면의 전용 태그로 교체했다.

## 2026-11-11 — 무기 링크 페이즈·슬롯 연결 복구

기준: develop / 649007e8a + 기존 미커밋 변경 포함. 사용자 승인 범위: 대검 링크 상세 화면 표시 및 클릭 시 대검 장착 정보 선택 복구.

원인: WBP_InventoryPlayerWidget의 WeaponModuleLink는 Weapon 페이즈/GreatSword 슬롯, GreatSwordModuleLink는 None 페이즈/Katana 슬롯으로 저장돼 있었다. 도킹 프레임은 Link.Phase로 표시 대상을 결정하고 클릭은 Link.WeaponSlot을 ActiveWeaponSlot으로 전달하므로, 대검은 무기 상세 화면에서 숨겨지고 슬롯 선택도 잘못 전달됐다.

실제 적용: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget의 두 링크를 모두 Weapon 페이즈로 설정했다. WeaponModuleLink는 Ter.Item.Equipment.Slot.Weapon.Katana[0], GreatSwordModuleLink는 Ter.Item.Equipment.Slot.Weapon.GreatSword[0]으로 연결했다. 서로 다른 슬롯 타입의 인덱스 0이며, UI의 1번/2번 무기 의미를 인덱스 0/1로 변경하지 않았다. 기존 MI_Inventory_Icon_KatanaMesh 및 MI_Inventory_Icon_GreatSword 아이콘 할당도 확인·보존했다. C++/레이아웃/VM 생성과 View Binding 연결 변경 없음.

검증: PIE를 종료하고 에셋 템플릿만 수정했다. BP 컴파일 BS_UP_TO_DATE, save True 및 저장 후 두 링크 설정 재조회 확인. 수정 후 PIE/빌드 미실행. 사용자 확인: 전신샷에서 대검 클릭 → 무기 상세에 카타나·대검 두 아이콘 표시 → 대검 선택 표시 및 대검 장착 정보 → 카타나 클릭 시 카타나 장착 정보 → 빠른 반복 전환. 추가 에디터 설정 필요 없음.

백업: Saved/Backups/InventoryWeaponLinkFix-20261111/WBP_InventoryPlayerWidget.uasset. 현재 에디터는 열려 있고 PIE는 종료 상태이다.
