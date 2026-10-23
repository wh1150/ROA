# 인벤토리 모듈 페이즈와 리드라인

작성: 2026-10-21

## 동작

전신샷 진입은 `None / Overview (No Selection)`이다. 캐릭터·무기·스겟 아이콘 모두
선택되지 않으며 해칭이 없다. 대상 옆 아이콘과 우하단의 같은 아이콘은 동일한
`Select Module Phase` 함수로 선택한다. 선택된 대상의 두 아이콘만 해칭된다.
좌우 버튼은 캐릭터 → 무기 → 스겟으로 순환한다. 같은 대상 재선택은 연출을 재시작하지 않는다.
모듈 화면에서 Esc/B는 전신샷 무선택 상태로 돌아가고, 전신샷의 Esc/B는 메뉴를 닫는다.

## BP 편집 위치

`/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryPlayerWidget` Designer:

- `SocketInfoVerticalBox`의 `CharacterModuleLink`, `WeaponModuleLink`, `SugetModuleLink`:
  사용자가 정리한 Overlay/VerticalBox 계층과 BP 슬롯에서 배치와 크기를 조절한다.
- 각 링크 선택 → `Module Link / Target`: Phase, Weapon Slot, Target Socket, Target Offset.
  Target Socket은 실제 메시 소켓/본 이름이며, None은 컴포넌트 원점이다. 잘못된 이름은 선만 숨긴다.
  Offset은 소켓 로컬 공간의 cm 단위다. Weapon Slot은 Weapon 모드에서만 표시된다.
- `Module Link / Appearance / Leader`: 생성 시간, 꺾임 앞 수평 길이, 선 두께.
- `Module Link / Appearance / Corner Scan`: Corner Delay(리드라인 완료 후 대기), Corner Scan(타겟 인포와 같은
  점 생성 → ㄱ자 확장 → 내부 점 점멸·소멸 설정), Corner Thickness(px), Corner Padding. 확장 후 ㄱ자는 유지된다.
- `Module Link / Appearance / Color`: 미선택/선택 색과 알파.
- `Module Link / Appearance / Icon / Icon Material`: 해당 아이콘의 원본 MI.
  이 속성은 링크 WBP의 PreConstruct에서 Image에 적용한다.
- `ModuleSocketOverlay`: 선택 아이콘의 이동 목적지와 소켓 목록을 배치한다.
  실제 장착 데이터나 아이템 분류 시스템은 이번 표시 연결에서 추가하지 않는다.
- 우하단 버튼: CharacterPhaseButton / WeaponPhaseButton / SugetPhaseButton.

`/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryModuleLink`:

- 공통 재사용 위젯. `PhaseButton`이 클릭 영역, `PhaseIcon`이 아이콘 Image다.
- 공통 아이콘 구성은 이 BP Designer에서 편집한다. 외부 배치는 호스트 BP가 관리한다.
- PreConstruct는 IconMaterial을 적용하고 런타임 MID의 Selected를 0으로 초기화한다.
- OnSelectionChanged는 MID의 Selected만 0/1로 변경한다.

`WBP_InventoryPlayerWidget`의 OnModulePhaseChanged 그래프가 목록과 두 위치의 선택 표시를
동기화한다. `WBP_InventoryScreen`은 메뉴 활성화 시 초기화/리플레이, Back 시 전신샷/닫기를 담당한다.

## 머티리얼과 대상

기존 `MI_Inventory_Icon_SchoolGirl`, `MI_Inventory_Icon_Katana`, `MI_Inventory_Icon_SugetBot`을 사용한다. 해칭은 각 Image의
독립적인 MID에서 `Selected`를 조절하므로 원본 MI의 저장된 Selected 값과 무관하게 선택 규칙이 유지된다.
해칭 간격·각도·속도 등은 기존 원본 MI에서 조정한다. 서로 다른 아이콘의 MID를 공유하지 않는다.

자동 대상은 소유 플레이어의 PresentationMesh 태그를 가진 표시 메시,
실제 장착 표시 메시, 컨트롤러의 ActiveSuget 메시다. 숨긴 애니메이션 메시를 우선하지 않는다.
원하면 Resolve Owner Target을 끄고 `Set Leader Target(Component)`로 다른 표시 컴포넌트를 공급한다.
컴포넌트 교체와 움직임은 현재 참조/위치를 읽으며, 존재하지 않는 대상에 가짜 선을 그리지 않는다.
HUDTest에 스겟이 없으면 스겟 아이콘의 선택은 가능하지만 해당 리드라인은 숨겨진다.

리드라인의 시작점과 아이콘의 Geometry는 Tick의 데스크톱 절대 좌표를 같은 위젯 로컬로 변환한다.
Paint의 창 기준 좌표를 혼합하지 않는다. 창 이동·해상도·DPI 변경 시에도 현재 위치를 사용한다.

## 검증 기록

최종 빌드·PIE·이미지 확인 결과와 미검증 항목은 `03_Progress.ko.md`에 구분해 기록한다.
변경 전 BP와 소스는 `Saved/Backups/InventoryPhases-*`, `InventoryPhasesBP-*`에 보관했다.

## 2026-10-22 — 시작 대기·아이콘 블링크·커브·위치 보정

`WBP_InventoryPlayerWidget` Designer에서 `CharacterModuleLink`, `WeaponModuleLink`,
`SugetModuleLink` 중 조정할 위젯을 선택한다. 각 인스턴스의 값은 서로 독립적이다.

| 카테고리 | 속성 | 의미 |
| --- | --- | --- |
| Module Link / Animation / Timing | Reveal Start Delay | 전체 연출 전 대기(초), 기본 0.2 |
| Module Link / Appearance / Leader | Leader Growth Curve | 시간 0~1 → 선 길이 0~1 |
| Module Link / Appearance / Corner Scan | Corner Scan › Outer Growth Curve | ㄱ자 확장 시간 0~1 → 길이 0~1 |
| Module Link / Appearance / Icon Reveal | Icon Delay | 연출 시작(리드라인 시작)부터 아이콘 블링크까지 대기(초). 리드라인·코너 시간과 독립 |
| 같은 카테고리 | Icon Blink Duration | 아이콘 블링크 전체 길이(초), 기본 0.4 |
| 같은 카테고리 | Icon Blink Curve | 시간 0~1 → 아이콘 불투명도 0~1 |
| 같은 카테고리 | Icon Blink Count | 커브가 없을 때의 점멸 횟수, 기본 3 |
| Module Link / Layout | Icon And Corner Offset | X+ 오른쪽 / Y+ 아래, Slate 단위 |

예를 들어 `Icon And Corner Offset = (120, 0)`으로 설정하면 현재 BP 배치를 기준으로
아이콘과 코너가 함께 오른쪽으로 120만큼 이동한다. 클릭 영역과 리드라인 끝점도 함께 이동한다.
기본값은 (0, 0)이므로 기존 배치는 유지한다. 슬롯을 이동하는 대신
BP의 렌더 위치 보정을 사용하며 C++에서 슬롯이나 위젯 계층을 변경하지 않는다.
런타임에 이 값을 변경할 경우 링크 BP의 `Refresh Link Placement`를 호출한다.

각 커브에는 Curve Float 에셋을 지정한다. 커브 입력은 실제 초가 아니라 각 연출의 정규화 시간이다.
커브가 없으면 리드라인/코너는 선형, 아이콘은 기본 켜짐/꺼짐 블링크를 사용한다.
Icon Blink Curve를 지정하면 Blink Count는 사용하지 않고 Details에서도 숨긴다.
코너스캔 값은 타겟 인포(`WBP_TargetInfoHUD`의 Corner Scan)와 같은 의미다. 현재 링크 BP에는 타겟 인포 값을 복사해 두었다.

전체 대기 후 연출이 시작되면 리드라인 → 코너스캔이 진행되고, 아이콘은 연출 시작 기준 Icon Delay 시점에 블링크를 시작한다.
현재 값 기준 참고 시각(연출 시작=0): 리드라인 완료 0.8, 코너스캔 시작 0.88, ㄱ자 확장 완료 약 2.08, 내부 점 소멸 완료 약 2.75.
대기 중 대상 옆 아이콘은 숨기며, 나타나기 전의 아이콘 클릭은 무시한다.
우하단 탐색 아이콘은 계속 사용할 수 있다. 블링크는 생성 불투명도만 바꾸고 선택 해칭과 독립이다.
각 연출은 완료 시 길이/불투명도 1로 정착한다. Replay Reveal로 전체 대기부터 재시작할 수 있다.

## 2026-10-22 — 소켓 목록과 공용 선택 인디케이터

아이콘 선택 → 블링크 → `ModuleSocketOverlay` 원점으로 이동/1.2배 확대 → 소켓 목록 표시.
선택한 링크 외의 링크와 모든 리드라인/코너는 숨긴다. Back은 현재 이동량에서 원래 위치와
배율로 복귀하고, 완료 즉시 기존 링크 표시 상태를 복원한다. 복귀 중 Back 연타는 메뉴를 닫지 않는다.

`WBP_InventoryPlayerWidget` Class Defaults:

- `Inventory / Module Dock / Animation`: Blink Duration/Count, Move Duration, Return Duration, Move Curve.
- `Inventory / Module Dock / Appearance`: Docked Icon Scale, 현재 WBP 설정 1.6.
- `Inventory / Module Sockets`: Character/Weapon/Suget Module Sockets 배열.
  각 항목의 Label, Icon, Additional Module Slots를 직접 편집한다.
  기본값은 엘리 5개(머리/가슴/등/손/발), 무기 4개(I~IV), 스겟 4개(빈 사각형)다.
  추가칸은 엘리/무기 각각 1, 스겟도 같은 구조를 사용하되 0이다. 스겟도 개수를 올릴 수 있다.
  엘리 부위별 그림은 Icon 브러시에 지정한다. 미지정 시 부위 이름을 표시한다.
- BP 변수 `Inventory / Socket Selection / Selection Indicator Interp Speed`: 인디케이터 보간 속도.
  기본 14이며 높을수록 새 행으로 빠르게 이동한다.

Designer의 `ModuleSocketListBounds / SocketListOverlay` 안에 소켓 목록과 공용
`SocketSelectionIndicator`가 있다. 인디케이터 크기·브러시는 여기서 편집한다.
행 BP는 `WBP_InventoryModuleSocketEntry`, 추가칸 BP는 `WBP_InventoryAdditionalModuleSlot`이다.
행 내부 `SelectionMark`는 간격용 숨김 요소다. 선택 표시는 호스트의 하나만 사용한다.
페이즈가 바뀌면 이전 목록 선택과 인디케이터 상태를 초기화한다.

`OnModuleSocketSelected`는 UI 선택 이벤트다. 실제 장착 요청이나 게임 데이터 변경은 아직 연결하지 않았다.
배치/표시/보간 setter는 모두 BP 그래프에 있으며, 런타임 C++은 위젯 계층을 재구성하지 않는다.

develop 통합 후 `Weapon Slot`은 슬롯 타입 태그와 인덱스를 가진 구조체다. 기본은
`Ter.Equipment.Slot.Weapon.Katana / 0`이다. HUDTest는 develop 맵을 유지하며 기존 Experience의
메뉴 Extension 경로로 인벤토리를 연다. 두 테스트 무기의 시각 설정은 develop 값을 유지했다.

뎁스 복귀에서는 아이콘 생성 블링크를 반복하지 않고, 선·코너만 재생성한다.
복귀 이동 자체의 시간은 `Inventory / Module Dock / Animation / Dock Return Duration`에서 조절한다.
처음 메뉴를 열거나 명시적으로 Replay Reveal을 호출할 때의 생성 연출은 유지한다.

복귀 재생성 대기는 각 Module Link의 `Module Link / Animation / Timing /
Decoration Replay Delay`에서 조절한다(기본 0.15초). 아이콘은 대기 없이 표시된다.
대기 후 타겟→아이콘 방향으로 선이 연결되고 코너스캔이 생성된다.
선의 시간/커브는 `Appearance / Leader`, 코너스캔의 시간/커브는
`Appearance / Corner Scan`의 기존 설정을 사용한다.

소켓 목록의 열기/닫기는 `WBP_InventoryPlayerWidget`의 기존 애니메이션
`WGA_ModuleSocket_Open`, `WGA_ModuleSocket_Close`에 연결했다. 도킹 완료 후 Open,
뒤로가기 시 Close를 재생하며 Close 완료 후에만 목록을 Collapsed로 바꾼다.
속도·모양·대상은 해당 BP의 Animations에서 편집한다. 현재 두 애니메이션은 약 0.35초다.
`SocketListOpenRequested`는 중복 재생을 막는 내부 상태이며 디자인 조정값이 아니다.

선택 인디케이터의 높이는 호스트 Designer의 `SocketSelectionIndicator / Height Override`다.
현재 모듈 칸 `WBP_InventoryModuleSocketEntry / MainSocketSize`와 동일한 64로 맞췄다.
행 높이 76과 모듈 높이 64의 중앙 차이인 Y=6 보정 및 이동 보간은 유지한다.
모듈 칸 높이를 바꿀 때는 이 두 BP의 높이와 위치 보정도 함께 맞춘다.

Module Link의 아이콘 그림은 배치된 `WBP_InventoryModuleLink`의
`Module Link / Appearance / Icon / Icon Scale`에서 X·Y를 따로 조절한다.
기본 (1,1), (1.2,0.8)은 가로 120%·세로 80%다. 도킹 확대와 곱해진다.
코너스캔과 버튼 영역은 유지한다. BP PreConstruct에서 적용하므로 Designer에서도 반영된다.

추가 모듈칸 데이터는 생성 가능한 `TerInventoryAdditionalModuleSlotItem`을 사용한다.
BP의 `AdditionalSlots` 배열과 기존 Entry Widget Class 연결은 그대로 사용한다.
이 항목은 빈칸 식별용이며 실제 장착 아이템을 뜻하지 않는다.

하단 엘리/무기/스겟 및 좌우 탐색으로 이미 열린 모듈을 전환할 때는 현재 위치에서
퇴장 블링크와 목록 Close를 함께 실행한다. 둘 다 완료되면 새 모듈 등장 블링크와 Open을
실행한다. 처음 진입과 리드라인 아이콘 클릭은 기존 이동·확대 연출을 유지한다.
`Inventory / Module Switch / Animation`의 `Module Switch Blink Duration`(기본 0.3초),
`Module Switch Blink Count`(기본 3)로 조절한다. 블링크 생성은 C++, 기존 목록 애니메이션
실행과 Close 완료 연결은 호스트 BP가 담당한다. Close 완료는 `Complete Module Phase Switch`로 알린다.
목록의 표시/숨김 대상은 부모 `ModuleSocketListBounds`다. 자식만 표시하면 부모 Collapsed로 보이지 않는다.

카메라는 `DA_UISequenceCamera`의 Overview/Elly/Weapon/Suget 네 프로필을 사용한다.
최초 Overview는 전체 배치와 전신, Elly는 몸체를 더 크게, Weapon은 무기 방향,
Suget은 동행 개체를 확대하는 구도다. HUDTest 기준으로 저작했다.

`UI/InventorySequence` 아래 새 `SC_UI_Inventory_` 접두사의 시퀀스 7개를 사용한다.
- `Enter`: 인벤토리 최초 전체 구도 진입(1.2초).
- `EnterElly`, `EnterWeapon`, `EnterSuget`: 전체 구도에서 각 대상 진입(0.8/1.0/0.9초).
- `EllyToWeapon`, `EllyToSuget`, `SugetToWeapon`: 대상 간 이동(1.0/0.9/0.9초).

DA Transitions에는 모든 왕복 12개를 연결했다. 반대 방향은 같은 에셋에
`Play Reverse`를 켠다. 대상에서 전체 구도로 복귀할 때도 해당 Enter를 역재생한다.
기존 숫자 이름의 시퀀스는 수정하지 않고 남겨뒀다.
구도·렌즈·이동 경로는 새 시퀀스의 CineCameraActor Transform과 CameraComponent의
Current Focal Length 트랙에서 편집한다. 각 전환의 공통 끝 구도를 함께 맞춰야 한다.

`WBP_InventoryPlayerWidget / Inventory / Camera`의 네 Camera Profile에서 모듈별 태그를
변경한다. 화면 기본값은 `WBP_InventoryScreen / Inventory / Camera /
Inventory Camera Profile`의 `Ter.Camera.Profile.UI.Inventory.Overview`다.
선택 없음은 Overview, Character는 Elly에 대응한다. 하단 탐색은 목록 Close 완료 후
선택이 확정될 때 기존 화면의 SetInventoryCameraProfile을 호출한다.
메뉴를 닫으면 기존 화면이 카메라 요청을 해제한다. UI 레이아웃 변경은 없다.

## 커브 편집과 코드 정리

새 카메라 시퀀스는 매 프레임 키 대신 Cubic 커브를 사용한다. 짧은 접근은 채널당 시작/끝 2키,
큰 회전 이동은 경로 조절용 중간 3키를 더한 최대 5키다. 고정 Roll/Scale/렌즈는 기본값으로 둔다.
Curve Editor에서 시작/끝의 평평한 접선으로 가감속을, 중간 Smart Auto 접선으로 경로를 편집한다.
왕복은 같은 시퀀스를 쓰므로 정방향 수정이 역방향에도 반영된다.

인벤토리 코드 정리는 BP의 함수명/속성명/위젯 계층을 유지한다. 도킹 이동과 모듈 전환의 갱신을
분리했으며, 블링크 밝기가 그대로인 프레임에는 BP 갱신 이벤트를 보내지 않는다.
정보창은 각 행의 복호화와 완료 블링크가 모두 끝난 뒤 해당 행의 갱신만 중단한다.
아이템 수량/정보는 기존 Entry ViewModel이 전달하며 목록 구성이나 순서가 바뀔 때만 목록 변경을
알린다. 강제로 데이터를 다시 읽어야 할 때는 기존 Refresh 함수를 사용한다.

사용자가 수정한 시퀀스의 위치/키 시각은 유지하며 접선만 정리했다(현재 채널당 최대 4키).
최초 Enter는 자동 저장본의 X 위치 키가 비어 있어, 다른 세 Enter의 공통 시작 구도를 도착점으로
맞췄다. 사용자 구도와 초안 좌표를 혼용하지 않는다.

## 소켓 생성/닫기 기준점

`WBP_InventoryModuleSocketEntry` Designer의 `MainSocketEmpty_1 > Render Transform > Pivot`은
(0, 0.5)다. 왼쪽 중앙을 기준으로 WGA_Open은 X 스케일 0→1, WGA_Close는 1→0으로 재생한다.
두 애니메이션의 Translation.X는 0으로 고정하고 위치 보정 키를 제거했다.
추가 소켓 AdditionalSlotsList의 블링크 키와 기존 행별 시간차는 유지한다.
피벗은 Designer에서 한 번만 설정하며 C++이나 애니메이션마다 덮어쓰지 않는다.

부모 `WBP_InventoryPlayerWidget.SocketListOverlay`도 Pivot (0, 0.5), Open/Close의
Translation.X=0으로 맞춘다. 부모에 이동이나 중앙 피벗 확대가 남으면 자식만 고쳐도 왼쪽이 움직인다.
전신샷 복귀는 소켓 Close 완료 → 아이콘 원위치 보간 → 기존 리드라인/코너스캔 재생성 순서다.
BP의 기존 Close 완료 경로에서 `CompleteModulePhaseSwitch`를 호출하면 복귀 이동을 이어간다.

후속 코드 정리는 복귀 시작과 Close 완료 대기를 내부 함수로 분리한 것이다.
BP에서 사용하는 함수명·속성·애니메이션 연결은 그대로 유지한다.
