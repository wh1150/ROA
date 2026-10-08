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
