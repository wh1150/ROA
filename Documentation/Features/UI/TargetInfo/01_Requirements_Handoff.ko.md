# 락온 대상 정보 HUD — 요구사항 및 인수인계

현재 요구사항의 기준 문서다. 구현 상태는 [개발 진행도](03_Development_Progress.ko.md),
코드 계약은 [AI 개발 명세](02_AI_Implementation_Spec.ko.md)를 참조한다.

## 목적과 소유권

플레이어가 선택한 몬스터와 장갑 부위의 이름·체력·표식을 화면 HUD로 표시한다.
주요 개발 대상은 HUD이며, 대상 탐색과 카메라 제어는 별도의 러프 락온 책임이다.

| 대상 | 책임 |
|---|---|
| 플레이어 | 대상 선택·해제 요청, HUD 생성·소유, 표시 토글 |
| 몬스터의 TerTargetInfoComponent | 이름·러프 체력·추적 메시 정보 공급 |
| TerTargetInfoWidget / WBP | 정보 구독, 화면 투영, 배치, 표시 |
| 게임 체력 시스템 담당자 | 실제 GAS HP 연결. 현재 HUD는 임시 SetHealth 데이터를 읽음 |

## 현재 배치 규칙

1. 이름·체력 패널은 처음에 몬스터 렌더 바운드 우상단에 표시한다.
2. 수평 위치는 정적으로 유지한다. 최대 수평 거리보다 벌어진 **초과분만** 보간 보정한다.
   최대 거리 200px에서 실제 간격이 230px이면 필요한 보정은 30px이다.
3. 몬스터가 오른쪽으로 이동해 패널이 좌상단이 되어도 우측으로 강제 재배치하지 않는다.
4. 높이(Z에 대응하는 화면 세로 위치)는 독립적으로 몬스터 바운드 상단을 따라간다.
   위쪽 공간이 부족하면 밀려나고, 공간이 돌아오면 수평 위치를 최대한 유지하며 올라간다.
5. 정보 패널은 몬스터와 로컬 플레이어의 보이는 메시 바운드를 가리지 않는다.
   BP로 등록한 Actor·Widget 회피 영역도 함께 검사해 최소 거리로 밀어낸다. 접촉만으로 숨기지 않는다.
6. 상단 복귀 경로가 캐릭터를 가로지르면 안전한 측면으로 먼저 이동한다.
7. 화면 높이 중앙 50%는 고정 배치 위치가 아닌 안전 영역이다. 위·아래 제외 비율은 BP에서 조절한다.
8. 대상 교체는 즉시 새 배치로 초기화한다. 해제하면 표식과 정보도 지운다.

현재는 바운드 무효·전체 화면 이탈·패널을 담을 공간 부족·안전한 배치 공간 없음에서 숨긴다.
좌우 화살표와 상하 이탈의 중앙 상단 대체 정보는 P4에서 구현한다.

## 바운드와 장갑 계약

몬스터는 명시적으로 지정한 가시 메시 바운드를 합친다. 무기·캡슐·이펙트는 자동 포함하지 않는다.
플레이어는 로컬 Owning Player의 Pawn에 속한 가시 메시를 사용한다.
숨겨진 Pawn, OwnerNoSee/HiddenInGame 메시와 캡슐은 플레이어 회피 영역에서 제외한다.

장갑은 P3에서 구현한다. 시작 본과 자식 본을 묶고 Physics Asset 형상을 우선 사용하며,
부족한 영역은 본 기준 로컬 박스로 보완한다. 스키닝 버텍스 전체를 매 프레임 읽지 않는다.
부위의 월드 높이를 몬스터 실제 높이에 대한 비율로 계산해 현재 몬스터 화면 바운드에 대응시킨다.
장갑 배치 높이는 몬스터 높이를 넘지 않는다. 수평 정적 유지·초과분 보정·캐릭터 회피를 적용하고,
세로는 부위 높이 비율을 갱신한다. 전체 적 정보를 우선 배치하며, 장갑 높이가 같으면 왼쪽 장갑이 위다.

## 표식 연출과 후속 이탈 규칙

- 공통 표식: 대기 → 점 → 원 → 둥근 네모 → 네모 → 리드라인·정보 → N초 유지 → 점으로 축소.
  축소 후에도 정보·리드라인은 유지한다. 유지 시간은 각 항목의 네모 완성부터 센다.
- 전체 적 네모 완성 후 장갑 순서를 한 번 섞어 간격을 두고 시작한다. 배치 우선순위와는 별개다.
- 리드라인은 가까운 패널 모서리로 대각선 → 가로선 순서로 연결한다. 가로선이 뒤로 접히면 대각선 각도를 높인다.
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
3. 플레이어에서 `/Game/Ter/UI/TargetInfo/WBP_TargetInfoHUD`를 Create Widget한다.
   Owning Player를 지정하고 Add to Player Screen한 뒤 HUD 참조를 보관한다.
4. HUD의 `Set Lock On Target`에 몬스터 컴포넌트를 전달한다. 해제는 `Clear Lock On Target`이다.
5. 데이터 변경은 컴포넌트의 `Set Health`, `Set Display Name`을 사용한다.
   이름·체력·체력바는 C++이 갱신하므로 별도 BP 이벤트가 필요하지 않다.
6. Tab 토글은 WBP Class Defaults의 `Toggle Input Action`을 `/Game/GASP/Input/IA_LockOn`으로 지정한다.
   플레이어에 `IMC_Sandbox`가 활성화되어 있어야 한다. Started에서 한 번 토글하며 대상은 유지한다.
   BP의 `Set Target Info Enabled`, `Toggle Target Info`로도 제어할 수 있다.
7. 추후 Experience의 `TerUIExtensionData`에 `Ter.UI.Extension.HUD.Full`로 등록할 수 있다.
   직접 생성과 Extension 등록을 동시에 하지 않는다. 기존 Experience 등록은 자동 수정하지 않았다.

### BP 설정과 Designer

| 설정 | 기본값 | 의미 |
|---|---|---|
| Info Gap | 24px | 몬스터·플레이어·추가 회피 영역과 패널의 최소 화면 간격 |
| Info Follow Distance | 200px | 수평 간격 최대값. 초과분만 이동 |
| Info Follow Speed | 10 | 수평 보정·세로 보간 속도. 0은 즉시 적용 |
| Top / Bottom Excluded Ratio | 각각 0.25 | 화면 위·아래 안전 여백 |
| Marker Color / Thickness | 청록 / 2px | 표식과 리드라인 스타일 |
| Marker Stage Duration | 0.15초 | 점·원·둥근 네모·네모 단계별 시간 |
| Marker Hold Duration | 2초 | 네모 완성부터 축소 시작까지 |
| Marker Shrink Duration | 0.25초 | 네모→둥근 네모→원→점 전체 시간 |
| Leader Material | M_TargetInfoLeader | 대각선/가로선 전용 UI 머티리얼 |
| Leader Blink Duration | 0.3초 | 표시/숨김 전환의 두 번 블링크 시간. 0은 즉시 전환 |
| Marker Transition Curve | 미지정(선형) | 시작 연출 각 단계의 진행률 커브 |
| Marker Shrink Curve | 미지정(선형) | 역순 축소 전체의 진행률 커브 |
| Marker Material | M_TargetInfoMarker | UI 도메인의 표식 머티리얼 |
| Target Info Enabled | false | 처음에는 숨김. 첫 Tab으로 표시 |

전체 화면 Canvas의 직접 자식 `InfoPanel`은 Border다. 내부 디자인은 WBP에서 편집한다.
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

P2는 전체 적 표식과 리드라인에 적용된다. 장갑·화살표는 후속 단계다. 실행 검증 상태는 진행도 문서에서 확인한다.

## P2 사용법

기존 WBP_TargetInfoHUD에 Marker Material을 연결해 두었다. 에디터를 새 DLL로 다시 실행하고
기존 Set Lock On Target을 호출하면 점 → 원 → 둥근 네모 → 네모가 자동 재생된다.
네모 완성 시 이름·체력·리드라인이 표시된다. 2초 뒤 표식만 점으로 축소된다.
WBP Class Defaults의 Marker Stage/Hold/Shrink Duration으로 시간을 조절한다. 0은 해당 단계를 건너뛴다.
시작 연출은 HUD 인스턴스당 최초 표시 1회만 재생한다. 대상 교체·재설정과 체력 갱신으로 반복하지 않는다.
첫 Tab 표시에서는 시작 연출을 재생한다. 이후 Tab 재표시는 즉시 점 상태로 전환하고 리드라인만 블링크하며 나타난다.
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
정보 패널 배치에만 적용하며 표식/리드라인 경로는 회피하지 않는다. 회피 공간이 없으면 기존처럼 정보를 숨긴다.

### 마커 커브 설정

WBP Class Defaults에서 Marker Transition Curve / Marker Shrink Curve에 CurveFloat 에셋을 지정한다.
커브 X는 정규화 시간 0~1, Y는 변형 진행률 0~1이다. 첫 키 (0,0), 마지막 키 (1,1)을 권장한다.
미지정은 선형이며 Y값은 0~1로 제한한다. 커브의 완만한 구간은 느리게, 가파른 구간은 빠르게 변형된다.
전체 재생 시간은 Stage/Hold/Shrink Duration으로 설정한다. Hold 시간은 커브가 아닌 유지 시간 설정을 따른다.
Shrink 커브의 진행률 0~1/3은 네모→둥근 네모, 1/3~2/3은 둥근 네모→원,
2/3~1은 원→점이다. 진행률을 역행시키는 커브는 변형도 역행하므로 순서 유지에는 증가 커브를 사용한다.

### 리드라인 머티리얼

리드라인은 `/Game/Ter/UI/TargetInfo/M_TargetInfoLeader` UI/Translucent 머티리얼로 그린다.
WBP Class Defaults의 Leader Material로 교체할 수 있다. 기본값은 C++에서 지정해 기존 WBP도 상속한다.
별도 Image를 추가하지 않는다. C++은 연결점 좌표를 계산하고 전용 MID/Slate Brush로 머티리얼을 표시한다.
색상과 두께는 기존 Marker Color / Marker Thickness를 공유한다. 블링크는 표시 알파를 제어한다.
머티리얼을 수정해 리드라인 스타일을 바꿀 수 있다. 교체 머티리얼은 AI 명세의 파라미터 이름을 유지한다.
