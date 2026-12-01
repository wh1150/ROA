# 락온 대상 정보 HUD — 요구사항 및 인수인계

현재 요구사항의 기준 문서다. 구현 상태는 [개발 진행도](03_Development_Progress.ko.md),
코드 계약은 [AI 개발 명세](02_AI_Implementation_Spec.ko.md)를 참조한다.

## 목적과 소유권

플레이어가 선택한 몬스터와 장갑 부위의 이름·체력·표식을 화면 HUD로 표시한다.
주요 개발 대상은 HUD이며, 대상 탐색과 카메라 제어는 별도의 러프 락온 책임이다.

| 대상 | 책임 |
|---|---|
| 플레이어 | 대상 선택·해제 요청, HUD 생성·소유, 표시 토글 |
| 몬스터의 TerTargetInfoComponent 하나 | 전체/장갑 이름·러프 체력·추적 메시·본/소켓 바운드와 캐시 관리 |
| TerTargetInfoWidget / WBP | 정보 구독, 화면 투영, 배치, 표시 |
| 게임 체력 시스템 담당자 | 실제 GAS HP 연결. 현재 HUD는 임시 SetHealth 데이터를 읽음 |

## 현재 배치 규칙

1. 전체 이름·체력은 몬스터 렌더 바운드 우상단 → 좌상단 → 일반 표시 영역의 다른 안전한 위치
   → 화면 비표시 영역 중앙 상단 순서다. 두 모서리 실패만으로 중앙 HUD에 올리지 않는다.
   전체 TargetInfo를 장갑보다 먼저 배치하여 장갑이 전체 정보의 자리를 선점하지 않게 한다.
   마지막 후보는 지속 표시용 HUD다. 안전 영역/회피 제약 때문에 숨기지 않고 중앙 상단에 유지한다.
   중앙 전환과 복귀는 보간하며 이 상태에서는 리드라인을 숨긴다.
2. 수평 위치는 정적으로 유지한다. 최대 수평 거리보다 벌어진 **초과분만** 보간 보정한다.
   최대 거리 200px에서 실제 간격이 230px이면 필요한 보정은 30px이다.
3. 같은 방향의 수평 위치를 유지하되 우상단 공간이 복구되면 우상단 우선순위를 다시 적용한다.
4. 높이(Z에 대응하는 화면 세로 위치)는 독립적으로 몬스터 바운드 상단을 따라간다.
   위쪽 공간이 부족하면 밀려나고, 공간이 돌아오면 수평 위치를 최대한 유지하며 올라간다.
5. 정보 패널은 아래 4영역 규칙으로 몬스터와 로컬 플레이어의 보이는 메시 바운드를 회피한다.
   BP로 등록한 Actor·Widget 회피 영역은 기존 즉시 회피를 유지한다. 접촉만으로 숨기지 않는다.
6. 모든 표시 중 위치 변경은 보간한다. 막힌 직선 경로는 안전한 모서리 경유점을 탐색한다.
   경유점이 없으면 현재 위치를 유지한다. 움직이는 회피 대상이 패널에 닿아도 순간 이동하지 않고
   안전한 후보까지 보간해 벗어난다. 이 탈출 동안은 일시적인 겹침이 생길 수 있다.
7. 화면 높이 중앙 50%는 고정 배치 위치가 아닌 안전 영역이다. 위·아래 제외 비율은 BP에서 조절한다.
8. 대상 교체는 즉시 새 배치로 초기화한다. 해제하면 표식과 정보도 지운다.

HUD가 켜져 있고 락온 대상이 유효하면 전체 이름·체력은 바운드 무효·화면 이탈·공간 부족에도 숨기지 않는다.
중앙 상단 대체 표시는 일반 안전 영역 및 회피 제약을 예외 처리한다. 장갑은 기존 표시 제한을 유지한다.
최초 일반 배치는 리드라인 이후의 패널 시작 연출을 따른다. 중앙 상단 대체 HUD는 기다리지 않고 표시한다.
Tab 끄기/락온 해제/대상 소멸 시에는 숨긴다.
중앙 상단 대체 정보는 구현했고 좌우 화살표와 정밀 이탈 판정은 후속 P4다.

## 회피 영역 4단계

| 영역 | 기본값 | 동작 |
|---|---|---|
| 즉시 회피 | 바운드 중심 기준 가로·세로 각각 80% | 패널과 겹치면 대기 없이 안전한 후보로 보간 이동 |
| 지연 회피 | 즉시 영역 바깥 ~ 가로·세로 각각 100% + 개체별 Gap | 연속 1초 접촉 후 이동. 대기 중 패널 위치 유지 |
| 표시 가능 | 두 개체의 바깥 영역 밖, 화면 안전 영역 안 | 최초 배치·이동 목적지는 이 영역에서 선택 |
| 표시 불가 | 화면 상단 25%, 하단 25% | 일반 목적지에서 제외. 경유 이동은 기존 화면 전체 범위 허용 |

80%는 면적 비율이 아니라 중심을 유지한 가로·세로 길이 비율이다.
몬스터·플레이어별 연속 접촉 시간을 따로 기록하며 영역을 벗어나면 해당 시간을 초기화한다.
한 번 회피를 시작하면 바깥 영역까지 벗어날 때까지 대기 없이 이동을 이어간다.
움직이는 개체가 패널을 덮쳤을 때도 보간하므로 탈출 중 일시적인 겹침은 허용한다.
마커·리드라인에는 패널 회피 규칙을 적용하지 않는다.
상하 경계는 기존 배치 로직을 유지하며, 경유 이동은 화면 전체 범위에서 허용한다.
공간 부족 시 전체 TargetInfo의 기존 중앙 상단 대체 HUD만 금지 영역/회피의 예외로 유지한다.

WBP 클래스 기본값의 `Target Info > Widget > Avoidance`에서
`Immediate Avoidance Ratio`(0.8), `Delayed Avoidance Ratio`(1.0), `Avoidance Delay`(1초)를 조절한다.
외곽 비율은 원래 바운드를 포함하도록 최소 1.0이다. 개체별 Gap과 Widget Gap은 별도 설정이다.
상하 제외 비율은 `Widget > Screen`의 `Top/Bottom Excluded Ratio`로 조절한다.

## 바운드와 장갑 계약

몬스터는 명시적으로 지정한 가시 메시 바운드를 합친다. 무기·캡슐·이펙트는 자동 포함하지 않는다.
플레이어는 로컬 Owning Player의 Pawn에 속한 가시 메시를 사용한다.
숨겨진 Pawn, OwnerNoSee/HiddenInGame 메시와 캡슐은 플레이어 회피 영역에서 제외한다.

장갑 설정은 전체 TerTargetInfoComponent의 Armor List에 직접 입력한다. 별도 장갑 컴포넌트 선택은 필요 없다.
몬스터 BP에서 전체 TerTargetInfoComponent를 선택하고 Armor Socket Mesh에 Robot 메시를 지정한다.
Armor List 각 항목에 Display Name, Shields(Armor Type/Shield Value), Start Socket, End Socket, Minimum Bounds Size를 입력한다.
선택기가 없는 BP 기본값 화면에서는 참조의 Component Property에 컴포넌트 이름을 입력한다.
실행 중에도 TargetInfoComponent 하나가 각 항목의 정보와 바운드 캐시를 관리한다. 본/소켓 이름은 반드시 유효한 값으로 지정한다.
메시가 같고 본/소켓이 다르면 해당 범위를 사용한다. 두 이름이 같으면 기존 부착 메시/최소 바운드 규칙이다.
런타임 목록 변경은 Set Armor List에 장갑 데이터 구조체 배열을 전달한다. 컴포넌트 참조 주입은 없다.
HUD는 같은 TargetInfoComponent와 Armor List 인덱스로 장갑 정보를 표시한다.
공통 Armor Socket Mesh와 각 항목의 Start Socket / End Socket을 지정한다. 소켓 이름 대신 본 이름도 사용할 수 있다.
서로 다른 소켓은 두 본 사이의 연결 경로(공통 조상 포함)에 영향을 받는 LOD0 버텍스와
그 경로에 부착된 가시 메시를 합산한다. 경로에서 갈라진 다른 자식 본은 자동 포함하지 않는다.
시작·종료 소켓이 같으면 해당 소켓에 부착된 메시의 렌더 바운드를 합산한다.
부착된 가시 메시가 없으면 Minimum Bounds Size로 소켓 기준 로컬 박스를 만든다. 값은 전체 크기(cm)다.
최소 박스는 소켓 회전과 스케일을 반영한다. 없는 소켓은 Actor 원점으로 대체하지 않고 표시를 생략한다.

실제 버텍스 범위는 CPU 스키닝 위치를 사용한다. 해당 Skeletal Mesh LOD0에 Allow CPU Access가 필요하다.
Morph Target·Cloth·WPO·GPU Deformer에 의한 최종 변형은 이 계산에 포함하지 않는다.
Bounds Error로 설정/CPU 데이터 오류를 확인한다. 사용자 메시 에셋의 CPU 설정은 자동 변경하지 않는다.

장갑의 실제 메시 월드 바운드 데이터는 유지하고 화면 마커는 전체 TargetInfo 바운드 안으로 제한한다.
브러시 패딩까지 포함해 제한하며, 교집합이 없거나 공간이 너무 작으면 장갑 표시를 생략한다.
정보 패널은 몬스터 전체 화면 바운드 중앙을 기준으로
왼쪽 장갑은 왼쪽, 오른쪽 장갑은 오른쪽에 우선 배치한다.
상단 장갑은 부품 바운드보다 위, 하단 장갑은 부품 바운드보다 아래에 패널 전체를 우선 배치한다.
상단/하단은 화면에 투영된 부품 바운드 중심과 전체 바운드 중심으로 판정한다.
리드라인 좌표만 뒤집는 대신 패널 위치를 변경해 위/아래 꺾임을 만든다.
공간이 부족하면 같은 쪽의 다른 높이, 반대쪽 순서로 탐색하고 양쪽 모두 불가능할 때만 패널을 숨긴다.
몬스터·플레이어·추가 회피 대상·상위 정보 패널을 가리지 않는 후보만 선택한다.
장갑 패널은 화면 안전 영역 안에 배치하고 전체 이름·체력 패널보다 아래에 둔다.
기존 몬스터 화면 높이 안쪽 제한은 부품 위/아래 배치를 위해 폐기했다. 공간이 없으면 패널을 숨긴다.
전체 적 정보가 우선이고, 장갑은 높은 부위 우선·높이가 정확히 같으면 화면 왼쪽 우선으로 배치한다.
몬스터·플레이어·등록한 회피 영역과 먼저 배치한 정보 패널을 피한다.

## 표식 연출과 후속 이탈 규칙

- 공통 표식: 대기 → 점 → 원 → 둥근 네모 → 네모 → 리드라인·정보 → N초 유지 → 점으로 축소.
  축소 후에도 정보·리드라인은 유지한다. 장갑의 축소 시작·진행률은 전체 TargetInfo 마커에 동기화한다.
- 전체 적 네모 완성 후 장갑 순서를 한 번 섞어 간격을 두고 시작한다. 배치 우선순위와는 별개다.
- 리드라인은 선택한 연결 가장자리의 가까운 모서리로 대각선 → 가로선 순서로 연결한다. 가로선은 위젯의 반대편 끝까지 이어진다. 좌우·상하 연결 변경은 보간한다. 가로선이 뒤로 접히면 대각선 각도를 높인다.
- WBP Class Defaults에서 `Target > Layout > Target Widget Line Placement`와 `Armor > Layout > Armor Widget Line Placement`를 독립적으로 설정한다. `Widget Above Line`은 위젯 하단에 연결, `Widget Below Line`은 위젯 상단에 연결한다. 기본은 Below Line이며 몬스터 회피와 패널 배치 우선순위는 기존 규칙을 따른다.
- BP `Widget > Animation > Leader > Leader Connection Interp Speed`로 연결점 보간 속도를 설정한다(기본 12). TargetInfo 설정이 Armor에도 적용된다.
  시작점은 현재 표식 경계를 따라가고, 점으로 축소되면 중심으로 이동한다.
  현재 패널이 있는 쪽의 가로 방향을 기준으로 대각선이 90도를 초과할 때만 두 번 블링크 후 숨긴다.
  90도까지는 표시하며, 허용 각도로 돌아오면 블링크 후 재표시한다. 패널이 좌측으로 이동하면 좌측 기준으로 대칭 판정한다.
- 상하 이탈: 표식·장갑 정보·리드라인 숨김, 전체 적 이름·체력은 화면 중앙 상단.
- 좌우 이탈: 해당 방향 화살표와 배치 가능한 정보·리드라인 유지. 동시 이탈은 상하 우선.
- 복귀 시 기존 연출 상태를 이어간다. 장갑 파괴 표시 후 해당 항목을 제거한다.

## 사용법

1. 몬스터 Actor/BP에 `TerTargetInfoComponent`를 추가하고 이름·Health·Max Health를 설정한다.
2. `Tracked Meshes`에 같은 Actor의 표시용 메시를 명시한다. 비어 있으면 표식을 만들 바운드가 없다.
   StaticMeshActor는 보통 `StaticMeshComponent`, 캐릭터는 보통 `Mesh`지만 실제 이름을 확인한다.
3. 게임 모드의 PlayerController를 `TerPlayerController` 또는 그 BP 자식으로 지정한다.
   컨트롤러 BP의 `Ter > UI > LockOn > Lock On HUD Class`에 `WBP_TargetInfoHUD`를 지정한다.
   C++이 지정된 클래스만 생성하고 Add to Player Screen한다. 미지정이면 생성하지 않는다.
4. 플레이어의 `TerLockOnComponent`가 선택한 대상의 TargetInfoComponent로 HUD를 자동 연결한다.
   락온 시 전체/장갑 HUD를 표시하고, 대상 전환·해제·Pawn 교체도 자동 반영한다.
5. 데이터 변경은 컴포넌트의 `Set Health`, `Set Display Name`을 사용한다.
   이름·체력·체력바는 C++이 갱신하므로 별도 BP 이벤트가 필요하지 않다.
6. 컨트롤러 InputConfig의 NativeInputActions에서 Ter.Player.Input.LockOn에 지정된 액션을 사용한다.
   플레이어 락온은 휠클릭이며 HUD도 이 락온 상태를 따른다. Tab으로 별도 토글하지 않는다.
   컨트롤러가 만든 HUD는 자체 Toggle Input Action을 끄고 실제 락온 상태로 표시를 제어한다.
   독립적으로 직접 생성한 HUD의 기존 Tab 토글 설정은 유지된다.
7. 추후 Experience의 `TerUIExtensionData`에 `Ter.UI.Extension.HUD.Full`로 등록할 수 있다.
   직접 생성과 Extension 등록을 동시에 하지 않는다. 기존 Experience 등록은 자동 수정하지 않았다.

### BP 설정과 Designer

| 설정 | 기본값 | 의미 |
|---|---|---|
| Monster Bounds Gap | 24px | 몬스터 및 등록 Actor 바운드와의 화면 간격. 기존 InfoGap 값 유지 |
| Player Bounds Gap | 4px | 로컬 플레이어의 가시 메시 바운드와의 화면 간격 |
| Widget Gap | 8px | 등록 Widget 및 먼저 배치한 정보 패널과의 화면 간격 |
| Maximum Follow Distance | 200px | 수평 간격 최대값. 초과분만 이동 |
| Movement Interpolation Speed | 10 | 패널 보간 속도. 런타임 최소 0.1, 0도 즉시 이동하지 않음 |
| Top / Bottom Excluded Ratio | 각각 0.25 | 화면 위·아래 안전 여백 |
| Shared Line Thickness | 2px | 마커·리드라인 공통 두께. 최소 0.1px, 얇은 선은 0.5px부터 조절 |
| Marker Stage Duration | 0.15초 | 점·원·둥근 네모·네모 단계별 시간 |
| Marker Hold Duration | 2초 | 네모 완성부터 축소 시작까지 |
| Marker Shrink Duration | 0.25초 | 네모→둥근 네모→원→점 전체 시간 |
| Target Leader Material | M_TargetInfoLeader | 대각선/가로선 전용 UI 머티리얼 |
| Leader Blink Duration | 0.3초 | 표시/숨김 전환의 두 번 블링크 시간. 0은 즉시 전환 |
| Leader Connection Interp Speed | 12 | 좌우·상하 연결점 보간 속도 |
| Toggle Blink Timing Variation | 0.06초 | Tab 토글 시 Armor별 최대 무작위 지연 |
| Target / Armor Widget Line Placement | Widget Below Line | 전체/장갑의 선 기준 위·아래 설정. 각각 독립 |
| Info Edge Line Duration | 0.08초 | 최초 패널의 연결 가장자리 선 그리기 |
| Info Box Expand Duration | 0.08초 | 연결 가장자리에서 패널 안쪽으로 확장 |
| Info Content Blink Duration | 0.13초 | 최초 이름·체력 내용의 블링크 표시 |
| Marker Transition Curve | 미지정(선형) | 시작 연출 각 단계의 진행률 커브 |
| Marker Shrink Curve | 미지정(선형) | 역순 축소 전체의 진행률 커브 |
| Target Marker Material | M_TargetInfoMarker | UI 도메인의 표식 머티리얼 |
| Armor Marker / Leader Material | 미지정 | 전용 머티리얼. 미지정한 항목만 Target 머티리얼 공유 |
| HUD Enabled | false | 처음에는 숨김. 첫 Tab으로 표시 |

전체 화면 Canvas 또는 Overlay의 직접 자식 `InfoPanel`은 정보 컨테이너다. Border는 필수가 아니다. `InfoPanel`이 없으면 기존 `InfoContent` 컨테이너를 자동 사용한다. 내부 디자인은 WBP에서 편집한다. Overlay에서는 패널 슬롯을 좌상단·패딩 0으로 설정하고 RenderTranslation으로 이동하므로 여백은 컨테이너 내부에서 설정한다.
`TargetName`(TextBlock), `TargetHealth`(ProgressBar), `TargetHealthText`(TextBlock) 이름을 유지한다.
모두 선택적 바인딩이다. 이름·타입을 바꾸면 해당 자동 갱신이 끊어진다.
`On Target Info Changed`는 추가 BP 표현이 필요할 때만 사용한다.

## 개발 단계

| 단계 | 범위 |
|---|---|
| P0 | 정보 공급 컴포넌트, HUD 연결, 3종 문서 |
| P1 | 전체 적 바운드·정적 표식·이름/체력·Tab·현재 배치 규칙 |
| P2 | 표식 머티리얼 변형·리드라인·시간 제어 |
| P3 | 장갑 본 계층 추적·순차 연출·정보 배치 충돌 처리 |
| P4 | 상하 대체 정보·좌우 화살표·복귀·근평면 처리 |
| P5 | 파괴·삭제·교체·해제·러프 락온 연결 |

P3는 장갑 정보와 소켓 범위에 공통 표식/리드라인을 적용한다. 화살표는 후속 단계다. 실행 검증 상태는 진행도 문서에서 확인한다.

## P2 사용법

기존 WBP_TargetInfoHUD에 Marker Material을 연결해 두었다. 에디터를 새 DLL로 다시 실행하고
기존 Set Lock On Target을 호출하면 점 → 원 → 둥근 네모 → 네모가 자동 재생된다.
네모 완성 시 이름·체력·리드라인이 표시된다. 2초 뒤 표식만 점으로 축소된다.
WBP Class Defaults의 Marker Stage/Hold/Shrink Duration으로 시간을 조절한다. 0은 해당 단계를 건너뛴다.
시작 연출은 HUD 인스턴스당 최초 표시 1회만 재생한다. 대상 교체·재설정과 체력 갱신으로 반복하지 않는다.
첫 Tab 표시에서는 시작 연출을 재생한다. 이후 Tab 재표시는 즉시 점 상태로 전환하고 리드라인만 블링크하며 나타난다.
Tab 전환 시 TargetInfo는 먼저 시작하고, 각 Armor는 0~`Toggle Blink Timing Variation`초의 무작위 시간차를 적용한다(기본 0.06초). 재표시의 시작 연출은 반복하지 않는다. 끌 때는 현재 표시 상태에서 블링크하며 사라진다. `Widget > Animation > Leader`에서 시간차를 조절하며 0이면 시간차가 없다.
시작 연출 도중 꺼도 다음 표시에서는 점으로 전환한다. 리드라인은 현재 패널 쪽의 가로 방향에 대한 각도가 90도를 초과할 때만 숨긴다.
WBP가 Target Info Enabled=true를 별도로 저장했다면 false로 설정한다. true이면 초기 자동 표시가 최초 연출을 사용한다.
현재 화면 이탈 중에는 시간만 계속 흐른다. P4에서 이탈 표시를 추가한다.
새 WBP를 만들면 Marker Material에 `/Game/Ter/UI/TargetInfo/M_TargetInfoMarker`를 지정한다.
Designer에 별도 Image를 추가할 필요는 없다. 표식과 리드라인은 C++ Slate Paint가 그린다.

## 추가 회피 목록 사용법

HUD 참조에서 `Register Avoidance Actor(Actor)` 또는 `Register Avoidance Widget(Widget)`을 호출한다.
Actor는 같은 월드의 가시 MeshComponent 바운드를 합산한다. 숨김·OwnerNoSee·HiddenInGame 메시와 캡슐은 제외한다.
WBP는 Create Widget으로 만든 인스턴스 또는 내부 패널 참조를 전달한다.
전체 화면 Canvas를 등록하면 화면 전체가 회피 영역이 될 수 있으므로, 실제로 차지하는 Border/Panel을 권장한다.
표시 크기가 없거나 숨겨졌거나 화면에서 제거된 위젯은 검사에서 제외한다. 부모 메뉴가 숨겨져도 제외한다.
등록한 대상이 이동하거나 다시 표시되면 매 프레임 영역이 갱신된다. 위젯은 같은 Slate 창 안에서만 검사한다.

해제는 `Unregister Avoidance Actor`, `Unregister Avoidance Widget`, 전체 추가 목록 초기화는
`Clear Avoidance Targets`다. 몬스터·플레이어 기본 회피는 유지된다.
중복 등록은 무시하며, 약한 참조이므로 Actor/Widget의 수명을 연장하지 않는다. 삭제된 항목은 자동 정리된다.
대상 몬스터 교체와 Tab 토글 후에도 추가 목록은 유지된다. HUD 인스턴스를 새로 만들면 다시 등록한다.
HUD 자신·InfoPanel·InfoPanel 자식은 자기 회피를 방지하기 위해 등록하지 않는다.
정보 패널 배치에만 적용하며 표식/리드라인 경로는 회피하지 않는다. 회피 공간이 없으면 Armor 정보는 숨기고, 전체 TargetInfo는 중앙 상단으로 전환한다.

### 마커 커브 설정

WBP Class Defaults에서 Marker Transition Curve / Marker Shrink Curve에 CurveFloat 에셋을 지정한다.
커브 X는 정규화 시간 0~1, Y는 변형 진행률 0~1이다. 첫 키 (0,0), 마지막 키 (1,1)을 권장한다.
미지정은 선형이며 Y값은 0~1로 제한한다. 커브의 완만한 구간은 느리게, 가파른 구간은 빠르게 변형된다.
전체 재생 시간은 Stage/Hold/Shrink Duration으로 설정한다. Hold 시간은 커브가 아닌 유지 시간 설정을 따른다.
Shrink 커브의 진행률 0~1/3은 네모→둥근 네모, 1/3~2/3은 둥근 네모→원,
2/3~1은 원→점이다. 진행률을 역행시키는 커브는 변형도 역행하므로 순서 유지에는 증가 커브를 사용한다.

### 리드라인 머티리얼

리드라인은 `/Game/Ter/UI/TargetInfo/M_TargetInfoLeader` UI/Translucent 머티리얼로 그린다.
WBP Class Defaults의 Target Leader Material로 교체할 수 있다. 기본값은 C++에서 지정해 기존 WBP도 상속한다.
별도 Image를 추가하지 않는다. C++은 연결점 좌표를 계산하고 전용 MID/Slate Brush로 머티리얼을 표시한다.
색상은 Target/Armor의 각 마커·리드라인 머티리얼에서 설정한다. 두께는 Marker Thickness를 공유한다. 블링크는 표시 알파를 제어한다.
머티리얼을 수정해 리드라인 스타일을 바꿀 수 있다. 교체 머티리얼은 AI 명세의 파라미터 이름을 유지한다.

## P3 설정

몬스터에는 TargetInfoComponent 하나만 둔다. Armor 컴포넌트 클래스·자동 생성·참조 주입은 제거했다.
이 컴포넌트의 Armor List 데이터와 인덱스별 바운드 캐시가 장갑 정보의 유일한 원천이다.

1. 기존 몬스터 TerTargetInfoComponent와 Tracked Meshes는 유지한다.
2. 전체 TargetInfoComponent의 Armor List에 장갑 항목을 추가하고 Display Name과 Shields의 타입별 Shield Value(int)를 설정한다.
3. Armor Socket Mesh에 Robot SkeletalMeshComponent를 지정하고 항목의 Start Socket / End Socket을 입력한다.
   미지정이면 Tracked Meshes의 첫 스켈레탈 메시를 사용한다. 장갑 컴포넌트를 직접 추가하지 않아도 된다.
4. 동일 소켓에 부착 메시가 없다면 Minimum Bounds Size를 설정한다. 서로 다른 소켓은 LOD0 CPU 데이터가 필요하다.
5. 기존 전체 적 HUD의 Set Lock On Target에는 전체 적 TerTargetInfoComponent를 계속 전달한다.
   BP Details의 Armor List에 미리 입력하면 추가 BeginPlay 연결은 필요 없다.
   런타임 목록을 바꿀 때만 Set Armor List에 FTerTargetArmorBinding 데이터 배열을 전달한다.
   빈 배열은 장갑 전체 제거다. HUD를 따로 생성하거나 Actor에서 장갑 컴포넌트를 수집하지 않는다.
6. Armor Widget Class는 별도 WBP 디자인이 필요할 때 지정한다. 비우면 현재 HUD WBP 디자인을 재사용한다.
   기존 InfoPanel/TargetName/TargetHealth/TargetHealthText 바인딩을 유지하고 자체 입력/대상 탐색 BP 로직은 넣지 않는다.
   장갑 머티리얼도 전체 TargetInfo WBP에서 지정한다. Target Marker Material / Target Leader Material과
   Armor Marker Material / Armor Leader Material에 각각 원하는 UI 머티리얼을 지정한다.
   장갑 설정을 비우면 호환성을 위해 해당 전체 적 머티리얼을 공유한다.
   런타임에는 전체 HUD의 Set Info Materials에 네 머티리얼을 전달하면 기존/이후 장갑까지 적용된다.
   외부에서는 전체 HUD만 생성하고 Set Lock On Target / Set Target Info Enabled / Clear Lock On Target으로
   전체 적과 장갑을 함께 제어한다. 장갑 위젯을 따로 생성하거나 입력을 바인딩하지 않는다.
7. Armor Reveal Interval로 장갑 시작 간격을 조절한다. 전체 적 네모 완성 후 한 번 섞은 순서로 시작한다.
8. 전체 TargetInfo의 Set Armor Shield Value에 목록 인덱스(0부터)·Armor Type·개수를 전달하면 해당 장갑 HUD가 갱신된다.
   이름 변경은 같은 TargetInfo의 Set Armor Display Name에 인덱스와 새 이름을 전달한다.
   메시·소켓·스킨 웨이트 프로필을 변경하면 Rebuild Bounds Cache로 갱신할 수 있다.

장갑 목록 추가/삭제/교체는 Set Armor List로 새 데이터 배열을 전달한다. 락온 대상을 재설정할 필요는 없다.
Legacy Armor Sources와 외부 컴포넌트 참조 주입은 제거했다. 기존 Armor List 데이터 필드명은 유지한다.
목록 교체 시 장갑 위젯을 재구성한다. 항목을 제거하면 표시도 제거한다. 파괴 표시 연출은 P5다.
첫 HUD 표시에서 장갑도 시작 연출을 재생한다. 이후 Tab 재표시는 장갑도 점 상태로 즉시 복귀한다.
장갑 시작은 시간차를 유지하지만 축소는 전체 마커와 동기화한다. 전체 네모가 축소되기 시작하면
모든 장갑도 같은 Shrink 시간·Curve 진행률로 축소하여 같은 프레임에 점이 된다.
시작 지연이 길어 아직 시작하지 않은 장갑도 이 시점에는 지연을 건너뛰고 동기화한다.

## BP 설정 카테고리

Ter | Target Info 아래 설정을 다음과 같이 구분한다. 프로퍼티/함수 이름과 저장값은 유지한다.

| 그룹 | 설정 |
|---|---|
| Target | Data(이름/체력), Bounds(전체 메시), Materials(전체 마커/리드라인), Layout(몬스터 갭), Control |
| Armor | Sources(직접 입력 장갑 목록), Bounds(Robot 메시/부위 범위), Materials, Widget, Animation |
| Widget | Input, Visibility, Avoidance(플레이어/위젯 갭), Layout(거리/보간), Screen, Style, Animation, Bindings |

공통 두께와 마커/패널 시간은 Widget 그룹에서 조절한다. 전체/장갑의 머티리얼은 각각 Target/Armor다. 모든 마커·리드라인의 색상/알파는 각 머티리얼 설정을 유지한다. Armor 머티리얼 미지정 시 Target 머티리얼을 공유한다. 패널 최초 하단 선은 실제 리드라인 MID의 색상을 사용한다. 리드라인이 없을 때만 Widget의 Fallback Panel Line Color를 사용한다.
Bindings는 WBP 이름·체력·패널 바인딩이며 State/Events는 실행 상태 및 변경 이벤트다.

## 장갑 리드라인 각도와 높이 분리

WBP 기본값 `Target Info > Armor > Layout > Armor Leader Angle Mode`로 선택한다.

- `Target Center To Armor Marker`(기본): 전체 타겟 마커 중심→장갑 점 방향을 사용하고,
  장갑 점의 화면 수평선 기준 상·하 대칭 각도로 그린다.
- `Screen Diagonal (Legacy)`: 기존 대각선→가로 연결 방식이다.

두 모드 모두 기존 장갑 배치 로직을 사용한다. 화면 가장자리와 먼 장애물 바깥 X까지 퍼지는
추가 탐색 및 기준선 연장으로 위치를 결정하던 변경은 롤백했다.
각도 변화와 위젯 이동 보간은 유지하고 가로 리드라인은 위젯 반대편 끝까지 연결한다.

전체 TargetInfo와 Armor 패널은 좌우 위치에 관계없이 서로 다른 화면 세로 구간을 사용한다.
먼저 배치한 패널의 높이 구간 전체를 뒤의 패널이 회피하고 `Widget Gap`만큼 간격을 둔다.
전체 TargetInfo 우선, 장갑 높이 내림차순/동일 높이 왼쪽 우선의 기존 배치 순서는 유지한다.
이 규칙은 가로 리드라인의 높이 중첩을 줄이며 대각선끼리의 모든 교차를 보장하여 막는 규칙은 아니다.
표시 공간이 부족한 장갑의 숨김 조건과 중앙 상단 대체 TargetInfo 예외는 유지한다.

## 코드 탐색 및 유지보수

TargetInfo 기능의 헤더와 cpp를 같은 기능 구분으로 정리했다. 함수·속성 및 Target/Armor/Widget
주석 구분을 사용하고, 내부 함수의 책임과 상태 변수의 용도를 짧게 설명한다.

| 영역 | 책임 |
|---|---|
| Component Target | 이름·체력 갱신, 추적 메시와 전체 바운드 |
| Component Armor | 목록·항목 갱신, Robot 선택, 본/정점 캐시, 부착 및 스키닝 바운드 |
| Widget 기본 제어 | 생명주기, 대상 구독, Tab, 머티리얼 및 추가 회피 등록 |
| Widget 프레임 갱신 | 전체 표시 흐름, 장갑 생성/정렬/높이 구간 예약 |
| Widget 바운드·배치 | 월드 투영, 플레이어/외부 회피 수집, 지연 판정, 경유점, 대체 HUD |
| Widget 연출 | 마커·패널·토글·리드라인의 각 시계와 머티리얼 갱신 |

이번 정리는 동작 변경 목적이 아니다. BP 함수 이름, 속성 이름·기본값, 기존 배치 우선순위를 유지한다.

## Armor 쉴드 HUD / MVVM

전체 TargetInfo HP/MaxHP는 유지한다. Armor List의 장갑 HP/MaxHP만 제거하고 `Shields`로 교체했다.
각 장갑 항목에는 DisplayName, Start/End Socket, 최소 바운드와 타입별 ShieldValue(int)를 작성한다.
ShieldValue는 내구도가 아닌 아이콘 개수다. 음수는 0으로 보정한다.

| 타입 | 표시 순서 | sRGB 색상 |
|---|---|---|
| SkillShield | 1 | A000F8FF |
| HardShield | 2 | AC1521FF |
| WeakShield | 3 | 38B7F8FF |

예: Skill=2 / Hard=1 / Weak=3이면 6개를 표시한다. 같은 타입의 중복 항목은 표시 시 합산한다.
`Set Armor Shield Value(ArmorIndex, ArmorType, ShieldValue)`는 해당 타입의 전체 개수를 갱신한다.
다른 타입과 전체 TargetInfo HP는 유지한다. 목록 교체는 기존 Set Armor List를 사용한다.
기존 Set Armor Health 노드는 제거되었으므로 사용 중인 BP 노드는 새 API로 교체해야 한다.
기존 저장 장갑 HP 숫자는 쉴드 개수로 자동 변환하지 않는다. 새 Shields 값을 지정한다.

전용 `/Game/Ter/UI/TargetInfo/WBP_ArmorInfoHUD`를 Armor Widget Class로 사용한다.
Component → ArmorInfoViewModel → ShieldViewModel → 전용 View의 FieldNotify 바인딩 구조다.
목록 갱신은 아이콘 배열 변경 때만 수행하고, 깨진 아이콘의 디졸브 값은 해당 이미지에 반영한다.

WBP_ArmorInfoHUD 클래스 기본값의 `Armor > Shield`에서 다음을 지정한다.

1. Intact Shield Image: 안 깨진 모양의 흰색/알파 마스크 텍스처.
2. Broken Shield Image: 깨진 모양의 흰색/알파 마스크 텍스처.
3. Shield Material: UI 도메인의 디졸브 머티리얼.
4. Shield Dissolve Duration(기본 0.25초), Shield Icon Size(32), Shield Icon Gap(4).

머티리얼 파라미터는 Texture `ShieldTexture`, Vector `ShieldColor`, Scalar `DissolveAmount`다.
0은 완전 표시, 1은 완전 소멸이며 Texture의 알파와 곱하여 배경을 투명하게 만든다.
개수가 줄면 해당 아이콘이 즉시 깨진 이미지로 바뀌고 디졸브 완료 후 목록에서 제거된다.
다시 개수가 늘면 정상 아이콘을 추가하며, 이미 깨진 아이콘의 연출은 그대로 끝난다.
머티리얼 미지정은 이미지 페이드로 동작한다. 텍스처 미지정은 아이콘을 그리지 않는다.
기본 View에는 InfoContent, ArmorName, ShieldRow가 있다. 직접 WBP를 수정할 때 이름을 유지한다.

전용 WBP는 생성·연결되어 있다. 실제 쉴드 그림을 보려면 두 텍스처를 먼저 지정한다.
현재 에셋 미지정 상태에서는 이름과 기존 마커·리드라인만 확인할 수 있다.

## 2026-10-03 — BP 쉴드 색상 설정

- WBP_ArmorInfoHUD 클래스 기본값의 Target Info → Armor → Shield → Colors에서
  WeakShieldColor / HardShieldColor / SkillShieldColor를 각각 지정한다.
- 기본 색상은 기존 38B7F8FF / AC1521FF / A000F8FF를 유지한다.
- 새 아이콘과 파괴 중인 아이콘 모두 같은 타입 색상을 사용한다.

## 2026-10-08 — 적 정보 3행과 문자 복원

- 전체 TargetInfo의 네모 오른쪽 별도 임시 위젯: 이름·HP/MaxHP → `S1 H3 W6` → 거리(m).
- 리드라인 끝의 기존 이름·HP와 장갑 정보는 유지한다. 새 3행은 리드라인에 붙이지 않는다.
- 네모가 만들어질 때 문자 복원을 시작하고, 네모 축소와 함께 사라진다.
  점으로 돌아간 상태에서는 표시하지 않는다. 글꼴 초기 크기는 9, 네모와 간격은 6이다.
- 텍스트 디자인은 `/Game/Ter/UI/Hud/TargetInfo/WBP_TargetScanInfo`의 Designer에서 편집한다.
  글꼴·색·행 간격·컨테이너 배치는 WBP가 소유한다. 런타임은 디자인 값을 덮어쓰지 않는다.
- WBP_TargetInfoHUD의 `Marker Info Widget Class`에 위 WBP를 지정한다.
  MarkerNameText / TargetShieldText / TargetDistanceText 이름은 데이터 연결을 위해 유지한다.
- S/H/W는 Skill/Hard/Weak이며 적의 Armor List 전체 남은 개수를 종류별 합산한다.
- 거리는 로컬 플레이어 Pawn 원점부터 대상 Actor 원점까지의 월드 거리이다.
- 전체 정보 텍스트와 장갑 이름은 무작위 문자에서 원문으로 복원한다.
- 각 행은 이전 행의 완료를 기다리지 않고 시작 간격마다 재생한다. 기본 복원 시간은
  0.6초, 행 시작 간격은 0.2초, 무작위 문자 교체 주기는 0.035초이다.
- 한 행 안에서도 글자별로 서로 다른 시점에 복원한다. 왼쪽부터 순서대로 복원하지 않으며,
  이미 복원한 자리는 원문을 유지하고 남은 자리만 무작위 문자로 교체한다.
- 락온 대상 변경·HUD 재활성화 시 연출을 초기화한다. HP·쉴드·거리 변경은 시계를
  초기화하지 않고 최신 원문만 반영한다. 쉴드 아이콘과 기존 바 연출은 유지한다.
- ScanInfo가 표시되는 동안 기존 이름/HP 및 장갑 정보 패널이 해당 위젯 영역을 회피한다.
  ScanInfo 자체는 네모 옆에 고정되며 숨겨지면 회피 영역도 제거된다.

## 표시 조합 — 전체 타겟 / 장갑 독립 설정

- `Target Presentation`과 `Armor Presentation`에서 세 가지 enum을 조합한다.
- Display Mode: LeaderLine은 분리 패널+리드라인, MarkerBox는 좌상단 테두리 위 부착 패널이다.
- Leader Start: Detached는 기존 위치에서 시작, AttachedThenDetach는 부착 후 분리한다.
- Marker End: ShrinkToDot은 기존 점 축소, KeepBox는 상자를 유지한다. 표시 방식과 독립적이다.
- Attached Hold Duration은 상자 완성 뒤 분리까지의 대기 시간이며 기본 0.35초다.
  분리 이동은 기존 Movement Interpolation Speed와 회피 규칙을 사용한다.
- 런타임 BP/C++ 변경은 SetTargetPresentation / SetArmorPresentation을 호출한다.
  BP의 설정 Set 노드도 해당 setter를 사용하며, 변경한 쪽의 시작 연출을 다시 재생한다.
- 기본 조합은 LeaderLine / Detached / ShrinkToDot으로 기존 표시를 유지한다.

### 후속 요구 — 직각 네모 완성 후 모서리 결합 연출

- 직각 네모 완성 직후 네 개의 바깥 ㄱ자 표시가 안쪽으로 접근하여 굵은 모서리로 붙는다.
- 상하좌우 점은 접근하는 동안만 깜빡이고, 결합이 끝나면 사라진다. 반복하지 않는다.
- Target Presentation / Armor Presentation의 Corners에서 각각 설정한다.
  Animate Corners, Duration(기본 0.3초), Start Offset(14px), Length(12px), Thickness(3px),
  Dot Blink Interval(0.1초), Dot Size(2px)를 제공한다. 색은 기존 마커 색을 따른다.
- KeepBox에서는 붙은 모서리가 유지되고, ShrinkToDot에서는 상자 축소가 시작될 때 사라진다.

### 모서리 속도 커브와 점 종료 보정

- 접근 기본 시간을 0.15초로 줄였다. Corner Movement Curve에 Curve Float 에셋을 지정하면
  X=정규화 시간(0~1), Y=이동 진행률(0~1)로 접근 속도를 조절한다.
- 기본 점 크기는 3px, 깜빡임 주기는 0.06초다. 마지막 반 주기는 항상 켜고,
  결합 후 Corner Dot Finish Duration(기본 0.04초) 동안 켜진 상태를 유지한 뒤 제거한다.
- 기존 BP에서 값을 직접 저장했다면 기존 재정의 값이 유지되므로 해당 값을 수정하거나 기본값으로 되돌린다.

### 이름·체력 패널 위치 선택

- WBP_TargetInfoHUD의 Target Info > Target > Health > Health Bar Placement에서
  Leader Line(기존 배치), Screen Top Center(화면 중앙 상단), Above Target(적 머리 위)를 선택한다.
- 이름과 체력바는 기존 InfoContent 패널 그대로 함께 이동한다. Designer 스타일은 유지한다.
- Health Bar Top Margin과 Health Bar Head Gap으로 픽셀 여백을 조절하며,
  Set Health Bar Placement로 BP/C++ 런타임 전환이 가능하다.
- 머리 위는 적 바운드의 화면 상단 중앙 기준이다. 화면 밖에서는 숨긴다.
  화면 중앙 상단은 타겟이 화면 밖이어도 유지한다. 고정 모드에서는 전체 타겟 리드라인을 숨긴다.
- 고정 모드는 Target Presentation의 상자 부착 설정보다 우선한다. 장갑 정보와 ScanInfo는 유지한다.

### 마크 박스 부착 정보의 테두리

- 마크 박스 좌상단에 부착된 정보 패널에만 사각 테두리를 표시한다.
  Screen Top Center / Above Target 이름·체력 고정 모드에는 표시하지 않는다.
- 리드라인으로 분리되면 테두리만 두 번 깜빡이며 흐려지고 제거된다. 이름·체력 내용은 유지한다.
- Target / Armor Presentation > Info Border에서 Attached Border Thickness(1px),
  Padding(4px), Fade Duration(0.2초)을 각각 수정한다. 소멸 시간 0은 즉시 제거한다.
- 기존 WBP 계층과 스타일은 유지하고, 테두리는 런타임에 그린다.

### 부착 보더 정렬 / 내부 패딩 보정

- 정보 보더의 왼쪽 선은 마크 박스 왼쪽 선, 아래쪽 선은 마크 박스 위쪽 선에 맞춘다.
- Info Border > Inner Padding은 내용과 보더 사이의 내부 여백이다. 값을 바꿔도 접점은 유지된다.
  전체/장갑의 Presentation에서 각각 조절한다. 기존 AttachedBorderPadding 저장값은 유지한다.

### Shrink to Dot 이후 정보 목적지

- Marker Box + Shrink to Dot은 상자가 표시되는 동안 좌상단에 정보를 부착한다.
- Shrink 시작 시 부착을 해제하고 Health Bar Placement의 Leader Line / Screen Top Center /
  Above Target으로 전환한다. 점 마커 중심에는 더 이상 붙지 않는다.
- KeepBox 및 일반 Leader Line 모드의 기존 배치는 유지한다. 장갑은 축소 후 기존 리드라인 배치로 돌아간다.

### 선택형 Corner Scan 마크 연출

- WBP_TargetInfoHUD의 Target Info > Marker > Animation에서 Scale / Corner Scan을 선택한다.
  Scale은 기존 확대·축소 연출이며, Corner Scan 설정은 새 방식을 선택할 때만 노출된다.
- 외부 네 모서리 점에서 ㄱ자가 생성되고, 내부 마름모 꼭짓점 점 네 개가 변 중앙까지 확장된다.
  내부는 연결된 테두리를 그리지 않는다. 먼저 도착한 내부 점은 점멸 후 페이드 아웃한다.
- 외부 ㄱ자 생성이 끝나면 아머가 같은 연출을 시작한다. Armor Interval 최소/최대 사이의
  랜덤 간격을 누적해 각 아머가 독립적으로 재생한다. 내부 점 소멸 완료 후 ScanInfo가 나타난다.
- Hold Duration 후 네 ㄱ자는 서로 다른 시간차로 시계방향 이동하며 짧아져 완전히 사라진다.
  Corner Scan에서는 기존 Marker End의 KeepBox / ShrinkToDot 대신 이 종료 방식을 사용한다.
- BP/C++의 SetMarkerAnimation에 연출 종류와 Corner Scan 설정을 전달하면 전체/아머를 다시 시작한다.
  생성/확장은 Growth Curve(0~1)로 조절하며, 나머지 단계 시간도 Corner Scan 설정에서 수정한다.

### 단계별 커브 / 중앙 연결 / 보더 토글

- Corner Scan > Curves에 Dot Opacity, Inner Expansion, Inner Blink, Inner Fade, Erase,
  Leader Converge, Scan Info Fade 커브를 추가했다. 기존 Growth Curve는 Outer Growth Curve로 표시한다.
- Curve Float의 X는 각 단계 전체 시간 0~1이다. 생성/확장/소멸/수렴 커브의 Y는 진행률이며,
  Dot Opacity와 Inner Blink의 Y는 불투명도다. 진행 커브는 시작 0, 종료 1을 보장한다.
- 사각형 소멸 중 리드라인 시작점이 렌더 바운드 중앙으로 수렴하며, 소멸 완료 후 중앙에 연결된다.
  선 조각 자체의 시계방향 소멸은 유지한다. 아머도 각자의 렌더 바운드 중앙을 따른다.
- Target/Armor Presentation > Info Border > Show Attached Border로 보더를 켜고 끈다.
  내용 표시와 좌상단 접점·내부 패딩은 유지한다.

### 타겟 / 아머 WBP 설정 독립화 (최신 계약)

- WBP_TargetInfoHUD와 WBP_ArmorInfoHUD는 각자 저장된 변수/머티리얼/표시/연출 기본값을 사용한다.
  타겟 HUD에서 아머 WBP의 기본값을 덮어쓰거나 실행 중 복사하지 않는다.
- Appearance는 각 WBP 자신의 Marker / Materials / Style / Layout / Avoidance /
  Panel Reveal / Text Reveal 설정이다. 같은 속성 이름이어도 WBP별 값은 별개다.
- Target에는 전체 표적의 Presentation / Health / Scan Info가 있고,
  Armor에는 장갑 Presentation / Layout / Shield / 시작 간격이 있다.
  HUD에는 전체 표시 토글·입력·Armor Widget Class가 있다. 무관한 카테고리는 각 클래스에서 숨긴다.
- 타겟의 외부 마커 완성 후 아머가 시작되는 순서와 전체 HUD 표시 토글은 유지한다.
  아머 시작 간격은 아머 WBP의 설정을 사용하며 소멸/커브/문자/레이아웃 시계는 독립적이다.
- 각 WBP의 Marker Material / Leader Material을 설정한다. 이전 타겟 HUD의
  Armor Marker/Leader Material 덮어쓰기는 사용하지 않는다. 기존 저장값은 호환용으로 보존한다.
- 런타임에는 해당 위젯에 SetMarkerAnimation / SetWidgetMaterials /
  SetTargetPresentation 또는 SetArmorPresentation을 직접 호출한다.

### 연출별 Details 노출 조건 보정

- Marker Animation=Scale일 때만 Scale 시간·커브 5개가 표시된다.
- Marker Animation=Corner Scan일 때만 Corner Scan 구조체가 표시된다.
- 비선택 연출은 EditConditionHides로 비활성화 대신 숨긴다. 저장된 설정값은 유지한다.

- 중첩 Presentation의 기존 모서리 강조 설정은 Scale Corners로 구분하고,
  Scale 선택 시에만 노출한다. Marker End도 Scale에서만 표시한다.
- 중첩 구조체는 외부 enum을 직접 참조할 수 없어 임시 노출 상태를 생성/로드/편집 시 갱신한다.
  저장된 모서리 값과 실제 재생 설정은 보존한다.

### Corner Scan 점의 외곽 확장

- Inner End Ratio로 내부 점의 도착 반경을 조절한다. 기본 1은 기존 테두리 위치를 유지한다.
- 시작/도착 비율은 1 초과를 허용한다. 1.2는 중심 기준 반경의 120%이며, 타겟과 아머가 각각 설정한다.
- 이동 진행률은 기존 Inner Expansion Curve를 적용한다. 블링크/페이드 타이밍은 유지한다.

### 마커 Details 그룹 정리

- Corner Scan: Visual(길이·점 크기·시작/도착 반경), Animation > Inner Square / Outer Square / Dots.
- Animation > Coordination은 아머 시작 간격·리드라인 수렴·스캔 정보 소멸 커브를 모은다.
- Scale: Animation > Shape / Hold / Shrink. Presentation의 Scale도 Visual / Animation > Corners / Dots / Shrink로 구분한다.
- 각 대상의 시간과 커브를 같은 카테고리에서 편집한다. 속성 이름·저장값·노출 조건·동작은 유지한다.

### Appearance 트리 재분류

- Appearance 바로 아래 Marker Animation과 Corner Scan을 두고, Scale 설정도 Appearance > Scale에 둔다.
- Corner Scan은 Inner Dot Appearance / Inner Dot Animation / Corner Appearance / Corner Animation으로 구분한다.
  내부 블링크도 Inner Dot Animation에 포함한다. Leader Converge Curve와 Scan Info Fade Curve는 Corner Scan 직속이다.
- Scale은 Marker Animation으로 변형/유지/축소를 묶고, 기존 Presentation > Scale의 모서리/점 설정도 Appearance와 Animation으로 구분한다.
- 기존 속성 이름, 저장값과 조건부 노출은 유지한다. Dot Size는 내부와 최초 외부 점이 함께 사용하는 값이다.

### 역할별 미사용 속성 숨김

- 타겟 전용 속성은 WholeTarget에서만, 아머 전용 속성은 Armor에서만 Details에 노출한다.
- HUD 입력/전체 표시/자식 클래스는 타겟에서만 표시한다. 스캔 정보 간격도 타겟 전용으로 분류한다.
- 중첩 Corner Scan의 Armor Interval은 아머에서만, Scan Info Fade Curve는 타겟에서만 표시한다.
- Armor Reveal Interval은 Scale 아머에서만 표시한다. Corner Scan 아머는 자체 Armor Interval을 사용한다.
- 속성이나 저장값은 삭제하지 않는다. 기존 HideCategories 외에 역할 조건과 중첩 필터를 적용한다.

### 보더 설정 누락 원인 수정

- 엔진 GetClassHideCategories는 공백으로 목록을 분리한다. Target Info 경로가 Target 토큰으로 분리되어 타겟 그룹까지 숨겼다.
- 두 위젯의 HideCategories/ShowCategories를 제거하고 역할별 EditConditionHides를 유지한다.
- 좌상단 보더 설정은 Target/Armor Presentation > Info Border의 Show Attached Border다.
- Corner Scan에서는 Erase Duration이 소멸 시간이며 Scale의 Marker Shrink Duration은 숨긴다.

### 스캔 정보 줄별 비동기 소멸

- Shrink 시작부터 세 줄이 독립적으로 깜빡이며 빠르게 소멸한다. 앞줄 완료를 기다리지 않는다.
- Target > Scan Info > Disappear에서 한 줄 시간(기본 0.12초), 시작 간격(0.035초), 깜빡임 주기(0.04초)를 조절한다.
- 시작 간격은 표시마다 줄별 시드로 60~140% 변주한다. 마커 전체 소멸보다 긴 설정은 함께 압축한다.
- Corner Scan의 Scan Info Fade Curve는 각 줄의 로컬 소멸 진행률에 적용한다. 리드라인 이름/체력은 영향받지 않는다.

### 내부 점 도착 시 리드라인 시작

- Corner Scan 리드라인은 Dot Duration + Inner Expand Duration 직후 시작한다. 확장 시간은 외부 Grow Duration의 95% 이내로 제한한다.
- 내부 점의 블링크·페이드와 리드라인을 동시에 진행한다. 부착 후 분리 모드도 내부 점 도착 시 분리를 시작한다.
- Attached Hold Duration은 Scale 전용으로 숨김 처리한다. Scale의 기존 시작/대기 시간은 유지한다.
- 스캔 정보는 내부 점 페이드 종료 후, 아머 연출은 외부 코너 성장 완료 후 시작하는 기존 기준을 유지한다.

### 2026-10-08 코드 정리 — 에디터·빌드 실행 제외

- 범위: TargetInfoWidget, ArmorInfoWidget, 마커 Details 커스터마이징과 관련 회귀 테스트.
- 헤더는 BP 속성을 카테고리별로 모으고 공개 함수, 내부 함수, 실행 상태 변수를 차례로 배치한다.
- BP 공개 속성·함수 이름, 기본값, 메타데이터는 유지한다. 블록 주석은 // --- 형식으로 통일하고 핵심 동작 설명을 갱신한다.
- 내부 점 확장/도착 및 코너 소멸 시간 계산을 공통 함수로 모아 렌더링과 시작 판정이 같은 기준을 사용한다.
- 읽히지 않는 bArmorIntroEnabled를 제거한다. 대상 해제 시 대체 배치 상태를 초기화하고, 재사용 텍스트는 원문이 같아도 행 번호와 복원 시계 소속을 갱신한다.
- 무효 아머·쉴드 참조와 플레이어가 없는 투영을 방어한다. 0 크기 뷰포트 배치를 중단하고 DPI 나눗셈의 최소값과 쉴드 간격의 하한을 적용한다.
- Details 커스터마이징은 속성 이름/카테고리를 한 번 읽고 사용하지 않는 소유자가 확인되면 검사를 종료한다.
- Corner Scan 소멸 속도: Appearance > Corner Scan > Corner Animation > Erase Duration. 중앙 수렴은 Erase Duration + Erase Stagger를 사용한다.
- Scale 축소 속도: Appearance > Scale > Marker Animation > Marker Shrink Duration. 두 모드의 설정은 조건에 따라 숨긴다.
- 검증은 소스 수준 API/메타데이터 비교, 선언·정의 및 구분자 검사, diff 공백 검사만 수행한다.
- 대상 해제와 텍스트 재사용 회귀 검증을 테스트 코드에 추가했으나 실행하지 않았다. 이번 정리 이후 컴파일·런타임 검증은 미수행이며 이전 빌드 성공 기록과 구분한다.
- 사용자 요청에 따라 에디터 실행·조작·종료와 빌드를 수행하지 않는다.

### 2026-10-08 스캔 정보 소멸 블링크 보정

- 대상은 마커 종료 시 스캔 정보가 줄별로 사라지는 경로다. Tab 숨김 동작은 이번 변경 범위에 포함하지 않는다.
- 이전의 마커 소멸 시간에 맞춘 줄별 시간 압축을 제거한다. ScanInfoDisappearElapsed로 독립 진행하고 마커가 Settled여도 예정된 줄별 점멸이 끝날 때까지 패널을 유지한다.
- 한 줄의 점멸 주기는 소멸 시간의 절반 이하로 제한한다. 최소 주기는 min(0.06초, 한 줄 시간의 절반)으로 보정하여 기본 30fps 샘플에서도 꺼짐·재점등을 구분한다.
- 첫 점멸 주기는 밝기를 유지하고 이후 Scan Info Fade Curve로 소멸한다. 전체 패널은 최대 행 지연 + 한 줄 소멸 시간 후 숨긴다.
- 기존 BP 속성 이름과 설정값은 보존하며 표시마다 줄별 랜덤 시작 간격은 유지한다. 재표시 시 독립 소멸 시계를 초기화한다.
- 30fps의 꺼짐·재점등, 짧은 마커 종료 후 점멸 유지, 패널 최종 숨김 회귀 테스트 코드를 갱신했다. 실행은 하지 않았다.
- 소스/diff 검사와 기본 시간식의 PowerShell 샘플 검증만 수행했다. 사용자 요청대로 에디터·빌드·Unreal 테스트는 실행하지 않았으며 실행 중 DLL에는 아직 반영되지 않는다.

### 2026-10-08 스캔 정보 생성 점멸

- 소멸과 동일하게 각 줄이 60~140%의 랜덤 시작 간격으로 겹쳐 나타나며 생성 중 켜짐·꺼짐을 반복한다. 생성 점멸 완료 후에는 계속 표시한다.
- Target > Scan Info > Appear에 Scan Info Row Appear Duration(0.12초), Scan Info Row Appear Interval(0.035초), Scan Info Appear Blink Interval(0.04초)을 추가한다.
- 생성·소멸은 GetScanInfoRowDelay와 GetScanInfoBlinkPeriod를 공유한다. 생성 설정과 소멸 설정값은 독립적이다.
- 스캔 정보의 문자 복원도 생성과 같은 줄별 지연을 사용한다. Text Reveal Duration은 문자 복원 시간이며 생성 점멸 시간과 별도로 조절한다. 일반 정보 행은 기존 Text Row Start Interval을 유지한다.
- 생성 중 꺼짐·재점등, 시작 지연, 완료 후 표시 유지, 실제 TextBlock 불투명도 회귀 테스트 코드를 추가했다. Unreal 테스트는 실행하지 않았다.
- 소스 구분자/선언 검사, 기본 30fps 시간식 샘플, diff 공백 검사만 수행한다. 사용자 요청대로 에디터 조작·종료와 빌드는 하지 않는다.

### 2026-10-08 락온 on/off와 타겟 교체 연출 분리

- BP 공개 함수 PlayLockOnAnimation은 기존 모드의 표시 재생 상태를 복원한다. Corner Scan은 다시 시작하고 Scale의 최초 표시/재표시 규칙은 유지한다.
- BP 공개 함수 PlayTargetChangeAnimation은 마커 생성·축소 단계를 생략하고 리드라인 블링크와 정보 텍스트를 다시 시작한다. Scale KeepBox는 정적 상자 상태를 유지한다.
- SetLockOnTarget은 유효한 타겟 A에서 B로 교체하는 경우만 타겟 변경 연출을 선택한다. 같은 타겟 재지정은 연출을 재시작하지 않는다. null을 포함한 락온 획득/해제와 표시 on/off는 기존 전체 연출 경로를 사용한다.
- PlayerController의 기존 호출은 유지한다. 부모 HUD의 타겟 변경 상태를 새 아머 위젯의 최초 지정/활성화에 반영하여 아머 박스 연출도 반복하지 않는다.
- 타겟 이름·HP·아머 이름은 Appearance > Text Reveal의 Text Appear Blink Duration / Text Appear Blink Interval로 생성 점멸을 조절한다. HP는 이름 다음 행으로 시작하며 Text Row Start Interval을 따른다.
- 스캔 정보 3줄도 타겟 교체 때 시간차·점멸·문자 복원으로 나타난다. 마지막 행의 생성/해독 완료 시간을 확보한 뒤 기존 줄별 소멸을 재생한다. 생성/소멸 설정은 Scan Info의 Appear/Disappear를 사용한다.
- ResetLeaderAnimation과 공통 생성 불투명도 계산을 분리하여 전체 재생과 타겟 교체가 같은 블링크 초기화 규칙을 사용한다.
- 일반 텍스트 꺼짐/재점등, A→B 교체, 같은 타겟 반복, 전체 연출 복귀 회귀 테스트를 소스에 추가했다. 테스트 실행은 하지 않았다.
- 선언/정의·구분자 검사와 diff 공백 검사만 수행한다. 에디터와 빌드는 실행하지 않아 컴파일 및 화면 연출은 미검증이다.


## 2026-10-09 — Corner Scan 단일 연출

현재 마커 연출은 Corner Scan만 사용한다. Scale 선택, 확대·축소 단계/커브, KeepBox/ShrinkToDot 선택, 기존 외부 모서리 접근 연출은 제거했다. BP에서는 Appearance > Corner Scan에서 내부 점·외부 코너·커브를 조절한다. 타겟과 아머는 각 WBP의 설정을 독립적으로 유지한다.


## 2026-10-09 — 고정 체력 패널 이동 보간

이름·체력 패널은 적 머리 위/화면 중앙 상단 배치에서도 현재 위치부터 보간한다. SetHealthBarPlacement는 기존 위치를 초기화하지 않는다. Appearance > Layout > Movement Interpolation Speed를 공통으로 사용하며, 머리 위 배치는 적 이동도 부드럽게 추적한다. 최초 위치가 없을 때만 즉시 초기 배치한다. 프레임 시간 0은 현재 위치를 유지한다. TerGameEditor 빌드 성공. Ter.UI.TargetInfo 자동화 테스트 3개 통과. PIE 시각 검증은 미실행.

## 2026-10-09 — 선택형 아머 합류

기존 리드라인 연출은 유지한다. WBP_ArmorInfoHUD의 Target Info > Armor > Docking > Armor End Mode에서 Stay On Leader(기본) 또는 Dock Below Health를 선택한다. 합류 모드는 정보 표시 후 Armor Leader Hold Duration 동안 대기하고, 이름과 기존 쉴드를 한 줄로 배치하여 체력 패널 아래로 이동한다. Armor Dock Move Duration / Curve로 속도와 보간을 설정한다. 커브 X는 정규화 시간 0~1, Y는 진행률 0~1이다.

WBP_TargetInfoHUD의 Target > Armor Docking에서 패널·행 간격, 추가 상승 여백, 체력 상승 시간·커브를 조절한다. 합류하는 행이 있을 때만 체력 패널을 목록 높이만큼 올린다. 락온 재표시 시 원래 Designer 배치를 복원한다. 이름·쉴드를 InfoContent VerticalBox의 직접 자식으로 배치한 기존 WBP를 지원한다.

## 2026-10-09 — 코드 정리

BP 공개 함수·속성 이름과 기존 리드라인/선택형 아머 합류 설정은 유지한다. 이름·HP·쉴드 문자열은 TargetInfoComponent의 변경 이벤트로 갱신하고, 이동에 따라 변하는 거리만 스캔 패널 표시 중 갱신한다. 런타임 데이터 변경은 기존 SetDisplayName/SetHealth/SetArmorList/SetArmorShieldValue 함수를 사용한다. 컴포넌트·ViewModel 헤더는 공개 속성, 공개 함수, 비공개 구현 순서로 정리한다.

## 2026-10-09 — 복호화 완료 점멸

모든 락온 정보 텍스트는 줄별 복호화 완료 후 한 번 꺼졌다 켜지고 선명한 상태를 유지한다. Appearance > Text Reveal > Text Complete Blink Duration으로 시간을 조절하며 기본값은 0.16초, 0이면 생략한다. 타겟과 아머 WBP의 값은 독립적이다.

2026-10-09 정정: 복호화 완료 연출은 단일 점멸 대신 기존 GetBlinkPulse의 두 번 연속 점멸을 사용한다. Text Complete Blink Duration은 두 번 점멸의 전체 길이이며, 기본 0.16초를 유지한다. 줄별 완료 시점과 원문 유지 동작은 동일하다.

## 2026-10-09 — 글자별 복원 블링크

완료 블링크는 줄 전체가 아니라 각 글자가 올바른 문자로 복원된 시점에 적용한다. 복원된 글자는 두 번 점멸 후 유지되고 나머지 글자는 계속 해독된다. Text Complete Blink Duration은 글자 하나의 전체 점멸 시간이다. 기존 TextBlock과 BP 위젯 에셋은 유지하며 폰트·색·그림자·윤곽선·정렬·여백·줄바꿈 설정을 사용한다. 생성/소멸 시의 행별 블링크는 기존대로 적용한다.

## 2026-10-10 — 상황별 복호화 시간

BP Class Defaults > Target Info > Appearance > Text Reveal에서 Lock On Text Reveal Duration(락온 시작)과 Target Change Text Reveal Duration(타겟 변경)을 각각 설정한다. 단위는 초이며 작을수록 빠르고 0이면 즉시 복원한다. 기본값은 둘 다 0.6초. 타겟·아머 위젯은 각 BP 값으로 독립 설정하며 이름·HP·아머 이름·스캔 정보 및 글자별 복원 시점에 적용한다. 생성/완료 점멸 길이와 줄 시작 간격은 기존 속성을 유지한다.

## 2026-10-10 — Ver/Hor 아머 BP와 스캔 복호화 시간

TargetInfo HUD의 HUD > Children에서 Vertical Armor Widget Class에는 WBP_ArmorInfo_Ver_HUD, Horizontal Armor Widget Class에는 WBP_ArmorInfo_Hor_HUD를 지정한다. 세로 BP의 Armor End Mode를 Dock Below Health로 설정하면 리드라인에서 Ver를 표시하다가 합류 이동 시작 시 Hor의 Designer 패널로 전환한다. Hor 미지정 시 기존 자동 가로 배치를 유지한다. 두 BP는 TerArmorInfoWidget 기반이며 Overlay 아래 InfoContent, ArmorName(TextBlock), ShieldRow(HorizontalBox)를 유지한다.

Scan Info > Text Reveal의 Scan Info Text Reveal Duration은 락온 시작, Scan Info Target Change Text Reveal Duration은 타겟 변경 시 스캔 3줄 복호화 시간이다. 기본 0.6초, 작을수록 빠르며 0이면 즉시 복원한다. 생성/소멸 블링크 시간과 줄 지연은 별도 속성이다.

## 2026-10-10 — 글자별 생성 블링크

이름·HP·아머 이름·스캔 정보는 줄 시작 이후 각 글자가 고정된 랜덤 지연으로 생성되고 점멸한다. Appearance > Text Reveal > Text Appear Glyph Delay는 최대 지연(기본 0.08초), 0이면 동시에 시작한다. 일반 텍스트 생성 길이·주기는 기존 Text Appear Blink Duration/Interval, 스캔 정보는 기존 Scan Info > Appear의 길이·주기를 사용한다. 생성 길이가 0이면 글자 생성 지연도 생략한다. 완료 블링크와 복호화 시간은 기존 설정을 유지한다.

## 2026-10-10 — HP 바 생성 블링크

Target > Health > Health Appear Blink Duration에서 HP 바 생성 시 두 번 점멸하는 전체 시간을 설정한다. 기본 0.16초, 0이면 생략. 락온 시작 및 타겟 변경의 정보 생성 시계에 맞춰 재생하며 HP 값 갱신·배치 이동은 재시작하지 않는다. TargetHealthPanel 컨테이너가 있으면 사용하며, 현재 WBP_TargetHPInfoWidget은 이름으로 자동 연결되어 테두리와 함께 점멸한다.

## 2026-10-10 — 복호화 중 불투명도

복호화 중인 개별 글자는 기존 스타일 알파의 70%, 원문으로 복원된 글자는 100%로 표시한다. 한 줄이 전부 끝날 때까지 기다리지 않고 각 글자의 복원 시점에 맞춰 선명해진다. 생성·완료 블링크와 스캔 소멸 알파는 해당 기준 알파에 곱해 유지한다. 별도 BP 속성은 추가하지 않는다.

## 2026-10-10 — 복호화 시점 가속

각 줄의 duration 50%에서 첫 글자를 복원하고 100%까지 점점 짧은 간격으로 나머지 글자를 복원한다. 위치는 줄 시드로 섞고 시점은 글자 수에 맞춰 배분하므로 무작위 시점의 우연한 몰림을 줄인다. 5글자 예시: 50%, 75%, 약 85%, 약 93%, 100%. 공백은 복원 순서에서 제외하며 한 글자는 50%에 복원한다. 기존 상황별 duration, 현재 설정된 글자별 알파와 완료 점멸 유지.

## 2026-10-10 — 복호화 시작 30%로 조정

첫 글자 복원은 duration 30%부터 시작한다. 위치를 섞는 방식과 후반 가속은 유지하며, 시점은 0.3 + 0.7 * sqrt(순위 비율)로 계산한다. 5글자는 약 30/65/79.5/90.6/100%에 복원된다. 기존 독립 duration과 사용자 수정 알파는 유지한다.
검증: TextReveal30-build.log 빌드 성공. TextReveal30-tests.log에서 TargetInfo 4개 테스트 Success 확인. 30% 시작 경계와 기존 가속·일반/스캔 독립 시계 검증. PIE 시각 검증은 미실행.

## 2026-10-10 — 타겟 이름·체력 패널의 상단 임시 고정

원래 배치의 패널 상단이 화면 위쪽 25%에 진입하면 중앙 상단으로 임시 고정한다. Health Bar Placement는 덮어쓰지 않으며, 타겟이 내려오면 리드라인/중앙 상단/타겟 상단 중 설정된 배치로 복귀한다. 임시 고정 위치를 판단 기준으로 사용하지 않아 고정 상태에 갇히지 않는다. 기존 Info Follow Speed로 진입·복귀를 보간한다. Health Bar Top Margin은 모든 전체 타겟 배치에서 노출한다. 아머의 독립 배치 설정은 유지한다.
검증: HealthAutoPin-final-build.log 빌드 성공. HealthAutoPin-final-tests.log에서 TargetInfo 4개 테스트 Success 확인. 세 기본 배치의 진입·설정 유지·복귀, 25% 경계, 마크 박스 부착 해제·보간 복귀를 검증했다. PIE 시각 검증은 미실행.

## 2026-10-10 — 상단 자동 고정 기준 15%

상단 임시 고정 기준을 25%에서 15%로 변경했다. 기존 보간과 기본 배치 복귀는 유지한다. 일반 회피 배치의 Top Excluded Ratio(25%)는 별도 설정이므로 변경하지 않는다. 경계 회귀 검증도 15%에 맞췄다.
검증: HealthAutoPin15-build.log 빌드 성공. HealthAutoPin15-tests.log에서 TargetInfo 4개 테스트 Success 확인. 15% 경계·세 기본 배치 복귀·마크 박스 부착 보간 검증. PIE 시각 검증은 미실행.

## 2026-10-10 — TargetInfo / ArmorInfo 코드 정리

상단 임시 고정 상태와 고정 패널 배치를 별도 함수로 분리하고 반복된 지수 보간 계산을 공통화했다. 원문 글자 경계·시드별 복원 순서·BP 문자 목록을 변경 시에만 계산하고, Tick의 표시 글자를 Paint에서 재사용한다. 원문 길이/시드/문자 목록 변경 및 재시작 회귀 검증을 추가했다. 장갑 아이콘 크기·간격 계산을 루프 밖으로 이동하고 배열 용량을 예약했다. 기존 BP 속성 이름·기본값과 연출 시간을 유지한다. 실제 성능 수치는 프로파일링하지 않았으며 반복 계산 제거를 기준으로 정리했다.
검증: TargetInfoCleanup-build.log 빌드 성공. TargetInfoCleanup-tests.log에서 TargetInfo 4개 테스트 Success 확인. 일반/스캔 독립 복호화, 글자별 생성·완료·소멸, HP 생성, 세 배치의 상단 고정·복귀, Ver/Hor 합류 및 원문 길이/시드/문자 목록 변경 검증. PIE 시각 검증과 성능 프로파일링은 미실행.

## 2026-10-10 — 중앙 상단 도착 후 최소 2초 유지

상단 15% 진입으로 중앙 상단에 임시 고정할 때 목적지 도착 후 최소 2초를 유지한다. 이동 중 타겟이 내려와도 중앙 상단 이동을 끝내고 대기한다. 이동 시간은 유지 시간에서 제외하며 0.5 HUD 로컬 단위 이내를 도착으로 판정한다. 2초 이후 타겟이 내려왔다면 기존 설정 배치로 보간 복귀한다. 계속 상단 영역에 있으면 고정을 유지한다. 새 락온 및 타겟 변경의 기존 초기화 경로에서 유지 시계도 초기화한다.
검증: HealthTopHold-build.log 빌드 성공. HealthTopHold-tests.log에서 Presentation/ArmorShields/TextReveal Success 확인. 이동 시간 제외·도착 후 1초 유지·2초 후 복귀·재활성화 초기화 검증 포함. ArmorDocking은 사용자 에셋 이름 변경 후 남은 WBP_ArmorInfo_Hor_HUD 옛 경로 참조로 실패했다. 기본 M_TargetInfoLeader 생성자 경로도 에셋 이동으로 로드 오류가 발생했다. 이 작업에서는 기존 에셋 경로를 변경하지 않았다. PIE 시각 검증은 미실행.

## 2026-10-10 — HUD Retainer 블러와 색수차

타겟·아머 HUD는 UTerHUDSurfaceWidget의 RetainerBox 안에 기존 내용 위젯을 탑재한다. 원본을 한 번만 실행하고, 같은 캡처로 흐린 뒷면과 선명한 앞면을 합성한다. 복호화 글자·마커·리드라인도 모두 포함한다. 타겟·아머 WBP의 Target Info → Appearance → HUD Effect → HUD Surface Material에서 머티리얼을 선택한다. None이면 기존 직접 표시 방식이다.

Content/Ter/UI/Hud/Material의 MI_TargetInfo_Surface_Target, MI_ArmorHUDSurface를 각각 수정한다. BlurRadius는 픽셀 단위 블러 반경(기본 3), BlurOpacity는 뒷면 불투명도(0.12), BlurOffsetX/Y는 뒷면 이동(1.5/2px), ChromaticPixels는 가로 RGB 분리 거리(0.65px)다. 0이면 해당 효과가 없어진다. 월드 화면에는 색수차를 적용하지 않는다.

MainHUD의 PlayerStateHUD·PlayerChargingHUD는 기존 두 위젯과 크기·뒤쪽 이동·불투명도를 유지한다. 뒤쪽 Retainer에 MI_HUD_Surface_Blur, 선명한 앞쪽 Retainer에 MI_HUDSurfaceSharp를 연결했다. 앞쪽 인스턴스의 ChromaticPixels로 MainHUD 색수차를 조절한다.

## 2026-10-10 — Designer에서 공통 HUD 효과 위젯 배치

앞의 C++ 자동 감싸기 방식은 BP 배치 방식으로 교체한다. 공통 WBP_HUDSurface를 Designer에 배치하고 HUDContent 슬롯에 기존 내용 위젯을 넣는다. 배치한 효과 위젯을 선택해 HUD → Effect의 Effect Settings에서 Blur Radius, Blur Opacity, Blur Offset, Chromatic Pixels를 수정한다. Effect Enabled는 효과 전체를 켜고 끄며, Blur Opacity=0은 뒷면을, Chromatic Pixels=0은 색수차를 끈다. Designer PreConstruct에서도 같은 설정을 적용한다.

BP에서는 Set Effect Settings, Set Effect Material, Set Effect Enabled로 런타임 변경한다. 설정은 각 배치 인스턴스의 동적 머티리얼에만 적용되므로 다른 HUD의 값이 같이 바뀌지 않는다. 내용은 한 번만 실행되며 복호화·점멸·NativePaint까지 함께 캡처한다. 타겟 컨트롤러의 Lock On HUD Class와 타겟 내용의 Vertical Armor Widget Class는 효과를 포함한 외부 WBP도 선택할 수 있다. Horizontal Armor Widget Class는 기존 내용 레이아웃을 지정한다.

PlayerState도 같은 BP 배치 방식이다. MainHUD/WBP_PlayerStateHUD의 HUDSurface → HUDContent에 WBP_PlayerStateWidget을 넣고, HUDSurface의 HUD → Effect에서 효과를 수정한다. PlayerChargingHUD도 같은 구조다. 런타임에서는 Set Blur / Set Chromatic Aberration을 호출할 수 있다.

HUDTest 연결: B_HUDTestExperience → ActivateHUDTestUI → Extension Data Assets → DA_HUDTestExtensions. 해당 데이터의 Extension Entries에서 BottomLeft는 WBP_PlayerStateHUD, BottomCenter는 WBP_PlayerChargingHUD를 선택한다. Initial Widgets의 WBP_TerUIHUDScreen이 같은 태그의 표시 지점을 제공한다. 화면별 위젯 클래스 교체는 이 데이터에서 하고, 내용 배치·효과 수정은 각 HUD WBP에서 한다.

타겟 외부 위젯은 TargetInfo/WBP_TargetInfoHUDSurface, 아머 외부 위젯은 TargetInfo/WBP_ArmorInfoHUDSurface다. 각각 HUDSurface 안에 기존 내용 WBP가 들어 있다. 외부 Overlay에 배치한 HUDSurface와 공통 위젯의 Retainer 슬롯은 가로·세로 Fill이어야 화면 좌표 기반 HUD가 잘리지 않는다.

## 2026-10-10 — 공통 Surface 안티앨리어싱

각 HUD WBP의 HUDSurface를 선택하고 HUD → Effect → Effect Settings → Anti Aliasing에서 Anti Aliasing Enabled와 Anti Aliasing Strength(0~1, 기본 0.5)를 조절한다. BP의 Set Anti Aliasing(Enabled, Strength)으로 런타임 변경한다. false 또는 강도 0이면 AA를 우회한다. Effect Enabled=false는 블러·색수차·AA를 포함한 Surface 효과 전체를 끈다.

Surface 안의 UI를 블러·색수차까지 합성한 결과에 알파를 함께 검사하는 FXAA를 적용한다. 화면 전체 월드 AA나 고해상도 렌더링을 대체하지 않으며, 작은 글자가 흐려지면 강도를 낮춘다. MainHUD, TargetInfo, ArmorInfo에서 같은 공통 머티리얼을 사용하므로 각 Surface의 인스턴스 값으로 조절한다.

## 2026-10-10 — 재사용 AA Border

/Game/Ter/UI/Hud/Material/M_UIBorderAA와 MI_UIBorderAA를 추가했다. Designer의 Border → Appearance → Brush에서 Draw As를 Image로 선택하고 Image에 MI_UIBorderAA를 지정한다. 기존 RoundedBox Outline은 사용하지 않는다. Border의 Brush Color는 머티리얼 색상에 곱해지므로 원래 색을 보려면 흰색/알파 1을 사용한다.

인스턴스에서 BorderColor(RGBA), FillColor(RGBA), ThicknessPixels(기본 2), InsetPixels(1.5), AAWidth(1)를 조절한다. 기본은 흰 테두리와 투명 내부다. 바 끝을 가리는 채운 사각형은 인스턴스를 복제하고 FillColor 알파를 1로 설정한다. 별도 색/두께가 필요하면 MI를 복제하거나 BP에서 Border의 Get Dynamic Material로 파라미터를 수정한다.

회전된 위젯의 외곽에서 잘리지 않도록 머티리얼 사각형을 브러시 안쪽에 그린다. 투명 여백은 최소 AAWidth × 1.5를 확보한다. 매우 좁은 끝막이 위젯은 여백까지 들어갈 크기로 넓히고 내부 패딩/배치를 조절해야 한다. 이것은 다른 위젯의 거친 경계를 제거하는 화면 마스크가 아니다. Grid 채움 자체가 바깥으로 노출되면 그 부분은 별도 처리해야 한다. 기존 WBP 자산에는 자동 적용하지 않았다.

AA Border 축소 보정: Designer에서 축소할 때 고정 여백이 사각형 전체를 잠식하는 계산을 수정했다. 여백은 각 축 크기의 12.5% 이하로 제한해 형태를 유지한다. 아주 작은 픽셀 이하 도형의 옅어짐까지 제거하는 기능은 아니다. 기존 MI_UIBorderAA는 부모 머티리얼 갱신을 그대로 받는다.

AA Border 선명도 보정: 거리 기반 SmoothStep 대신 축별 픽셀 coverage 계산으로 변경했다. AAWidth는 이제 경계 coverage 폭만 변경하고 사각형 크기에는 영향을 주지 않는다. 기본 1은 약 한 픽셀 범위의 경계 처리이며 작은 값은 더 날카롭지만 계단이 다시 보일 수 있다. 픽셀 이하로 축소된 선이 옅어지는 현상은 남을 수 있다.

## 2026-10-10 — 오너별 최초 락온 입장 기록

몬스터 액터 인스턴스마다 최초 입장 연출이 완료될 때만 기록한다. 해제 후 재락온 및 타겟 교체 모두 같은 기록을 사용한다. 기록이 없는 몬스터는 전체 Corner Scan을 실행하고, 기록된 몬스터는 박스 입장을 생략하여 즉시 완료 상태가 된다. 후자의 리드라인/문자 복원 연출은 기존 타겟 변경 연출을 유지한다.

완료 시점은 외부 박스 소멸 및 연결점 축소가 시작되는 Shrink 진입이다. 그 전에 해제하거나 다른 대상으로 이동하면 완료 기록이 생기지 않는다. BP에서 락온 오너의 TerLockOnComponent → Is Lock On Complete / Has Completed Lock On Entry로 조회하고, On Lock On Completed로 완료를 받는다. Is Locked On은 카메라 추적용 대상 선택 여부다.

기록은 오너 컴포넌트 수명 동안만 유지한다. 같은 종류라도 새로 생성된 몬스터 액터는 별도 대상이다. HUD가 없는 환경에는 시각 연출 완료를 대신 판정하는 타이머를 추가하지 않는다.

## 2026-10-11 — 락온 해제 시간차 블링크

락온을 끌 때 마지막 타겟/아머 표시를 유지하며 두 번 블링크 후 사라진다. 아머는 각 WBP의 Appearance → Leader → Toggle Blink Timing Variation 범위 안에서 개별 무작위 지연을 적용한다. 블링크 길이는 Leader Blink Duration을 사용한다. 모든 아머가 숨겨진 뒤 타겟 구독과 아머 위젯을 정리한다. 중간에 다시 락온하면 숨김 정리를 취소한다. ClearLockOnTarget은 기존 즉시 해제를 유지하고, 연출이 필요한 BP 호출은 HideLockOnTarget을 사용한다.

## 2026-10-11 — 스캔 인포 마지막 블링크 보존

최초 락온의 스캔 인포는 마지막 줄의 생성·복원·완료 블링크가 모두 끝난 뒤 줄별 소멸을 시작한다. 마커가 먼저 Settled가 되어도 미완료 텍스트는 유지한다. Scan Info → Disappear의 Row Disappear Duration이 양수이면 Disappear Blink Interval 두 주기 이상의 시간을 확보한다. 예: 0.08초 소멸/0.13초 주기는 실제 최소 0.26초로 진행한다. 소멸 시간 0은 즉시 소멸을 유지한다.

## 2026-10-11 — 스캔 인포와 박스 축소 시간 동기화

최초 락온에서는 양수로 설정한 스캔 소멸 시간이 박스 축소 시간(Erase Duration + Erase Stagger)보다 짧아지지 않도록 연결했다. 이전에는 두 블링크 주기만 보장해도 박스보다 먼저 끝날 수 있었다. 현재 박스 설정 0.8+0.08초에서는 스캔의 한 줄도 최소 0.88초 동안 소멸하고, 줄별 시작 시간차는 유지한다. 타겟 교체에는 박스 축소가 없으므로 스캔 전용 시간을 유지한다. 0초 즉시 소멸 옵션도 유지한다.


## 2026-10-11 — 스캔 이미지·보더 점멸 및 재락온 보정

스캔 위젯의 Image와 Border 배경도 생성·소멸 블링크에 연결한다. 가장 가까운 공통 부모를 가진 이름/쉴드/거리 행을 따르며 공통 배경은 첫 행을 따른다. Designer의 색상 알파와 Render Opacity는 기준값으로 보존한다. Border 배경만 제어하므로 자식 텍스트의 점멸 알파가 중복 적용되지 않는다. 기존 Scan Info의 Appear/Disappear 속성을 그대로 사용한다.

이미 스캔한 타겟의 재락온/타겟 교체에도 소멸 시간 하한을 동일하게 적용한다. 위의 '타겟 교체는 스캔 전용 시간 유지' 설명을 대체한다. 최초 입장 애니메이션을 다시 실행하지 않고, 양수 스캔 소멸 시간만 max(설정시간, 박스 축소시간, 두 블링크 주기)로 보정한다. 0초 즉시 소멸은 유지한다.


## 2026-10-11 — 스캔 인포 BP 제어

Target Info → Target → Scan Info → Visuals에 Blink Images / Blink Borders를 노출했다. 기본값은 모두 true이며 생성·소멸은 해당 행과 기존 Appear/Disappear 시간을 공유한다. false이면 해당 시각 요소는 원래 색상으로 표시하다 패널 숨김 때 함께 사라진다. 텍스트 점멸은 영향을 받지 않는다. Disappear → Match Marker Shrink Duration(기본 true)을 끄면 박스 축소 시간 하한만 제거한다. 두 블링크 주기 보장과 0초 즉시 소멸 규칙은 유지한다. 모든 새 속성은 런타임 BP Get/Set을 지원하고 아머 인포에서는 숨긴다.


## 2026-10-11 — 전체 길이를 유지하는 스캔 소멸 시간차

Scan Info → Disappear → Disappear Stagger Ratio(기본 0.45, 범위 0~0.8)를 추가했다. 기존 전체 소멸 시간 안에서 행별 시작 대기와 실제 점멸 구간을 나눠 사용한다. 비율을 높이면 뒤쪽 행은 늦게 시작하고 앞쪽 행은 먼저 끝나며, 전체 종료 시각은 늘어나지 않는다. 각 행의 최소 두 블링크 주기는 유지하므로 짧은 전체 시간/긴 주기에서는 시간차가 제한된다. 기존 Row Disappear Interval은 전체 시간 예산의 기준 간격이며 실제 시작 지연은 새 비율로 배분한다. 이미지·보더도 같은 행 시계를 따른다. 최초/재락온 경로에 공통 적용한다.


## 2026-10-11 — 소멸 마지막 점멸의 끊김 완화

Scan Info → Disappear에 Disappear Blink Softness(기본 0.2)와 Disappear End Fade Duration(기본 0.1초)을 추가했다. Softness는 점멸 켜짐 구간의 재점등/소등 경계를 부드럽게 한다. End Fade는 각 행 마지막 구간에서 밝기를 0으로 내려 종료 시 갑자기 사라지지 않게 하며 행 길이의 최대 25% 안에서 재생한다. 전체 길이와 행별 시작 시간차는 늘어나지 않는다. 두 값을 0으로 두면 기존 즉시 점멸/커브 소멸 방식이다. 텍스트·이미지·보더는 같은 소멸 알파를 따른다.
# 2026-10-15 — 체력 비율 바인딩

TargetInfo ViewModel의 `HealthPercent`를 ProgressBar의 Percent에 바인딩한다.
값은 `Health / MaxHealth`의 0~1 비율이다. Health와 MaxHealth가 GAS에서 갱신될 때
자동으로 다시 계산하며 FieldNotify를 전달한다. 별도의 BP 나눗셈은 필요하지 않다.

## 2026-10-15 — HUD 레이아웃의 BP 소유권

사용자가 정리한 `WBP_ArmorInfoLayout`의 Overlay 안에 가로·세로 위젯을 함께 둔다.
이 위젯의 부모는 `TerArmorInfoWidget`이며, 아머 표시·이동·복호화·디졸브 설정은
이 바깥 위젯의 Class Defaults에서 편집한다. 내부 `WBP_ArmorInfoVerWidget`과
`WBP_ArmorInfoHorWidget`은 UserWidget 기반의 디자인 위젯이다.

- 이름·쉴드 배치: Ver/Hor Designer. `ArmorName`, `ShieldEntries` 이름을 유지한다.
- 아이콘 크기: `WBP_ArmorShieldIcon`의 `IconSize` SizeBox.
- 아이콘 간격·정렬·엔트리 클래스: Ver/Hor의 `ShieldEntries` DynamicEntryBox.
- 조립: `WBP_ArmorInfoHUDSurface`의 HUDSurface → HUDContent에 `WBP_ArmorInfoLayout`.
- 스캔 정보: `WBP_TargetInfoHUD`에 미리 배치한 `MarkerInfoPanel`에서 디자인한다.

Layout의 `Initialize Armor Layouts` 이벤트가 Designer의 두 위젯을 `Bind Armor Layouts`에
전달한다. `Rebuild Shield Widgets` 이벤트는 DynamicEntryBox를 Reset하고 쉴드마다
Create Entry → ShieldImage → Bind Shield Image로 연결한다. 이미 연결해 두었으므로
디자인 변경에는 이벤트를 수정할 필요가 없다.

C++은 위젯을 다른 부모로 옮기거나 SizeBox/ScaleBox를 생성하지 않으며 슬롯 정렬·패딩도
덮어쓰지 않는다. 이동용 패널은 Designer에서 HUD 원점 기준으로 배치해야 한다.
리드라인·마커·보간 이동·문자 점멸은 기존 계산을 사용한다. MainHUD의 기존 BP 레이아웃은 유지한다.

## 2026-10-15 — 체력바 MVVM 실제 대상 연결

`WBP_TargetHPInfoWidget`의 `TerTargetInfoViewModel`은 Manual 방식이다. Percent 바인딩만
만드는 것으로는 데이터가 들어오지 않으며, 실제 락온 모델을 전달해야 한다.
`WBP_TargetInfoHUD` EventGraph에 다음 연결을 구성했다.

`On Target Info Changed(Target)` → 자식 `WBP_TargetHPInfoWidget`의
`Set Ter Target Info View Model(Viewmodel = Target)`.

HP 위젯의 기존 `HealthPercent → ProgressBar_367.Percent` MVVM 바인딩은 유지한다.
타겟 교체 시 새 모델을 전달하고, 타겟 해제 이벤트의 null도 그대로 전달한다.
HP 위젯을 교체한다면 이 자식 참조와 전달 연결도 함께 갱신해야 한다.

## 2026-10-15 — HUD 코드 정리

BP 함수·속성·위젯 이름과 Designer 구성은 유지한다. Bind Armor Layouts에서 가로·세로
위젯의 ArmorName/ShieldEntries를 한 번 찾아 보관하므로 두 위젯 모두 해당 이름이 필요하다.
같은 아머 WBP를 제거했다가 다시 표시해도 이름·쉴드의 모델 변경 구독을 복구한다.
직접 바인딩한 TargetHealth ProgressBar도 별도 나눗셈 없이 기존 HealthPercent 값을 사용한다.

## 2026-10-15 — 보조 구현의 클래스 소유권

플레이어 전투 UI의 입력 색상·페이드 상수와 아머의 타입 변환·정렬 보조 함수는 각 ViewModel의
private 멤버로 관리한다. BP 설정과 표시 동작은 동일하며, 관련 보조 구현에 별도 네임스페이스를 쓰지 않는다.

## 2026-10-15 — 아머 Surface의 삭제된 변수 GUID 복구

WBP_ArmorInfoHUDSurface에 과거 HUDInfo 변수 GUID가 남아 컴파일 Ensure가 발생했다.
컴파일러의 오래된 GUID 정리 결과를 강제 저장했다. 내용은 HUDInfoLayout을 계속 사용한다.
디자인 변경은 없으며, 저장본 재로드 후 컴파일 및 해당 GUID Ensure 미발생을 확인했다.

## 2026-10-20 HUD 반복 갱신 최적화

- 기존 BP 배치·스타일·연출 설정과 공개 함수는 그대로 사용한다. 에셋이나 위젯 계층은 수정하지 않았다.
- 아머 생성 시 무작위 시작 지연을 먼저 배정하고 배치 순서를 ArmorIndex로 한 번 정렬한다. 프레임마다 아머·패널·배치 회피 작업 배열을 다시 할당하지 않고 용량을 재사용한다.
- 플레이어/등록 회피 액터의 메시 목록은 약한 참조로 캐싱한다. 소유 컴포넌트 집합 변경, 같은 개수의 컴포넌트 교체도 감지한다. 현재 메시 가시성·등록 상태·애니메이션 bounds는 계속 반영한다.
- 같은 HUD 갱신 프레임의 동일한 월드 bounds·Geometry·플레이어 투영을 아머와 공유한다. 움직임이나 HUD 재갱신을 가로질러 화면 bounds를 고정하지 않는다.
- 복호화와 글자 블링크가 끝난 행은 최종 텍스트를 반복 설정하지 않는다. 원문 변경과 재진입은 정상 갱신하며, 완료된 행의 소멸 블링크는 계속 재생한다.
- 연결선은 크기·꺾임·끝점·두께 중 실제 바뀐 셰이더 입력만 전달한다. 선 브러시 자체의 화면 위치와 알파 연출은 계속 갱신한다.
- 실제 동시 대상 수에 따른 CPU/GPU 시간은 아직 측정하지 않았다.

## 2026-10-23 락온 HP 위치·아머 표시 복구

- `WBP_TerUIHUDScreen`의 `UIExtensionPointWidget_Full`은 가로/세로 Fill,
  Spacing Pattern은 `(0,0)` 한 항목으로 설정한다. 빈 패턴은 엔진 Overlay 경로에서
  Left/Top 정렬을 강제하므로 전체 화면 HUD의 좌표 기준이 무너진다.
- `PC_Character`의 `Lock On HUD Class`는 None으로 두었다. 타겟 HUD는
  `DA_HUDTestExtensions`의 `HUD.Full` 등록으로 표시한다. 두 경로를 동시에 쓰면 중복 생성된다.
- 칸당 표시량: `WBP_ArmorInfoLayout` → Class Defaults → Target Info → Armor → Gauge →
  `Armor Per Cell = 1000`. 최대 아머 10000은 10칸이다. 전투 수치는 변경하지 않았다.
- 75 설정에서는 134칸으로 패널 폭이 약 1741까지 커졌고, 배치 실패로 패널과 리드라인이 숨겨졌다.
- 손상된 DefaultGame.ini / DefaultGameplayTags.ini는 사용자 승인으로 현재 HEAD에서 복구했다.
  손상 원본은 Saved/ConfigRecovery_20261023_150518에 보존했다.

## 2026-10-23 추가 복구 — 기본 HP 바 유지 및 아머 아이콘 텍스처

- 기존 `WBP_TargetHPInfoWidget`과 HP MVVM 바인딩은 유지했다. 별도 기본 체력바를 삭제하거나 대체하지 않았다.
- 아머 아이콘 누락은 엔트리 개수 외에 머티리얼 오류도 있었다. `M_TargetInfo_ShieldTile`의
  Texture Sample이 None이라 Missing input texture 컴파일 오류가 발생했다.
- Texture Sample에 기존 `UI/Style/Materials/Texture/T_TileBlock`을 다시 연결하고 저장했다.
  기존 BaseColor, FillRatio, BP의 Get Dynamic Material → Set Scalar Parameter Value 연결은 유지한다.
- 최종 PIE 화면에서 빨간 기본 타겟 체력바와 네 부위 파란 아머 아이콘 표시를 직접 확인했다.
  아이콘은 기존 BP의 12×12 크기를 유지했다. 변경 전 머티리얼은 Saved/ShieldVisualRecovery_20261023_153105에 보존했다.

## 2026-10-23 아머 표시 방식 선택

- `WBP_ArmorInfoLayout` → Class Defaults → Target Info → Armor → Gauge → **Gauge Display**.
  `Progress Bar`는 현재/최대 아머의 연속 게이지, `Icons`는 기존 칸별 아이콘이다. 현재 기본값은 Progress Bar.
- 런타임 변경은 `Set Gauge Display` 함수를 사용한다. `Gauge Fill Duration/Curve` 보간은 두 방식이 공유한다.
- Ver/Hor 모두 기존 `WBP_ArmorInfoWidget`을 사용한다. 게이지 머티리얼과 색상은 이 BP의
  `ProgressBar_367`에서 수정한다. 크기는 Ver의 `ArmorGaugeContainer`, Hor의 `SizeBox_64`에서 수정한다.
  초기 표시 크기는 200×20이며 C++은 크기/부모/슬롯을 생성하거나 덮어쓰지 않는다.
- `Armor Per Cell`은 Icons의 칸 수에만 영향을 준다. Progress Bar는 최대 아머 대비 비율을 사용한다.

### 최대 수치에 따른 게이지 폭

- HP: `WBP_TargetHPInfoWidget`, 아머: `WBP_ArmorInfoWidget`의 Class Defaults → **Gauge | Width**.
- `Minimum Capacity=100`, `Maximum Capacity=30000`, `Minimum Gauge Width=100`,
  `Maximum Gauge Width=1500`. 입력 최대값을 이 범위로 선형 매핑하고 양끝에서 제한한다.
- 높이는 기존 BP 설정을 유지한다. 피해/회복으로 현재 값만 바뀌면 폭은 그대로이고 Percent만 변한다.
- HP는 MaxHealth MVVM 알림, 아머는 MaxArmor 변경 이벤트로 BP `UpdateGaugeWidth`를 호출한다.

- 높이는 Ver/ArmorGaugeContainer, Hor/SizeBox_64가 최종 관리한다(현재20).
  공통 아머 BP의 내부 높이40 고정은 승인받아 해제하여 행 겹침을 제거했다.

## 2026-10-23 합류한 아머 선택 표시 / 비표시 합류

- 선택바는 `WBP_TargetInfoHUD` Designer의 `ArmorSelectionIndicator` Image에 `T_SelectionBar`를 연결한다.
  합류 완료된 목록에서 현재 락온 부위만 표시하며 몸체 중심 선택이면 숨긴다.
- 위치·첫 등장 3회 블링크·이동 시간/커브는 Class Defaults → Target Info → Target → Armor Selection.
  이미지의 폭·색·브러시는 Designer에서 수정한다. 선택 행의 높이를 따라간다.
- 같은 적의 부위 변경은 선택바만 현재 위치에서 보간 이동한다. 락온 진입/합류 연출은 재시작하지 않는다.
- 리드라인 패널이 화면 밖이거나 배치할 수 없어도 기존 Armor Leader Hold Duration 이후 합류한다.
  마지막 배치 위치가 있으면 거기서 이동하며, 한 번도 배치되지 않았다면 합류 위치에서 표시한다.
  월드 정지 상태에서는 대기·이동·블링크도 진행하지 않는다.

### 선택바 정렬 및 Signal Loss 소멸
- 선택바 X는 TargetInfoHP 패널 왼쪽을 기준으로, Y는 선택 아머 행 상단을 기준으로 한다.
  Armor Selection Offset 기본값은 (0,0)이며 BP에서 미세 조절할 수 있다.
- 아머 BP Class Defaults → Target Info → Armor → Signal Loss → Signal Loss Fade Duration에서
  페이드 시간을 조절한다(기본 0.2초). 복호화·블링크와 Hold가 끝난 뒤 페이드하고 Collapse한다.

### 코너스캔 생성 순서 변경
- BP WBP_TargetInfoHUD / WBP_ArmorInfoLayout의 Appearance → Corner Scan에서 대상별로 설정한다.
- Corner Appearance: Start Scale(기본1.2), Start Rotation(도), Corner Length.
- Corner Animation: Corner Blink Duration(3회), Corner Move Delay, Grow Duration(도착 이동 시간), Corner Move Curve.
- 코너는 처음부터 완성된 길이이며 점멸 종료 후 불투명도1을 유지한다. 이동 완료 시 배율1·회전0.
- 도착 직후 Inner Dot Animation: Dot Duration → Inner Expand Duration → Inner Blink Duration(3회) → Inner Fade Duration.
- 이너닷 이동이 끝나면 리드라인 시작. 기존 코너 지우기·스캔 완료 판정은 이너닷 종료 및 Hold 이후 유지한다.

### 코너 회전·스케일 개별 커브
- Corner Appearance: Start/End Rotation + Rotation Curve, Start/End Scale + Scale Curve.
- End Rotation 기본0도, End Scale 기본1. Corner Move Duration은 공통이며 각 커브는 독립 적용.
- 커브 X는 이동시간0~1, Y는 보간진행률0~1. None은 기본 감속. 회전은 숫자 그대로 보간하여 360도 회전도 가능.
- 기존 Corner Move Curve는 이름·카테고리가 Scale Curve로 변경된다. 저장된 GrowthCurve 참조는 유지한다.

## 2026-10-23 — 코너스캔 중앙 축소 / 아머 합류 순서

- 코너스캔이 소멸할 때 박스 자체가 렌더박스 중앙으로 축소된다(타겟·아머 공통). 축소 속도는 기존
  Corner Scan → Erase Duration + Erase Stagger, 진행 커브는 Leader Converge Curve를 그대로 사용한다.
- 아머(End Mode = Dock Below Health): 텍스트 복호화 완료 → Armor Leader Hold Duration 유지 → 코너스캔 중앙 축소 →
  축소가 끝나면 HP바 아래 Hor 위젯으로 합류. 대기 시간은 각 아머 WBP의 Target Info → Armor → Docking에서 조정한다.
- 화면 밖이라 그릴 수 없는 아머는 축소 없이 Hold 후 바로 합류한다.

### 선택 아머 다시 보기
- HP 아래 합류 목록에서 락온 부위가 바뀌면 해당 Hor 패널만 Ver로 전환하여 리드라인 위치로 이동한다.
- 도착 후 코너·리드라인 3회 점멸 → n초 표시 → Hor로 전환 → 기존 행 순서로 합류한다.
- WBP_ArmorInfoLayout Class Defaults → Target Info → Armor → Selection Focus에서 Move Duration/Move Curve/Blink Duration/Hold Duration을 설정한다.
  Hold Duration이 n초(기본2)이며 복귀는 기존 Armor Dock Move Duration/Curve를 사용한다.
- 다른 부위를 선택하면 기존 부위는 현재 위치에서 복귀하고 새 부위만 표시한다.
  같은 부위 유지 시 반복하지 않는다. 초기 합류 전 선택은 합류 완료 후 실행한다.
- 위젯 계층·Ver/Hor 디자인은 기존 BP 구성 그대로 사용한다. 파괴·락온 해제·월드 정지 처리도 기존 경로를 따른다.

## 2026-10-23 — 아머 표시 영역이 없으면 즉시 합류
- 리드라인의 투영 실패·화면 이탈·안전 영역 높이 부족·회피 배치 실패는 숨김 연출과 구분한다. 최초 락온 표시와 선택 아머 펼쳐 보기 모두 HP 아래 기존 가로 아머 목록으로 Hold/점멸 대기 없이 합류한다.
- 기존 “비표시 시 Hold 후 합류” 중 실제 배치 실패에 해당하는 동작을 대체한다. 표시 가능한 경우의 복호화 → Hold → 코너 축소 → 합류는 유지한다.
- WBP_ArmorInfoLayout의 기존 Horizontal Layout 및 Target Info → Armor → Docking → Armor Dock Move Duration / Curve를 사용한다. 선택 펼치기 실패 시 기존 행 순서와 현재 위치를 보존해 복귀한다. BP 위젯 계층과 레이아웃은 변경하지 않는다.

## 2026-10-23 — ArmorInfo 현재 / 전체 아머 텍스트
- 대상은 WBP_ArmorInfo_VerWidget Designer의 ArmorInfo Common Text다. 기존 UTerArmorInfoViewModel.CurrentArmor / MaxArmor의 MVVM FieldNotify를 구독하여 현재 / 전체 아머를 표시한다. 게임플레이 객체 직접 참조나 매 프레임 수치 포맷은 추가하지 않는다.
- 아머 이름과 같은 공통 복호화 텍스트 연출의 두 번째 행(Row 1)으로 등록한다. 최초 표시·기존 전체 재생에서 복호화하고, 완료 후 수치 변경은 바로 갱신하며 전체 연출을 다시 시작하지 않는다.
- 글꼴·배치·색상은 WBP_ArmorInfo_VerWidget의 ArmorInfo에서 조정한다. 복호화 길이·문자·행 지연은 WBP_ArmorInfoLayout Class Defaults의 Text Reveal Duration / Text Scramble Characters / Text Row Start Interval 등 기존 텍스트 연출 속성을 사용한다. Hor에는 텍스트를 추가하지 않는다.

## 2026-10-23 — 아머 즉시 합류 판정 완화
- 아머 Ver 패널의 기존 회피 배치를 먼저 찾고, 실패했을 때만 완화 배치를 한 번 더 시도한다. 완화에서도 표시 공간을 확보할 수 없을 때 HP 아래 Hor 목록으로 합류한다. 최초 락온·선택 아머 펼치기 공통 경로다.
- WBP_ArmorInfoLayout Class Defaults → Target Info → Armor → Placement:
  Armor Placement Overlap Tolerance 기본48px: 몬스터·플레이어·다른 패널과의 작은 겹침 허용.
  Armor Placement Edge Tolerance 기본64px: 화면 가장자리의 작은 이탈 허용. 이 단계에서는 일반 상하 제외 영역을 풀고 실제 화면 경계를 사용한다.
- 두 허용치는 독립적이며 각 축의 패널 크기 25%를 상한으로 한다. 패널 전체가 화면 밖으로 빠지거나 장애물과 완전히 겹치는 배치는 허용하지 않는다. 둘 다0이면 기존 엄격한 판정이다.
- 타겟 HP의 화면 상단 고정 기준·일반 배치 설정값·BP 계층은 변경하지 않는다. 여전히 투영할 수 없거나 전체 패널이 화면보다 크면 기존 즉시 합류를 사용한다.

## 2026-10-23 — 아머 배치 코드 정리
- 동작과 BP 설정값은 유지한다. 일반 배치 → 완화 배치 → 합류 판정을 bPlacementFound로 정리하고 불필요한 람다·중첩 조건·중복 fallback 대입을 제거했다.
- 허용량 계산을 min(패널 각 축의25%, 설정px / 화면Scale)로 표현해 의미를 직접 드러낸다. 계산은 기존과 같이 일반 배치 실패 시에만 수행하며, 새 배열·캐시·Tick을 추가하지 않는다.
- 기존 WBP_ArmorInfoLayout의 Target Info → Armor → Placement 속성과 즉시 합류/선택 복귀 사용법은 동일하다.
보스 HP는 중앙 상단에, 엘리트와 Normal HP는 대상 머리 위에 표시한다. 보스·엘리트는 기존 부위별 아머 합류 연출을 사용한다. Normal은 `WBP_TargetInfoHUD → InfoContent → NormalArmorLayout`에서 HP 바로 아래 합산 아머를 표시한다. 바 높이와 스타일은 `WBP_ArmorInfoWidget_Normal`에서 편집한다.



## 몬스터별 TargetInfo 표시 프로필

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 09:49 KST.

빌드 후 Content Browser에서 TerTargetInfoProfile 타입의 Data Asset을 만든다. 대상 몬스터 BP 컴포넌트에 TerTargetInfoProfileComponent를 추가하고 Profile을 할당한다. Anchors에서 추적 메시 이름(선택), AreaBonesOrSockets, MinimumAreaSize, HealthBoneOrSocket을 설정한다. Layout에서는 ScreenTopCenter/AboveTarget/LeaderLine 및 Summary/PerArmorRow를 선택한다. Animation에서는 CornerScan, Dots, LeaderLine 각각 Override와 Enabled, Delay/Duration 및 Curve Float를 설정한다. 별도 WBP View Binding은 필요 없다. 프로필 없는 몬스터와 프로필 몬스터를 번갈아 락온해 영역, 배치, 쉴드와 연출을 확인한다.


## 기본 TargetInfo DA로 표시 설정 이전

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:11 KST.

빌드 후 TerTargetInfoProfile DA를 생성하고 Project Settings > Game > Ter Target Info > Default Profile에 지정한다. DA의 Widget Settings에서 기존 TargetInfo WBP 표시 속성을 편집한다. 특히 Vertical Armor Widget Class에 WBP_ArmorInfoHUD_Surface, Toggle Input Action에 기존 IMC의 토글 액션, 필요한 머티리얼과 HUD Layer Tag를 지정한다. HUD의 BindWidget 슬롯과 View Binding은 WBP에서 유지한다. 별도 아머 설정을 원하면 Override Armor Widget Settings를 켠다. 기존 WBP에 저장된 조정값은 DA에 자동 복사되지 않는다.


## 아머 영역 기준 복구

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:28 KST.

영역 앵커를 지정해도 장갑 위치는 기존 메시 영역을 기준으로 한다. 좁은 영역 앵커를 가진 프로필을 장착한 몬스터에서 장갑의 위치를 비교한다.


## 아머 마커 몸체 제한 옵션

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:38 KST.

프로필의 Layout에서 Constrain Armor Markers to Body를 끄면 아머 마커가 몸체 범위 바깥에서도 장갑 본/소켓 위치에 표시된다. 기존 도킹과 회피 규칙은 적용된다.


## 아머 패널의 TargetInfo 회피 기준

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 10:47 KST.

아머 패널의 회피·배치 기준은 부모 TargetInfo의 화면 영역이다. 프로필의 Area Bones or Sockets로 영역을 좁힌 몬스터에서 패널이 그 경계 부근에 배치되는지 확인한다.


## TargetInfo DA 카테고리 정리

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 11:26 KST.

DA에서 앵커는 Anchors, 표시 모드는 Layout, 몬스터별 연출은 Animation에 있다. HUD Settings의 Target 및 Armor 아래에서 HUD, Placement, Animation, Scan Info, Style, Armor 세부 항목을 찾는다.


## 2026-11-26 — TargetInfo 연출 리팩터링 확정 요구사항

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 12:27 KST.

1. DA에 지정한 스켈레톤 소켓을 모두 감싸는 화면 박스를 만들고, 박스 스케일을 DA에서 조정한다. 네 꼭짓점의 가로·세로 코너 팔이 동시에 자란다. 각 팔 길이는 대응하는 박스 변 길이의 비율이다.
2. 코너 그리기가 끝나면 이름 복호화와 체력바 블링크를 시작한다. 체력바 초기 위치는 대상 상단 중앙, 화면 상단 중앙, 기존 리드라인 중 선택한다.
3. 점 네 개는 코너와 독립된 시작 지연 후 블링크로 나타나 십자 방향으로 박스 안에서 밖으로 이동한다. 시작·도착 거리는 박스 크기 기준 배율이고, 도착 후 페이드 아웃한다.
4. 타겟 코너와 점 연출이 모두 끝나면 존재하는 아머만 동일한 코너·점 연출을 다른 색으로 시간차를 두고 시작한다. 아머 표시 방식은 리드라인, 체력바 아래 개별 행, 통합을 유지한다. 리드라인은 해당 아머의 코너·점 연출이 끝나면 실제 아머 본에서 정보 위젯까지 그린다.
5. 아머 리드라인은 플레이어와 다른 아머 리드라인을 피한다. 아머 정보 위젯은 전체 타겟 코너 박스 내부를 피한다. 1.8초마다 화면에 투영된 본 위치를 기준으로 좌상단부터 우하단 순으로 재정렬하고, 중앙 본은 좌우 중 빈 공간이 더 넓은 쪽에 배치한다.
6. 각 아머는 자기 리드라인 그리기가 끝난 뒤 5초 후 개별 행 또는 통합 방식으로 체력바 아래에 합류한다. 배치할 수 없는 아머는 즉시 합류한다. 개별 행 순서는 최초 락온 배치를 유지한다. 아머로 락온을 바꾸면 선택한 아머만 기존 방식으로 리드라인을 다시 표시하고 원래 자리로 돌아간다.
7. 마지막 아머가 합류하고 DA에서 지정한 시간이 지나면 타겟 종료 연출을 시작한다. 아머가 없으면 타겟 코너·점 연출이 모두 끝난 시점부터 대기한다. 코너는 팔 끝에서 꼭짓점으로 줄어들고, 체력바 최종 위치는 대상 상단 중앙 또는 화면 상단 중앙이다. 체력바와 합류한 아머는 락온이 유지되는 동안 표시한다.

박스 스케일, 코너 길이 비율과 커브, 점 지연·거리 배율·커브, 아머 시작 간격, 표시 방식과 체력바 배치, 종료 대기는 DA에서 편집한다. 커브에는 Curve Float 에셋을 할당한다.

### 구현 후 에디터 설정 및 확인

1. 빌드 후 `TerTargetInfoProfile` Data Asset을 생성하고 Project Settings > Game > Ter Target Info > Default Profile에 지정한다. 몬스터별 설정은 해당 BP의 `TerTargetInfoProfileComponent`에 프로필을 지정한다. 체크아웃에는 기본 프로필 에셋 할당이 없다.
2. DA의 Anchors에서 Mesh Component Name, Area Bones or Sockets, 필요 시 Health Bone or Socket을 설정한다. Layout의 Health Mode에서 체력바 초기 위치를, Animation > Scan Sequence의 Final Health Placement에서 최종 위치를 선택한다.
3. Animation > Scan Sequence에서 코너 길이 비율, 박스 스케일, 점 타이밍과 시작·도착 배율, 리드라인/합류/종료 타이밍을 편집한다. 커브 슬롯에는 Curve Float 에셋을 넣는다. 이전 Corner Scan/Dots 프로필 설정을 사용했다면 새 필드에 값을 옮긴다. 아머 마커 색은 기존 아머 스타일/머티리얼을 사용한다.
4. Widget Settings > Target > Vertical Armor Widget Class에 `/Game/Ter/UI/Hud/TargetInfo/WBP_ArmorInfoHUD_Surface`를 지정한다. 기존 `/Game/Ter/UI/Hud/TargetInfo/WBP_TargetInfoHUDSurface`와 내부 TargetInfo HUD, 아머 패널 및 View Binding을 사용한다. C++에서 기존 타겟 VM을 받아 아머 위젯에 동일 VM과 아머 인덱스를 전달한다.
5. PIE에서 아머 없는 적과 여러 부위가 있는 적을 각각 락온한다. 코너 비율과 점의 독립 타이밍, 앞뒤로 돌 때 1.8초 배치 갱신, 공간을 막았을 때 즉시 합류, 각 리드라인 완료 5초 후 합류, 고정된 개별 행 순서, 선택 아머만 펼쳤다가 복귀하는지 확인한다. 코너가 사라진 뒤 락온을 유지해 체력바와 아머가 남는지 확인한다.

Armor Placement의 Leader Line은 리드라인 표시 후 개별 행으로, Below Health는 아머 스캔 완료 후 개별 행으로, Combined는 리드라인 표시 후 통합 게이지로 합류한다. Inherit는 기존 Shield Mode와 노멀 랭크 규칙을 따른다. 리드라인은 아머 본부터 그리며 타겟 코너 박스를 통과할 수 있다.

- 2026-11-26 12:37 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 리드라인은 자기 아머 정보 패널 내부만 피하고 가장자리에 연결한다. 다른 아머 정보 패널은 통과할 수 있다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:41 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 패널은 전체 화면에서 위젯·타겟 인포·아머 마커·플레이어 박스가 겹치지 않는 위치를 찾는다. 리드라인 가시성은 배치와 별도로 판정한다. 위치가 확보되면 리드라인이 가려져도 표시 시간을 거친다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:43 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 배치 목표를 현재 위치와 별도로 저장하고 기존 Info Follow Speed로 보간한다. 장애물이 이동을 가로막으면 기존 경유점 검사를 사용한다. 처음 배치하거나 현재 위치가 이미 회피 영역에 겹치면 빈 위치에 즉시 배치한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:50 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 위젯 네 모서리 중 하나를 타겟·아머 마커를 감싸고 화면 안에 들어오는 원 위에 배치한다. 안쪽 원부터 검사해 공간이 부족하면 바깥 원으로 넓힌다. DA의 Armor Ring Padding과 Armor Ring Expansion으로 조정한다. 화면에 원을 맞출 수 없거나 원 위에 빈 위치가 없으면 타겟 측면에서 가까운 빈 위치를 찾는다. 기존 위치 보간을 적용한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 12:51 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 원 배치의 지역 변수 이름을 RingPadding으로 변경해 상속 멤버 Padding과의 C4458 충돌을 수정했다. 재빌드 미실행.

- 2026-11-26 13:03 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 네 모서리를 모두 원 위의 배치 기준으로 평가한다. PIE 콘솔에서 ter.TargetInfo.DebugArmorRings 1로 안쪽 원(빨강)과 바깥 탐색 한계(파랑)를 표시하고 0으로 끈다. 원 배치가 실패하면 타겟 중심 기준으로 필요한 원을 주황색으로 표시한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 13:07 KST (develop / eb8fdb7b8, 미커밋 작업 포함) Scan Sequence의 Debug Armor Rings 속성으로도 디버그 표시를 켤 수 있다. 활성 중 Slate 페인트를 갱신하고 화면에 맞는 원을 찾지 못한 경우 필요한 크기를 주황색으로 표시한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 13:14 KST (develop / eb8fdb7b8, 미커밋 작업 포함) Armor Ring Aspect Ratio 기본값을 1.2로 추가했다. 1.0은 원이다. 타겟과 아머 마커를 합친 중심부터 화면 중앙까지 후보를 검사해 화면 안에서 더 작은 가로 반경을 고른다. 지정한 비율이 들어오지 않으면 원에 가까운 비율을 시도한다. 디버그에 실제 탐색 타원을 표시한다. 빌드와 PIE는 미실행이다.


## TargetInfo DA 그룹과 기본 프로필

기준 develop / eb8fdb7b8 (미커밋 작업 포함). 갱신 2026-11-26 14:18 KST.

Project Settings > Game > Ter Target Info > Default Profile에 공통 DA를 지정한다. 기본 DA에서는 오버라이드 스위치와 무관하게 모든 그룹 값이 기준으로 사용된다. Details를 Anchors, Presentation (Health/Armor), Animation (Scan Sequence/Target Leader Line), Target Widget Style, Armor Widget Style로 정리했다.

기존 DA_CrunchTargetInfo, DA_EliteTargetInfo, DA_NormalTargetInfo, DA_StalkerTargetInfo에 고유 값이 있으면 공통 DA를 연결할 때 해당 그룹의 Override를 켠다. 특히 소켓을 가진 DA는 Override Anchors, 고유 Health Mode나 Shield Mode는 Override Presentation, 고유 커브·타이밍은 Override Scan Sequence 또는 Override Target Leader Settings를 확인한다. 각 체크는 해당 그룹 전체에 적용한다. DA 에셋의 기존 필드명과 저장값은 유지했다. 기본 DA가 미지정이면 기존 개별 DA 흐름을 사용한다.

- 2026-11-26 14:27 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 패널 연결점은 본의 투영 높이를 기준으로 삼으며 꺾임을 위해 작은 높이 차를 남긴다. 타원 탐색에서 높이와 외부에서 보이는 꺾임, 그릴 수 있는 리드라인을 우선한다. 자기 코너스캔 내부는 잘라내고 자기 패널 내부는 피한다. 본 투영에 실패하면 마커 중심으로 대체한다. 표시를 위해 플레이어·다른 리드라인과의 교차만으로 선을 숨기지 않는다. 위젯 배치의 박스 회피는 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:35 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 중심과 기준 반경은 전체 타겟 인포 박스만 사용한다. Armor Ring Scale 기본값은 1.1이며 과거 Armor Ring Padding 값을 대체한다. 타원이 화면 밖까지 나와도 화면 안에 들어오는 좌우 호를 사용한다. 이 경우 디버그는 주황색으로 표시한다. 타원 계산에 필요한 바운드가 없으면 위 중앙 부착 경로를 사용한다. 타겟 위 체력바도 타겟 박스 중앙 X를 사용한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:40 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 주황 타원도 배치에 사용한다. 위젯 전체가 화면 안에 들어오는 후보만 허용하고, 타원을 향하는 위젯 모서리와 본 높이에 가까운 위치를 우선한다. 정적 확인 완료. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:48 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 타원 배치는 좌우 3, 상하 2, 카메라 기준 앞뒤 1을 합산한다. 가까운 부위는 아래쪽, 먼 부위는 위쪽으로 보정한다. 가중치가 큰 부위부터 바깥 주황 타원의 자리를 먼저 찾고, 화면에 들어오는 자리가 없으면 안쪽 후보를 검사한다. 도킹 행 순서는 최초 투영 정렬을 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:51 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 안내 타원은 하나다. 기본 반경에서 자리를 찾고, 빈자리가 없으면 Armor Ring Expansion 범위 안에서 자리를 찾을 때까지 공유 반경만 확장한다. 디버그에는 현재 반경 하나만 표시한다. 기존 아머 위젯은 재배치·부착·합류·선택 펼치기 및 합류 행 재정렬에서 위치를 보간한다. 첫 표시 위치는 바로 설정한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:52 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원과 일반 아머 탐색 모두 선호 높이 주변으로 제한했다. 허용 높이는 패널 높이 두 배와 타겟 박스 높이 35% 중 큰 값이다. 근처 표시 위치가 없으면 체력바 아래로 보간 합류한다. 정적 확인 완료. 빌드와 PIE는 미실행이다.

- 2026-11-26 14:53 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 펼침 표시 목표를 공유 타원 위로 제한했다. 화면 안에 들어오고 회피 조건을 만족하는 점 중 선호 높이 가까운 쪽을 우선하며, 더는 자리가 없으면 체력바 아래로 보간 합류한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 선호 높이와 같은 측면에 자리가 있으면 타원 탐색을 기존 확장 폭 밖까지 이어간다. 진입 연출 중 실패는 즉시 합류로 처리하지 않는다. 중앙 전체를 가리고 좌우만 비운 재현 좌표로 배치를 확인했다. TerGameEditor C++ 컴파일은 통과했으나 실행 중인 Unreal Editor가 DLL을 잠가 링크가 LNK1104로 실패했다. Unreal 자동화 테스트와 PIE는 실행하지 못했다.

- 2026-11-26 15:09 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 확장 상한을 Armor Ring Expansion과 기본 반경의 15% 중 작은 값으로 변경했다. 가까운 자리는 탐색하고 멀리 있는 화면 가장자리까지 타원을 키우지 않는다. 회귀 테스트를 가까운 슬롯과 먼 슬롯으로 수정했다. 빌드·자동화·PIE 미실행.

- 2026-11-26 15:11 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 아머 배치 목표는 최초 배치와 선택 펼치기, 이후 Armor Reorder Interval(기본 1.3초)에 재계산한다. 이전 목표가 여전히 유효하고 새 목표까지의 거리가 Armor Reposition Threshold(기본 12 HUD 좌표 단위) 미만이면 그대로 유지한다. 프레임별 보간은 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:12 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타겟 코너스캔 박스가 아머 패널의 현재 위치나 저장된 목표를 침범하면 주기 전에도 새 배치를 탐색한다. 위치 이동에는 기존 보간을 유지한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:18 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원에 닿는 모서리와 각도를 저장하고 매 프레임 현재 타원으로 다시 투영한다. 안착 위치의 큰 재선택은 Armor Reorder Interval(기본 1.3초)마다 진행하며 같은 시간을 이동 보간에 사용한다. 미세한 타원 추종은 기존 Info Follow Speed를 사용하고 타겟 박스 침범 시에는 주기 전에도 다시 찾는다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:24 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 타원 추종에서는 슬롯의 화면 높이를 유지하고, 그 높이에서 기존 측면 타원과 만나는 X만 다시 구한다. 해당 높이에 교점이 없으면 가까운 타원 꼭짓점을 사용한다. 1.3초는 가중치 기반 자리 재선택 주기에만 사용하고 추종과 재배치는 모두 기존 Info Follow Speed로 보간한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:29 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 스토커 DA를 에디터 브리지로 읽어 Armor Placement=Inherit, Armor Leader Hold=5초, 주기=1.3초를 확인했다. 타원 배치 실패 시 등장 연출 완료 후 한 배치 주기 동안 다시 시도한다. 배치 없이 합류한 아머도 등장 블링크와 이름 복호화를 실행한다. 에셋 미수정. 빌드와 PIE는 미실행이다.

- 2026-11-26 15:44 KST (develop / eb8fdb7b8, 미커밋 작업 포함) HUDTest에서 Etasphera37을 락온해 원본 아머 투영 박스가 빈 공간을 막는 원인을 확인했다. 실제 코너스캔 경계로 회피하고, 보간·등장 중에는 목표 자리를 다음 위젯에 예약한다. 같은 측면의 타원 호를 탐색하며 선호 높이가 막힌 경우 타겟 주변의 다른 높이까지 허용한다. Live Coding 적용 후 정면 및 사선 PIE 캡처에서 아머 여섯 개가 겹치지 않고 좌우에 표시됐다. ArmorDocking 자동화는 기존 WBP_ArmorInfoLayout 경로의 에셋 로드에서 실패했다. 전체 빌드는 미실행이다.

- 2026-11-26 18:57 KST (develop / eb8fdb7b8, 미커밋 작업 포함) TargetInfo DA의 Scan Sequence 속성을 영역, 코너·점 등장, 종료, 아머 패널 배치·리드라인 모양·등장 및 합류, 체력바로 묶었다. 카테고리 메타데이터만 변경했다. 빌드와 에디터 Details 확인은 미실행이다.

- 2026-11-26 19:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) 닷의 종료 블링크 뒤 페이드 아웃을 추가했다. Target Entrance > Dots의 Dot Fade Out Duration 기본값은 0.15초이며 Dot Fade Out Curve를 비우면 선형으로 감소한다. 커브는 기존 비동기 에셋 로딩에 연결하고, 완료 시간에는 페이드까지 포함한다. 빌드와 PIE는 미실행이다.

- 2026-11-26 19:02 KST (develop / eb8fdb7b8, 미커밋 작업 포함) DA의 Target Entrance > Corners에 Corner Length (px)를 추가했다. 타겟과 아머의 각 가로·세로 팔은 화면 기준 절대 길이이며 기본 40px이다. 기존 비율 필드는 저장 호환용으로 보존한다. 필요 시 기존 DA에서 새 값을 설정한다. 빌드와 PIE는 미실행이다.


## DA 프로필 선택 단순화

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:00 KST.

몬스터 BP의 TerTargetInfoProfileComponent에 연결한 DA 하나로 앵커, 표시 방식, 스캔, 리드라인 설정을 모두 편집한다. 몬스터 DA가 없으면 Project Settings > Game > Ter Target Info > Default Profile을 사용한다. 이전에 공통 DA에서 상속하던 값이 필요하면 몬스터 DA에 직접 복사한다. 몬스터 DA를 연결한 대상과 연결하지 않은 대상을 각각 락온해 확인한다.

## DA 편집 카테고리

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:13 KST.

DA Details의 Animation 아래에 Corner Scan, Dots, Armor, Health, Target Leader Line 연출 설정을 모은다. 영역과 배치 설정은 Anchors, Armor, Health에서 편집한다.

## 아머 배치 설정 통합

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:20 KST.

Armor > Panel Layout > Armor Placement에서 Auto, Leader Line, Below Health, Combined 중 선택한다. 기존 DA를 다시 열어 전환된 값을 확인하고 저장한다.

## 타겟 리드라인 타이밍

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:21 KST.

타겟 리드라인의 Use Custom Timing 및 하위 설정을 제거했다. 스캔 프로필의 타겟 리드라인은 코너 스캔이 끝나면 나타난다. 아머 리드라인은 전용 길이 연출 시간과 커브를 계속 사용한다.

## 텍스트 복호화 시간 편집

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:38 KST.

타겟인포 DA의 Animation > Text Reveal에서 Target, Armor, Scan Info 각각의 Lock On Duration과 Target Change Duration을 초 단위로 편집한다. 0이면 즉시 복원한다. 이전에 WBP에서 별도로 조정한 값은 DA에 입력해야 한다.

## 통합 아머와 파괴 표시

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 20:47 KST.

Combined 모드는 개별 아머의 복호화와 도킹을 끝낸 뒤 통합 바를 표시한다. Armor > Panel Layout > Signal Loss Offset (px)로 파괴 위치의 좌우 간격을 조절한다. 몬스터가 바라보는 방향 기준으로 좌우를 결정한다.

## 통합 아머 도킹 후 남는 텍스트

기준 develop / b39847fb7, 미커밋 변경 포함. 갱신 2026-11-26 21:05 KST.

Combined 아머에서 부위 패널이 체력바로 도킹하면 위젯과 복호화 글리프의 표시를 함께 종료한다. L_HUDTest에서 Small Elite를 락온하고 통합 표시가 된 다음 해제하고 반복하여 화면 중간에 부위 텍스트가 남는지 확인한다.

## Signal Loss 표시 위치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:28 KST.

Armor > Panel Layout > Signal Loss Placement에서 Beside Bone, Screen Top Center, Disabled를 선택한다. 각 옵션으로 아머를 파괴해 본 옆 표시, 상단 표시, 표시 생략을 확인한다.

## 아머 배치 및 락온 애니메이션

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:36 KST.

Armor > Panel Layout > Armor Placement는 None, Combine, Below Health 중 선택한다. Animation > Armor > Reveal and Docking > Armor Animation Enabled를 끄면 결합 바나 부위 행을 즉시 표시한다. 켜면 락온 때 부위별 리드라인을 재생한 뒤 선택한 형태로 합류한다. None은 아머와 파괴 표시를 모두 숨긴다.

## Below Health 파괴 표시

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:41 KST.

Signal Loss Placement의 In Below Health Row는 체력바 아래에 이미 도킹한 아머 행에서 파괴 문구를 표시하고 페이드아웃한다. 행의 레이아웃이나 위치를 재지정하지 않는다.

## 타겟인포 변수 선언 정리

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:43 KST.

타겟인포 DA 속성 선언과 아머 위젯 상태를 기능별로 묶고 한국어 주석을 추가했다. 기존 DA 편집 경로와 테스트 절차를 그대로 사용한다.

## 파괴 연출 중 아머 수치

기준 develop / e55df150a, 미커밋 변경 포함. 갱신 2026-11-26 22:45 KST.

파괴 연출 중 기존 아머 수치 텍스트를 숨긴다. Below Health 도킹 후 파괴해서 행에는 Signal Loss만 보이고 본 옆 수치가 사라지는지 확인한다.

## 완료한 대상 재락온

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:19 KST.

최초 락온 연출을 끝낸 대상을 다시 락온하면 최종 체력바와 아머 배치가 즉시 표시된다. 첫 연출 중 해제한 대상은 다음 락온에서 진입 연출을 다시 재생한다.

## 락온 포스트 프로세스

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:33 KST.

Project Settings > Game > Ter Lock-On Highlight에서 지속 시간(5초), 월드 밝기·채도 및 아머 홀로그램 강도를 조정한다. 일반 락온, 아머 선택, 부위 변경, 5초 유지, 즉시 해제, 인벤토리 열기·닫기를 확인한다. C++ 재빌드 후 사용한다.

## 최초 락온 쉴드 홀로그램

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 09:46 KST.

최초 락온에서 남아 있는 모든 쉴드가 홀로그램으로 표시된다. 기본 만료 직전 0.2초 동안 두 번 깜빡인다. Project Settings > Game > Ter Lock-On Highlight에서 Hologram Exit Blink Duration을 조정한다. 최초 락온, 재락온, 부위 변경, 만료를 확인한다.

## 락온 화면 효과 라이브러리 이관

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:00 KST.

DA_Player_ScreenEffect의 Ter.ScreenEffect.Player.LockOn 항목으로 화면 효과를 관리한다. 머티리얼의 밝기·채도·홀로그램 값과 엔트리의 Stop Blend Time(두 번 깜빡이는 구간)을 조정한다. 실제 락온 후 마지막 아머 합류와 부위 포커스 합류에 맞춰 종료되는지 확인한다.

## 아머 포커스 코너스캔과 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:03 KST.

아머 부위를 락온하면 완성된 코너스캔을 포스트 프로세스와 같은 구간에 표시한다. 포스트 프로세스는 종료 직전 페이드아웃하며, 플레이어 화면 효과 DA의 LockOn > Stop Blend Time으로 페이드 길이를 조절한다.

## 락온 월드 보정과 홀로그램 페이드

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:08 KST.

월드 밝기·채도와 아머 홀로그램에 같은 페이드를 적용한다. 락온 유지 상태의 자연 종료와 도중 해제를 각각 확인한다. 종료 페이드 길이는 플레이어 화면 효과 DA의 LockOn > Stop Blend Time에서 변경한다.

## 락온 화면 효과 코드 정리

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:10 KST.

락온 화면 효과 코드의 선언 순서와 한국어 구분 주석을 정리했다. 기존 에셋 편집 위치와 동작을 유지한다.

## 락온 효과 이벤트 종료

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:13 KST.

락온 변경과 UI 아머 연출 이벤트로 화면 효과를 시작·종료한다. 확인은 최초 락온, 부위 선택, 복귀, 락온 해제 순으로 한다.

## 아머 포커스 점멸 및 PP 등록 복구

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:19 KST.

아머 포커스의 코너스캔은 완성된 모양으로 3회 점멸하며 들어오고 합류 구간에서 2회 점멸하며 사라진다. 같은 구간의 포스트 프로세스는 페이드아웃한다. 기존 PIE를 실행 중이면 새로 시작해 갱신된 라이브러리 인덱스를 사용한다.

## 아머 포커스 유지 시간 DA 설정

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:34 KST.

타겟인포 DA의 Animation > Armor > Armor Focus Hold Duration에서 선택 부위 유지 시간을 초 단위로 설정한다. 기본 2초다.

## 아머 포커스 유지 시간과 배치 실패

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 10:39 KST.

아머 포커스에서 리드라인 패널이 배치되지 않아도 설정한 유지 시간 동안 코너스캔과 PP를 유지한다. 가까운 거리에서 아머 부위를 선택해 확인한다.

## 락온 포스트 프로세스 합성 순서

기준 develop / 1e8cfb117, 미커밋 변경 포함. 갱신 2026-11-27 11:02 KST.

아머 락온 중 회피, 공격, 피격 효과를 겹쳐 홀로그램이 유지되는지 확인한다. 락온 머티리얼의 Blendable Priority는 30이다.

## 락온 중 체력바 위치

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:25 KST.

Health > Placement > Lock On Health Placement에서 락온 중 Above Target 또는 Screen Top Center를 고른다. Final Health Placement는 스캔 종료 전환에 적용한다. 보스 조우 패널은 기존 중앙 상단 규칙을 유지한다.

## 상시 체력바 표시

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 22:27 KST.

타겟인포 DA의 Health > Placement > Always Show Health를 켜면 전투 상대 등록 또는 최초 락온 이후 중앙 상단 체력바가 유지된다. 락온 해제 후에도 표시하며 대상 사망·제거 시 정리한다. 상단 슬롯은 한 대상용이며 조우 보스가 우선이다.

## 상태별 체력·아머 게이지 폭

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:04 KST.

대상의 타겟인포 DA에서 Health > Gauge Width와 Armor > Gauge Width의 X/Y를 최소/최대 폭으로 편집한다. 기본 체력은 락온 100~800, 최종 100~1200이며, 아머는 락온 100~300, 합류 및 통합 100~800이다. 게이지 WBP의 Capacity Range로 최대 체력·아머 수치와 폭을 대응시킨다.

기준 develop / 9fb48257f, 미커밋 변경 포함. 갱신 2026-11-27 23:20 KST.

체력바는 Above Target이면 연출 폭을 유지하고 Screen Top Center에 배치될 때 배치 폭을 사용한다. 상시 상단 체력바는 배치 폭을 유지한다. 쉴드바는 리드라인에서 연출 폭을 쓰고 합류 시작 시 배치 폭으로 전환한다.
