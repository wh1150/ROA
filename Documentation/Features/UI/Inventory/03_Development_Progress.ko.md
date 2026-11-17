## 2026-11-14 · 귀·꼬리·이기어검 인벤토리 마스크

기준: develop / a15a9fbf3 + 미커밋 변경.

갱신 2026-11-14. SugetMesh와 기본 무기 마스크는 있었으나 귀/꼬리 깊이쓰기가 꺼져 있었다. BP_CoopBit_C_0~2는 CustomDepth=false, Owner 체인으로 플레이어에 연결됨을 확인했다. 깊이쓰기 활성화 및 clip=0으로 귀/꼬리 실루엣을 채우고, 소유 액터 일회 수집/늦은 생성 이벤트 처리/종료 시 해제를 구현했다. C++ 빌드 성공. PIE 전신 및 스겟 확대에서 귀/꼬리 내부 가로 아웃라인 제거와 외곽 유지 확인. 머티리얼 저장 후 재시작했다. 재진입/마스크 복원 검증 진행 중. 모든 시야·거리 검증은 미완료다.

# 인벤토리 메뉴 개발 진행도

> 2026-11-11 정리 이후 현재 경로·삭제 범위·검증 상태는 [정리 인수인계](Cleanup/01_Handoff.ko.md)를 먼저 참고한다. 아래의 Refac 및 구형 소켓 컬렉션 경로는 과거 기록이다.

> 2026-10-15 소켓 컬렉션 개편 단계와 검증 기준은
> [개편 진행도](SocketCollections/03_Development_Progress.ko.md)를 참고한다.
> 아래의 완료·검증 기록은 기존 버전에 대한 기록이다.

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

## 2026-10-14 — 인벤토리 몸체 리드라인 1차 구현

- TerInventoryScreen.h/cpp: BP 소켓 목록·끝점·색·두께, 실루엣 마스크 및 메뉴 수명 정리 구현.
- M_InventoryBodyLeaders 및 재현용 Python 생성 스크립트 추가.
- Saved/Logs/InventoryBodyLeaders-build.log: Development 빌드 Succeeded.
- 머티리얼 실제 컴파일 통계: PS 267 / VS 148. 초기 RGB 연결 오류는 RGBA 연결로 수정했다.
- HUDTest PIE: SchoolGirlBody와 의상 메시의 실루엣 아웃라인을 시각 확인했다.
- 임시 head/upperarm_l/upperarm_r/pelvis 리드라인 4개가 몸체 외부부터 표시되는 것을 확인했다.
- 없는 소켓 추가 시 LeaderCount=4 유지, Show Body Leaders off 시 모든 메시의 기존 false/0 복원 확인.
- I 닫기 시 원래 CustomDepth/Stencil 복원 및 카메라 blendable 제거, pause=false 확인.
- Socket Leaders의 실제 모듈 연결은 디자이너가 BP에서 입력한다. 테스트 목록은 저장하지 않았다.

테스트 값을 set_editor_property로 주입한 세션의 PIE 종료 중 TransBuffer → WidgetTree → GameInstance
참조가 남아 PlayLevel.cpp:553 assertion으로 에디터가 종료됐다. 종료 직전 효과 정리는 통과했다.
일반 사용과 구분하기 위해 에디터를 재시작하여 런타임 속성 주입 없이 종료를 재검증한다.

재검증: 에디터 재시작 후 런타임 속성 수정 없이 I 열기/I 닫기/PIE 종료를 실행했다.
가시 메시 11개의 아웃라인 적용, 저장 목록 0개 유지, PIE 정상 종료와 에디터 응답을 확인했다.
WBP_InventoryScreen을 새 부모 속성으로 컴파일·저장했다. 테스트 본 연결 목록은 저장하지 않았다.
첫 종료 오류는 테스트 세션의 Undo/WidgetTree 잔존 참조 경로에서 발생했으며 일반 종료에서는 재현되지 않았다.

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
머티리얼은 사용자가 옮긴 Materials/Elly/M_InventoryBodyLeaders 경로를 유지했다.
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
# 소켓 위젯·모듈 Scan Info — 2026-10-14

구현: 소켓별 BP 정보, 런타임 SetSocketModuleInfo, 기존 소켓 WBP 표시,
별도 모듈 Scan Info WBP 및 시차 복호화·생성·완료 점멸, DPI 좌표 변환, 비활성 시 숨김.
새 WBP_InventoryModuleScanInfoWidget은 원본 Target Scan Info를 복제하고 부모를 변경했다.
플레이어 WBP에 두 위젯 클래스와 두 소켓의 임시 정보를 저장했다.

검증: InventoryModuleWidgets-build.log에서 C++ 컴파일·링크 Succeeded.
PIE에서 소켓 위젯 두 개와 옆 정보창 두 개를 Shot SHOWUI 화면으로 확인했다.
SetSocketModuleInfo(0, Test Module, Runtime updated, Power +10)는 true를 반환했고
복호화 완료 후 실제 세 텍스트가 새 값, 불투명도 1.0임을 확인했다.
인덱스 -1 요청은 false였다. I로 닫기·다시 열기 및 PIE 종료가 정상 동작했다.
플레이어·모듈 정보·공통 Screen WBP 세 개를 재컴파일하고 저장했다.
Designer Canvas 추가 시 생긴 GUID 잔여 정보는 엔진의 컴파일 fixup 후 재컴파일에서
경고 없이 정리됐다. 최종 구조는 런타임 Canvas 방식을 사용한다.

남은 범위: 실제 소켓별 장비 데이터 공급, 모듈 교체, 패키지 실행 검증.
현재 설명·성능은 Description not set / Stats not set이며 게임 수치를 의미하지 않는다.

## 2026-10-14 — 클릭 시 소켓 내부 Scan Info 표시

사용자 요구 변경: C++에서 별도 Scan Info를 붙이지 않고 소켓 WBP Designer에서
직접 배치한다. 정보창은 기본 숨김이며 해당 소켓 클릭 때만 표시·복호화한다.
소켓 부모 클래스, Show/Hide Module Info, 최신 데이터 캐시를 추가하고 기존 별도
Scan Info 생성·배치·메뉴 진입 자동 연출을 제거했다.

사용자가 배치할 위젯 이름은 ModuleScanInfo이며 기존 모듈 Scan Info WBP를 사용한다.
Button 사용 시 OnClicked → Self.ShowModuleInfo로 연결한다.
실제 장비 데이터 연결은 이전과 같이 후속 범위다.

검증: Saved/Logs/InventorySocketOwnedInfo-build.log 컴파일·링크 Succeeded.
소켓 WBP를 TerInventorySocketWidget으로 reparent하고 플레이어 패널·Screen BP를
재컴파일·저장했다. 사용자 Designer에는 Scan Info를 자동 배치하지 않았다.
임시 복제 소켓 WBP에 ModuleScanInfo를 배치한 PIE 검증에서 초기 Hidden,
숨김 중 갱신 후 ShowModuleInfo 성공, 최종 이름·설명·성능 및 불투명도 1.0,
다른 소켓의 숨김 유지, 열린 상태 런타임 갱신, 메뉴 재열기 시 모두 Hidden을 확인했다.
물리 마우스 클릭 경로와 사용자가 최종 배치할 실제 레이아웃은 아직 시각 검증하지 않았다.

검증 도중 PIE 상태에서 클래스 기본값을 임시 교체한 편집 트랜잭션이 GameInstance를
참조하여 PIE 종료 시 PlayLevel.cpp:553 충돌을 일으켰다. 런타임 코드에는 editor property
변경이 없으며, 같은 검증 방식은 사용하지 않는다. 원래 소켓 클래스는 변경 직후 복원했고
디스크에는 기존 클래스가 저장되어 있다. 검증용 WBP는 정리 후 일반 실행을 재확인한다.

추가 확인: 사용자가 실제 소켓 WBP에 WBP_InventoryModuleScanInfoWidget 이름으로
Scan Info를 배치해둔 상태였다. ModuleScanInfo 바인딩이 없으면 기존 이름의 인스턴스를
찾도록 연결했고 위치·크기·계층은 그대로 유지했다. 앞의 "실제 소켓에 정보창 없음" 판정은
이름 불일치로 인한 것이었으며, 새 정보창을 추가할 필요는 없다.
검증용 WBP는 삭제했고 저장된 SocketWidgetClass가 원래 WBP인 것을 재시작 후 확인했다.
PIE 중 편집 속성을 변경하지 않는 일반 열기·닫기·PIE 종료는 정상 완료했다.

## 2026-10-14 — 인벤토리 소켓·정보 표시 리팩터링

변경 범위: TerInventoryModuleInfoWidget과 TerInventoryPlayerWidget의 h/cpp.
소켓 BP API·Designer·위젯 에셋의 계층은 변경하지 않았다.
원문 복원/재생 초기화의 중복, 재생별 전체 위젯 검색, 같은 원문의 글자 경계 재계산,
Tick의 행 지연 계산 및 완료 문자열 반복 SetText를 정리했다.
리드라인 파라미터 이름 캐시, 프레임 내 메시/좌표 조회 공유, 불필요한 숨김/표시 반복 제거,
고정 슬롯 상수와 Allman 스타일을 적용했다.

빌드: Saved/Logs/InventoryCodeCleanup-build.log 컴파일·링크 Succeeded.
백업: Saved/Backups/InventoryCodeCleanup (변경 전 소켓·정보 위젯 코드).

PIE 회귀 검증: 실제 WBP_InventoryPlayerSocketWidget 2개의 초기 숨김, 숨김 중 데이터
갱신 후 표시, 재생 도중 ReplayReveal/정보 갱신, 다른 소켓 숨김 유지가 통과했다.
최종 이름 Cache Check / 설명 Updated during reveal / 성능 Power +9 및 세 텍스트
불투명도 1.0을 assert로 확인했다. 같은 정보 재생 후 원문 복원, 메뉴 재열기 시 숨김,
리드라인 MID LeaderCount=2, 정상 PIE 종료를 확인했다.
실제 프레임 시간·GPU 비용을 비교 측정하지 않았으며 패키지 실행은 이번 검증 범위 밖이다.

## 2026-10-14 — 소켓 표시 BP 이벤트

소켓 표시 직후 BP 애니메이션 연결을 위한 OnModuleInfoShown 이벤트를 추가했다. 기존 마우스 핸들러의 Handled 반환과 표시 함수는 유지한다. 실제 애니메이션 선택·Play Animation 연결은 소켓 WBP에서 사용자가 지정한다.

검증: Saved/Logs/InventorySocketBPEvent-build.log 컴파일·링크 Succeeded.

## 2026-10-14 — 소켓 단일 선택 및 롤백

단일 선택 소유권, 동일 소켓 중복 입력 무시, 이전 소켓 롤백 이벤트, 기본 WGA_Selected
역재생과 완료 후 숨김, 커스텀 롤백 완료 함수, IsSocketSelected 조회를 추가했다.
사용자가 제거를 허용한 임시 IsSelected 변수는 삭제했다.
현재 소켓 BP 라이브 그래프의 OnModuleInfoShown → PlayAnimation(WGA_Selected) 3개 노드는
변경하지 않고 그대로 사용한다. 별도 롤백 이벤트를 구현하면 기본 역재생을 교체할 수 있다.

검증: Saved/Logs/InventorySocketSelection-build.log 컴파일·링크 Succeeded.
기존 WGA_Selected Getter가 계속 접근할 수 있도록 애니메이션 바인딩은 BlueprintReadOnly로
노출했고 소켓·플레이어 WBP를 재컴파일·저장했다.
PIE에서 두 소켓 초기 미선택, 첫 소켓 선택, 애니메이션 일시정지 후 같은 소켓 요청 시
시간·정지 상태 유지, 다른 소켓 선택 시 이전 소켓 롤백 시작과 완료 후 숨김을 assert로 확인했다.
빠른 A→B→A 전환과 A의 오래된 완료 요청에서 현재 선택·가시성이 유지됐으며,
메뉴 재열기에서 두 소켓 미선택·숨김으로 초기화됨을 확인했다. PIE 종료 정상.
현재 BP의 WGA_Selected 기본 역재생 경로를 검증했으며 별도 커스텀 BP 롤백은 미작성이다.

## 2026-10-14 — 리드라인과 위젯 상단 연결

위젯 위치를 선 위 배치에서 선 아래 배치로 변경하고 ScaleBoxSlot을 Top 정렬했다. 사용자가 설정한 SocketWidgetHeight=300px는 유지하며 현재 ModuleWidgetGap만 8→0px로 변경했다. 롤백 애니메이션 수정은 사용자 범위로 유지한다.

검증: Saved/Logs/InventorySocketTopAnchor-build.log 컴파일·링크 Succeeded.
플레이어 WBP 재컴파일·저장 및 ModuleWidgetGap=0, SocketWidgetHeight=300을 확인했다.
Shot SHOWUI의 Saved/Screenshots/WindowsEditor/ScreenShot00021.png에서 두 리드라인이
소켓 헤더 상단에 닿고 선택된 정보창은 아래로 펼쳐지는 것을 시각 확인했다.
이 UI에서 Python GetCachedGeometry 조회가 상위 Canvas까지 0을 반환해 좌표 assert는
검증 수단으로 사용할 수 없었다. 패널 자체는 Visible이었으며 숨김이라는 초기 추정은
실제 캡처에서 배제했다. 수치 검증 성공으로 기록하지 않는다. PIE 종료 정상.

## 2026-10-14 — 정보창 확장 중 소켓 배율 유지

원인: 현재 BP SocketInfo는 Collapsed이며 WGA_Selected가 Visibility/RenderOpacity를 바꾼다. 기존 외부 ScaleToFit이 자식 필요 높이 변화에 따라 소켓 전체 배율을 변경했다. 소켓 생성부를 ScaleToFitX로 바꾸고 컨테이너 높이 툴팁을 수정했다. 내부 SizeBox·애니메이션 에셋은 변경하지 않았다.

검증: Saved/Logs/InventorySocketScale-build.log 컴파일·링크 Succeeded.
PIE에서 외부 ScaleBox Stretch=ScaleToFitX를 확인했다. ForceLayoutPrepass 후 소켓 필요 크기는
접힘 500×88, 펼침 500×536으로 변했지만 너비는 동일했다. Canvas 슬롯 너비도 유지하므로
가로 기준 배율은 동일하다. 사용자도 실제 표시가 정상이라고 확인했다.
ScaleBox는 TerInventoryPlayerWidget::CreateLeaderWidgets에서 런타임에 생성하며 소켓 WBP
Designer의 내부 위젯이 아니다. Canvas → ScaleBox → 소켓 WBP → 내부 SizeBox 구조다.

## 2026-10-14 — 테스트 아이템 지급과 실제 목록 연결 완료

데이터 전용 TerInventoryBlueprintLibrary.h/.cpp를 추가하고 플레이어 목록과 엔트리
WBP 2개의 EventGraph에 지급·목록 설정·이름 표시를 연결했다. 테스트 지급 토글 기본값은
true이며 기존 테스트 정의 3종을 각 1개까지 보충한다. 기존 UI 디자인은 유지했다.

검증:
- Saved/Logs/InventoryTestItems-build.log: TerGameEditor 컴파일·링크 Succeeded.
- 두 WBP 컴파일: UpToDate, error_count=0. 저장 완료.
- L_HUDTest PIE: 열기 전 2개 → 열기 후 3개. 각 정의의 스택은 1.
- 실제 ListView 항목 3개, 표시된 엔트리 텍스트 test / test / 테스트 아이템 확인.
- 같은 정의 재지급 반환값 0, 닫기·재열기 후 보유 항목 수 3 유지.
- Saved/Screenshots/WindowsEditor/ScreenShot00023.png에서 목록 3행 시각 확인.
- PIE 종료 정상. Shipping 빌드와 멀티플레이 검증은 수행하지 않았다.

실시간 아이템 증감 시 목록 자동 갱신, 사용·장착 기능은 이번 구현 범위 밖이다.


## 2026-10-19 — 인벤토리 충돌 오류 수정

- 확인: Git 미해결 충돌 0개, 소스 충돌 마커 없음. 최신 UBT 로그의 컨트롤러 헤더 선언 누락을 원인으로 확인.
- 구현 완료: 화면/카메라/카메라 핸들/닫힘 콜백 선언 복구, 중복 include 제거.
- 검증: diff --check 통과. TerGameEditor Win64 Development 전체 빌드 성공(54.30초). 로그: Saved/Logs/InventoryConflictFix-build.log.
- 미검증: PIE의 인벤토리 열기/닫기 및 카메라 복귀. BP 에셋은 수정하지 않았다.


## 2026-10-19 — 메뉴 / Extension 연결 전환

- 구현: 컨트롤러 인벤토리 직접 연결 제거, 화면 카메라 수명 처리, Extension 태그로 메뉴 열기 공통 함수 및 전용 태그 추가.
- 완료: DA_HUDTestExtensions의 MainMenu.Full → WBP_InventoryPlayerWidget 항목을 Menu.Inventory → WBP_InventoryScreen으로 교체. 이 데이터는 MainExperience와 HUDTestExperience가 함께 사용한다.
- 완료: WBP_PauseMenu 태그 지정 및 WBP_InventoryScreen의 BP_UISequenceCamera / Inventory1 설정. 소켓 상세·전신 복귀 BP 호출을 화면 자신으로 변경하고 컨트롤러 캐스트 2개를 제거했다.
- 검증 완료: TerGameEditor Win64 Development 전체 빌드 성공(38.51초), 로그 Saved/Logs/InventoryMenuOwnership-build.log.
- 검증 완료: InventoryScreen BP UpToDate. PauseMenu BP UpToDateWithWarnings로 컴파일·저장(컴파일 오류 없음).
- 검증 완료: HUDTest PIE에서 Esc와 동일한 TogglePauseMenu → Inventory 버튼 핸들러 실행 후 CommonUI 로그에 InventoryScreen 활성화/포커스 기록 확인. 사용자가 화면과 카메라의 실제 동작을 정상 확인했다. 실시간 사용자 조작 때문에 후속 시점의 active-screen 개수는 안정적인 단독 테스트로 사용하지 않았다.
- 주의: CommonUI 기본 Back 액션 미지정 로그가 남는다. 기존 수동 Esc/B 처리는 유지하며 이번 범위에서 프로젝트 전역 입력 설정은 변경하지 않았다.
- 미검증: 패키징, 분할화면. 카메라 해제는 NativeOnDeactivated/NativeDestruct에 구현했으나 별도 자동화 테스트는 추가하지 않았다.
- 원본 BP/Extension 백업: Saved/InventoryMenuMigration. 위젯 레이아웃은 변경하지 않았다.

## 2026-11-11 — 무기 링크 페이즈·슬롯 연결 복구

기준: develop / 649007e8a + 기존 미커밋 변경 포함. 사용자 승인 범위: 대검 링크 상세 화면 표시 및 클릭 시 대검 장착 정보 선택 복구.

원인: WBP_InventoryPlayerWidget의 WeaponModuleLink는 Weapon 페이즈/GreatSword 슬롯, GreatSwordModuleLink는 None 페이즈/Katana 슬롯으로 저장돼 있었다. 도킹 프레임은 Link.Phase로 표시 대상을 결정하고 클릭은 Link.WeaponSlot을 ActiveWeaponSlot으로 전달하므로, 대검은 무기 상세 화면에서 숨겨지고 슬롯 선택도 잘못 전달됐다.

실제 적용: /Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget의 두 링크를 모두 Weapon 페이즈로 설정했다. WeaponModuleLink는 Ter.Item.Equipment.Slot.Weapon.Katana[0], GreatSwordModuleLink는 Ter.Item.Equipment.Slot.Weapon.GreatSword[0]으로 연결했다. 서로 다른 슬롯 타입의 인덱스 0이며, UI의 1번/2번 무기 의미를 인덱스 0/1로 변경하지 않았다. 기존 MI_Inventory_Icon_KatanaMesh 및 MI_Inventory_Icon_GreatSword 아이콘 할당도 확인·보존했다. C++/레이아웃/VM 생성과 View Binding 연결 변경 없음.

검증: PIE를 종료하고 에셋 템플릿만 수정했다. BP 컴파일 BS_UP_TO_DATE, save True 및 저장 후 두 링크 설정 재조회 확인. 수정 후 PIE/빌드 미실행. 사용자 확인: 전신샷에서 대검 클릭 → 무기 상세에 카타나·대검 두 아이콘 표시 → 대검 선택 표시 및 대검 장착 정보 → 카타나 클릭 시 카타나 장착 정보 → 빠른 반복 전환. 추가 에디터 설정 필요 없음.

백업: Saved/Backups/InventoryWeaponLinkFix-20261111/WBP_InventoryPlayerWidget.uasset. 현재 에디터는 열려 있고 PIE는 종료 상태이다.

## 2026-11-17 — 모듈 Preview→Overview 연동 배치

요청: 모듈 링크의 이동·해칭을 레이아웃 기준으로 바꾼다. 아이콘·목록은 하나의 WBP를 재사용하며, 디자이너에 배치한 Preview(전신샷) 위젯이 연동된 Overview(선택) 위젯의 위치·크기로 보간된다. 크기는 바깥 SizeBox가 아니라 위젯 자체 설정으로 바꾼다.

구현:
- `UTerInventoryModuleLinkWidget`(WBP_ModuleLink)에 추가한 항목:
  - `IconSize`: WBP 내부 `IconSizeBox`에 적용한다.
  - `OverviewTarget`, `SocketList`: 이름 드롭다운으로 지정한다.
  - `ListEntryCount`: -1은 전체, 0은 해칭만 표시한다.
- `UTerInventoryModuleSocketListWidget`(WBP_ModuleSocketList)에 추가한 항목: `ListSize`(내부 `ListBounds`), `OverviewTarget`.
- 다른 아이콘의 `OverviewTarget`으로 지정된 위젯은 투명한 자리가 된다. 렌더 불투명도 0, HitTestInvisible이며 레이아웃은 유지한다.
- Preview 위젯은 선택 진행도에 따라 Overview 위젯의 좌상단과 크기로 보간한다. 축별 배율이며 피벗을 보정한다. 전신샷 순서는 페이즈 순서다.
- 제거한 항목:
  - 모듈 배열 `ModuleEntries`, 런타임 생성 레이어
  - 아이콘별·그룹 WBP
  - 링크 5개와 프리뷰 목록 바인딩
  - `DockedIconScale`, `WeaponDockLinkGap`
- WBP_InventoryWidget 구성:
  - 모든 모듈을 `{모듈}ModuleOverviewBound`(Overlay) 하나로 묶었다. 그 안에 `PreviewRow`(아이콘·간격·목록)와 `OverviewRow`(아이콘 100×100·간격·목록)를 둔다.
  - 엘리 구조는 사용자 배치를 따랐고, 바깥 SizeBox만 IconSize로 바꿨다.
  - 무기는 일본도·대검 아이콘 두 개이며 목록이 없다.
  - 기존 링크 인스턴스 값(머티리얼·소켓·오프셋·대기)은 Preview 아이콘으로 옮겼다.

검증:
- 완료: TerGameEditor 전체 빌드 성공, WBP 컴파일 오류 없음.
- 완료 (HUDTest PIE):
  - Overview 위젯은 투명하고 Preview는 제자리에 있다.
  - 엘리를 선택하면 Preview 아이콘이 배율 (1.389, 1.25)과 피벗 보정으로 Overview 아이콘(100×100) 자리에 맞고, 목록도 Overview 목록 자리에서 표시된다.
  - 무기를 선택하면 아이콘 두 개가 각각 Overview로 이동한다.
  - 전신샷으로 복귀하면 모두 변환이 0으로 돌아간다.
- 미검증: 실제 마우스 호버 연출, 해상도 변경, 패키징. BackInputRouting 테스트는 이번 구조에서 다시 실행하지 않았다.

주의:
- PIE 중에 Python set_editor_property로 런타임 위젯을 수정하면 트랜잭션이 PIE 오브젝트를 붙잡아 PIE 종료 시 크래시가 난다(2026-11-17 1회 발생).

백업: Saved/Backups/InventoryModuleGroup-20261116.

### 2026-11-17 후속 — 사용자 구조 변경 반영

- 사용자 변경 사항:
  - SocketHeaderLayout/SocketListBounds/SocketListOverlay/ModuleLinkDockAnchor를 삭제했다.
  - SocketSelectionIndicator와 WBP_ElectronicGauge를 SocketBodyLayout으로 옮겼다.
  - Overview 행을 `Overlay_0`으로 옮겼다.
- 반영 내용:
  - 선택 인디케이터 위치 계산의 기준을 고정 위젯(SocketListOverlay)에서 인디케이터의 실제 부모로 바꾸고, `SocketListOverlay` 바인딩을 제거했다.
  - WGA_ModuleSocket_Open/Close에서 삭제된 위젯을 가리키던 트랙 2개를 제거했다. 두 애니메이션은 빈 상태로 남는다.
- 검증:
  - 빌드 성공, WBP 컴파일 오류 없음.
  - HUDTest PIE에서 엘리를 선택하면 인디케이터가 표시되고 목록의 첫 소켓 위치에 정렬됐다.
