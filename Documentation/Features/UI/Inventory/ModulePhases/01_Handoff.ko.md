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
- `Module Link / Appearance / Corner Scan`: 대기, 코너 간 지연, 각 코너 생성 시간,
  길이, 두께, 아이콘 외곽 여백. 순서는 좌상→우상→우하→좌하다.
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

기존 `MI_SchoolGirlIcon`, `MI_KatanaIcon`, `MI_SugetBotIcon`을 사용한다. 해칭은 각 Image의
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
| Module Link / Appearance / Corner Scan | Corner Growth Curve | 각 코너의 시간 0~1 → 길이 0~1 |
| Module Link / Appearance / Icon Reveal | Icon Delay | 리드라인 완료 후 아이콘 대기(초) |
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
코너의 시계방향 간격은 커브와 별도로 Corner Stagger로 조절한다.

전체 대기 → 리드라인 → 아이콘 블링크와 코너 생성 순이다. 아이콘과 코너의 지연은 독립적이다.
대기 중 대상 옆 아이콘은 숨기며, 나타나기 전의 아이콘 클릭은 무시한다.
우하단 탐색 아이콘은 계속 사용할 수 있다. 블링크는 생성 불투명도만 바꾸고 선택 해칭과 독립이다.
각 연출은 완료 시 길이/불투명도 1로 정착한다. Replay Reveal로 전체 대기부터 재시작할 수 있다.

## 2026-10-22 — 소켓 목록과 공용 선택 인디케이터

아이콘 선택 → 블링크 → `ModuleSocketOverlay` 원점으로 이동/1.2배 확대 → 소켓 목록 표시.
선택한 링크 외의 링크와 모든 리드라인/코너는 숨긴다. Back은 현재 이동량에서 원래 위치와
배율로 복귀하고, 완료 후 링크 생성 연출을 다시 실행한다. 복귀 중 Back 연타는 메뉴를 닫지 않는다.

`WBP_InventoryPlayerWidget` Class Defaults:

- `Inventory / Module Dock / Animation`: Blink Duration/Count, Move Duration, Return Duration, Move Curve.
- `Inventory / Module Dock / Appearance`: Docked Icon Scale, 기본 1.2.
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
