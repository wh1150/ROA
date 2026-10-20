# 스게봇 UI HUD 연결 가이드

스게봇 명령 휠과 화면 밖 위치 표시를 기존 HUD 시스템에 연결하는 통합 문서다.
두 위젯은 표시를 담당하고, `ATerPlayerController`가 게임 입력과 표시 데이터를 공급한다.
HUD는 위젯의 생성·배치·수명을 소유하며, 활성화 시 등록하고 비활성화·제거 시 같은 인스턴스를 해제한다.
각 위젯을 별도로 화면에 추가하지 않고 기존 HUD의 자식으로 포함한다.

| UI | 독립 위젯 | 등록 / 해제 / 조회 |
| --- | --- | --- |
| 명령 휠 | `UTerSugetCommandWheelWidget` | `RegisterSugetCommandWheelWidget` / `UnregisterSugetCommandWheelWidget` / `GetSugetCommandWheelWidget` |
| 화면 밖 위치 | `UTerSugetLocationWidget` | `RegisterSugetLocationWidget` / `UnregisterSugetLocationWidget` / `GetSugetLocationWidget` |

## 명령 휠

### 현재 상태

휠 도형을 `UTerSugetCommandWheelWidget`으로 분리했다. HUD 담당자는 이 위젯을 기존 HUD 안에 배치하고 컨트롤러에 등록하면 된다. 기존 휠과 중복으로 화면에 표시되지 않도록 기본 휠은 자동으로 숨긴다.

기본 노출 방식은 3번(오른쪽 휠 + 그라데이션 배경 블러)이다. 비교가 필요하면 `SugetWheelMode 1/2/3`으로 전환할 수 있다.

휠 전용 카메라 모드는 사용하지 않는다. 일반 지형에서는 조준 모드 진입·종료의 줌인·복귀를 유지한다.
일반 구조물/지형/공중을 클릭하면 버튼을 누르고 있는 동안 클릭한 월드 좌표를 카메라의 고정 조준점으로 사용한다.
휠이 열리기 전부터 적용하며, 플레이어가 좌우로 움직여도 같은 좌표를 계속 바라본다. 이 경우 전투 락온 대상은 변경하지 않는다.
단, 보스를 겨냥한 채 드래그하여 휠이 열리는 순간에는 그 보스에게 기존 전투 락온을 건다.
조준 중 보스를 감지할 때는 지형 Visibility 트레이스와 별도로 Enemy 객체를 조회하여, Visibility를 무시하는 보스도 인식한다.
최초 감지는 지형에 가려지지 않은 조준선상의 살아 있는 보스에 한정한다.
락온 대상은 좌클릭을 누른 시점에 감지한 보스다. 드래그가 12 논리 단위를 넘어 휠이 열릴 때 명시적 대상 락온을 요청한다.
대상 유효성·사망 여부와 기존 락온 획득 거리 `SearchRadius`를 따르며, 실패하면 조준 모드를 유지한다.
락온에 성공해도 조준 카메라 요청을 유지한다. 기존 조준 모드의 줌·FOV·어깨 구도를 유지하며, 시선 회전은 일반 클릭이면 고정 월드 좌표, 보스 락온이면 대상의 현재 위치를 따른다.
따라서 드래그 시 일반 락온 카메라 거리로 빠지지 않으며, 조준점도 이동하는 락온 위치로 갱신된다. 별도 휠 카메라 모드는 추가하지 않는다.
휠 조작 중 보스 락온이 활성화된 동안 핑 조준점은 숨긴다. 일반 구조물의 고정 조준점은 유지한다.
HUD에서 조준점을 별도로 그린다면 컨트롤러의 `Is Suget Wheel Lock On Active`가 true일 때 동일하게 숨긴다.
휠을 조작하는 동안 일반 락온 대상 전환 입력은 차단한다.
버튼 해제·취소·조준 종료 후에도 드래그로 획득한 보스 락온은 유지한다. 원래 락온이 없었거나 다른 대상이었다고 이전 상태로 복구하지 않는다.
이후 락온 해제는 수동 해제·대상 사망/소멸·유지 거리 `BreakDistance` 초과 등 기존 전투 락온 규칙을 따른다.
드래그 없이 짧게 클릭하거나 일반 지형/공중을 겨냥한 경우에는 기존 핑 동작을 유지한다.
별도 보스 조준 추적 카메라나 핑 확정 후 스게봇이 보스를 추격하는 명령은 추가하지 않는다.
`ETerSugetWheelPresentation::CameraShift`라는 기존 열거형 이름은 BP 저장값 호환을 위해 유지하며, 현재는 오른쪽 휠 표시 방식을 뜻한다.

휠은 원형 고리, 선택 강조, 바깥 페이드, 번호, 가운데 선택 이름, 기울기 애니메이션을 직접 그린다. 플레이어·스게봇·카메라·Experience·블러 머티리얼을 참조하지 않는다. 다른 HUD에 넣어도 위젯 자체는 입력 모드를 변경하거나 화면에 자신을 추가하지 않는다.

이번 분리는 기존 HUD 에셋을 직접 수정하거나 새 UI 확장 태그를 등록하는 작업까지 포함하지 않는다. 기본 화면은 그대로 동작하도록 기존 어댑터가 새 휠을 자식으로 생성한다. 실제 1~4번 명령 기능은 아직 구현되어 있지 않다.

### 파일과 담당 범위

| 파일 | 담당 |
| --- | --- |
| `Source/TerGame/UI/Companion/TerSugetCommandWheelWidget.h/.cpp` | 독립 휠, 외부 데이터 API, 선택 이벤트 |
| `Source/TerGame/UI/Companion/TerSugetPingWidget.h/.cpp` | 기존 화면 어댑터. 기본 휠 배치, 조준점, 월드 핑, 배경 블러 |
| `Source/TerGame/Player/TerPlayerController.h/.cpp` | 실제 입력, 조준 지점 고정, 조준 줌인 요청, 휠 개폐, HUD 위젯 등록 |
| `Content/Ter/UI/Materials/M_SugetWheelGradientBlur.uasset` | 3번 방식의 오른쪽 화면 블러. 독립 휠의 필수 에셋은 아님 |

`UTerSugetCommandWheelWidget`은 `TerGame` 모듈에 있다. 기존 `TerUI` 플러그인에 `TerGame` 의존성을 추가하지 말고, 게임 측 HUD WBP에서 이 위젯을 포함하는 방식으로 연결하면 된다.

### 권장 연결: 기존 게임 입력을 그대로 사용

#### Blueprint 순서

1. `TerSugetCommandWheelWidget`을 부모로 하는 Widget Blueprint를 만든다. 예: `WBP_SugetCommandWheel`.
2. 기존 HUD의 Canvas/Overlay에 그 위젯을 자식으로 배치한다. 화면에는 기존 HUD의 생성 경로만 사용한다. 휠에 별도로 `AddToViewport`나 `AddToPlayerScreen`을 호출할 필요가 없다.
3. 휠의 슬롯에 명시적인 크기를 준다. 내용 기반 Auto Size만 사용하면 커스텀 그리기의 크기가 슬롯에 자동 반영되지 않는다.
4. HUD가 준비되면 `Get Owning Player`를 `TerPlayerController`로 캐스트한다. 자식 휠도 같은 Owning Player를 가져야 한다. 직접 Create Widget하는 경우 Owning Player에 그 컨트롤러를 지정한다.
5. 휠의 `On Selection Changed`, `On Selection Committed`, `On Selection Canceled`에 필요한 이벤트를 연결한다.
6. 위치·크기를 설정한 뒤 컨트롤러의 `Register Suget Command Wheel Widget`에 자식 휠 인스턴스를 전달한다. 등록 직후 현재 개폐 상태와 데이터가 동기화된다.
7. HUD가 제거될 때 `Unregister Suget Command Wheel Widget`에 같은 인스턴스를 전달하고 이벤트 바인딩을 해제한다. 활성화/비활성화를 반복하는 HUD라면 해당 수명에 맞춰 등록·해제한다. 등록을 해제하면 기본 휠로 돌아간다.

등록 이후에는 컨트롤러가 선택지·누적 드래그·개폐 상태·클릭 해제 시 확정 호출을 공급한다. HUD에서 같은 입력을 다시 처리하거나 휠의 데이터 공급 함수를 매 Tick 중복 호출하지 않는다. 선택지의 원본은 컨트롤러의 `SugetCommandLabels`다.

등록 확인이 필요하면 `Get Suget Command Wheel Widget`의 반환값이 전달한 인스턴스와 같은지 확인한다. Owning Player가 다른 위젯의 등록 요청은 무시한다.

컨트롤러는 휠의 **슬롯 위치·크기·RenderScale을 변경하지 않는다.** HUD 담당자가 자유롭게 배치할 수 있다. 기존 `SugetWheelMode 1/2/3`은 기본 휠의 배치와 배경 효과 프리셋이며, 등록된 외부 휠의 위치까지 자동 이동시키지는 않는다.

#### C++ 연결 예시

기존 HUD 클래스에 `BindWidget`으로 받은 자식 휠이 있다고 가정한 코드다. 아래 코드를 새 HUD 생성 경로로 별도 실행하는 방식은 아니다.

```cpp
#include "UI/Companion/TerSugetCommandWheelWidget.h"
#include "Player/TerPlayerController.h"

// 기존 HUD 헤더의 멤버:
// UPROPERTY(meta=(BindWidget))
// TObjectPtr<UTerSugetCommandWheelWidget> CommandWheel;

// HUD가 생성/활성화된 뒤:
CommandWheel->SetWheelRenderScale(1.0f);
CommandWheel->SetCaptionBelowCenter(false);
if (ATerPlayerController* PC = Cast<ATerPlayerController>(GetOwningPlayer()))
{
    PC->RegisterSugetCommandWheelWidget(CommandWheel);
}

// HUD가 제거/비활성화될 때:
if (ATerPlayerController* PC = Cast<ATerPlayerController>(GetOwningPlayer()))
{
    PC->UnregisterSugetCommandWheelWidget(CommandWheel);
}
```

제거되는 예전 HUD가 늦게 해제 요청을 보내더라도, 등록된 인스턴스가 다르면 무시한다. 컨트롤러가 외부 위젯 참조를 보관하므로 HUD 제거 시 해제 호출을 반드시 짝지어야 한다.

### 독립 위젯 API

기존 컨트롤러에 등록하지 않고 다른 호스트에서 사용할 수도 있다. 그 경우 아래 API를 호스트가 직접 호출한다.

| 함수 | 의미 |
| --- | --- |
| `SetLabels(InLabels)` | `FText` 목록. 최소 2칸이며 부족한 칸은 빈 텍스트로 채운다. 첫 항목은 항상 12시, 이후 시계 방향 |
| `SetDragOffset(InOffset)` | 휠 조작 시작점부터 누적한 드래그 이동량. DPI 보정된 논리 단위, 오른쪽 +X / 아래쪽 +Y |
| `SetWheelOpen(bOpen)` | 열면 HitTestInvisible, 닫으면 Collapsed. 닫을 때 이동량과 기울기도 초기화 |
| `SetWheelRenderScale(InScale)` | 도형 배율. 기본 2.0, 최솟값 0.1. 슬롯의 크기를 자동 변경하지 않음 |
| `SetCaptionBelowCenter(bBelow)` | false: 선택 이름을 중앙에 표시. true: 중앙 조준점을 비우도록 이름만 아래로 이동 |
| `GetSelectedIndex()` | 선택 중인 0 기반 인덱스. 닫혀 있거나 취소 영역이면 -1 |
| `ConfirmSelection()` | 열린 상태에서 현재 선택을 확정 이벤트로 전달. 취소 영역이면 취소 이벤트. 위젯은 직접 닫지 않음 |
| `CancelSelection()` | 열린 상태에서 취소 이벤트 전달. 위젯을 닫거나 카메라를 변경하지 않음 |

독립 사용 순서: `SetLabels` → `SetWheelOpen(true)` → 이동할 때 `SetDragOffset` → 버튼 해제 시 `ConfirmSelection` → `SetWheelOpen(false)`. 우클릭 등의 취소는 `CancelSelection` → `SetWheelOpen(false)` 순서다.

`SetDragOffset`에는 커서의 절대 화면 좌표를 전달하지 않는다. 현재 게임 입력은 MouseX/MouseY 이동량을 ViewportScale로 나눠 누적한다. 화면상의 휠 위치와 입력 시작점은 별개이므로, 오른쪽 휠로 커서를 순간 이동시킬 필요가 없다.

선택 취소 반경은 논리 단위 `84`이고, 도형 배율을 바꿔도 입력 감도와 취소 반경은 유지된다. 기본 컨트롤러는 드래그 거리가 `12` 이상일 때 휠을 표시하며 누적 이동량을 `360`으로 제한한다. 이 두 입력 규칙은 독립 위젯 내부에 포함되어 있지 않다.

### 이벤트와 명령 연결

| 이벤트 | 전달값 / 발생 시점 |
| --- | --- |
| `OnSelectionChanged(Index, Label)` | 선택 인덱스가 바뀔 때. 기울기 보간 중에도 갱신. 취소 영역 진입 또는 닫힘은 `-1`, 빈 텍스트 |
| `OnSelectionCommitted(Index, Label)` | 열린 휠에 확정 요청이 들어왔고 선택된 칸이 있을 때 |
| `OnSelectionCanceled()` | 취소 요청 또는 중앙 취소 영역에서의 확정 요청 |

4칸이면 인덱스 0/1/2/3이 각각 12시/3시/6시/9시에 해당한다. 표시 문구 `1번`과 인덱스 `0`을 혼동하지 않는다. 실제 명령을 연결할 때는 표시 문자열 대신 인덱스와 게임 측 명령 목록을 대응시킨다.

기존 컨트롤러를 사용하는 경우 좌클릭 해제는 확정/중앙 취소 이벤트를 보낸 뒤 휠을 닫고 조준을 종료한다. 우클릭·T키로 조준 종료·열린 휠에서 포커스 상실 등의 취소는 취소 이벤트를 보낸다. HUD 교체/등록 해제는 표시 교체만 수행하며 명령 취소 이벤트를 만들지 않는다.

`OnSelectionChanged(-1)`은 단순한 선택 해제 알림이므로 이를 명령 취소로 중복 처리하지 않는다. `SetWheelOpen(false)` 자체도 `OnSelectionCanceled`를 발생시키지 않는다. 컨트롤러에 등록한 상태에서 HUD가 별도로 `ConfirmSelection`을 호출하면 확정 이벤트가 중복될 수 있다.

이벤트는 로컬 UI 알림이다. 실제 스게봇 명령, 권한 확인, 서버 RPC는 이 위젯에 구현되어 있지 않다. 필요한 명령은 게임플레이 담당 코드에 연결한다.

### 배치와 기존 HUD 효과

휠은 **자신에게 배정된 영역의 정중앙**에 그려진다. 화면 오른쪽 배치는 부모 슬롯에서 설정한다. 기울기와 바깥 페이드까지 수용하려면 정사각형 한 변에 대략 `2 × 197 × 1.18 × RenderScale` 이상의 여유를 준다. 예를 들어 배율 1.0이면 약 465×465, 2.0이면 약 930×930 논리 단위다. 화면 해상도와 UMG DPI 배율을 함께 고려한다.

중앙은 투명한 구멍이며 불투명한 중앙 원이 없다. 위젯은 기본적으로 입력을 가로채지 않는다. 기존 드래그 입력을 유지하려면 부모 HUD도 게임 입력과 마우스 캡처를 유지해야 한다. CommonUI 호스트를 새로 만들 경우 Menu 전용 입력 모드로 전환하지 않는다.

기존 `UTerHUDSurfaceWidget`의 `HUDContent`에 포함시켜 공통 Retainer 효과를 적용할 수 있다. 이 경우 HUD 자체의 블러·색수차 등은 부모 효과이고, 월드 배경 블러와는 다른 효과다. 매 프레임 움직이는 강조와 기울기가 보이도록 Retainer의 갱신 설정도 함께 확인한다.

`TerUI`의 확장 지점을 사용할 때는 `UTerUIExtensionData`로 등록하는 **호스트 WBP** 안에 휠을 넣고, 호스트에서 위 등록 절차를 수행하면 된다. 기존 팀의 확장 태그와 레이어 정책은 유지한다. 새 태그나 별도 UI 정책은 이번 변경에서 만들지 않았다.

### 블러·조준점은 어디에 남아 있나

기존 `UTerSugetPingWidget`은 계속 조준점, 월드 핑, 1번 방식의 전체 블러와 3번 방식의 오른쪽 그라데이션 블러를 담당한다. 외부 휠을 등록해도 이 어댑터는 유지되며 **기본 휠만** 숨긴다.

기존 어댑터는 `AddToPlayerScreen(30)`으로 올라간다. 1번 방식의 `UBackgroundBlur`는 자신보다 아래에 합성된 UI도 흐릴 수 있으므로, 외부 휠이 포함된 HUD의 화면 레이어가 이 어댑터보다 위인지 확인한다. HUD 내부 Canvas의 자식 ZOrder만으로 서로 다른 화면 루트의 순서를 바꿀 수는 없다. 팀의 레이어 정책상 위 배치가 불가능하면 배경 블러를 HUD 호스트의 휠 아래 레이어로 이관해야 한다. 3번 방식의 후처리 블러는 월드 장면에 적용된다.

따라서 휠만 이식할 때 블러 머티리얼이나 카메라 코드를 복사할 필요가 없다. 배경 효과까지 HUD 체계로 통합하려면 이 어댑터의 표시 수명과 `ClearGradientBlur` 정리 경로를 별도로 이관해야 한다. 현재 3번 블러의 경계는 화면 X 비율 기준 `0.52~0.70`에 고정되어 있어, 외부 휠을 다른 위치로 옮겼다고 자동 추종하지는 않는다.

### 검증 상태와 인수 확인

이번 변경은 네이티브 C++ 및 UFUNCTION/델리게이트 선언을 추가한다. 프로젝트 지침에 따라 빌드·UBT·Live Coding·Blueprint 컴파일은 실행하지 않았다. 새 클래스를 에디터에서 사용하는 단계는 팀의 정상적인 빌드 및 에디터 재시작 이후에 진행해야 한다.

정적 검사에서는 기존 도형 그리기 코드의 이관, 원근 보정 선택 계산의 배율 독립성, 입력 기준 유지, 위젯의 게임플레이 참조 분리, 기본/외부 위젯 교체 경로를 확인했다. 변경 후 네이티브 빌드·Blueprint 배치·PIE 화면은 아직 검증되지 않았다.

빌드가 반영된 환경에서 다음을 확인한다.

- 외부 위젯 미등록 상태에서 기존 1/2/3번 방식의 배치·페이드·기울기·블러가 유지된다.
- 외부 휠을 등록하면 기본 휠이 사라지고 HUD 슬롯에 휠 하나만 표시된다.
- 2/3/4/8칸에서 첫 항목이 12시에 오며, 마우스 방향과 중앙 문구·강조·확정 이벤트가 일치한다.
- 드래그 12 미만에서는 휠이 열리지 않고, 휠을 연 뒤 중앙 84 안에서 놓으면 취소된다.
- 선택 후 조준 종료, 우클릭 취소, T키 종료, 포커스 상실 시 이벤트가 중복되지 않는다.
- 보스를 겨냥해 드래그하면 휠이 열리는 순간 해당 보스에게 전투 락온이 적용된다. 조준 줌/FOV/어깨 구도를 유지한 채 보스 이동과 플레이어 좌우 이동을 따라 바라보는지 확인한다.
- 보스 휠 락온 중에는 핑 조준점이 숨겨지고, 일반 구조물 고정 조준점에는 해당 숨김 조건이 적용되지 않는지 확인한다.
- 일반 구조물을 클릭한 채 좌우 이동하면 클릭한 월드 지점을 계속 바라본다. 휠이 열리기 전과 후 모두 조준 줌을 유지하며, 버튼 해제·취소 후에는 고정 조준이 남지 않는다.
- 벽 뒤의 보스·사망한 보스·획득 거리 밖의 보스는 자동 전투 락온하지 않는다. 일반 지형/공중 클릭은 카메라의 월드 지점 고정만 적용하고 전투 락온 대상을 변경하지 않는다.
- 휠 조작 중에는 일반 시점 입력으로 대상이 바뀌지 않으며, 버튼 해제·우클릭·T키·포커스 상실 후에도 획득한 보스 락온이 유지된다.
- 원래 락온이 없었거나 다른 대상 A를 락온하던 경우에도 기능 종료 후 새 보스가 유지된다. 대상 사망/소멸·유지 거리 초과 등 기존 해제 조건은 정상 적용된다.
- HUD 제거 시 등록 해제되고 기본 휠로 복귀한다. 이전 HUD의 늦은 해제가 새 HUD의 등록을 해제하지 않는다.
- 해상도/DPI 변경 및 Retainer 적용 상태에서 가장자리 잘림과 기울기 갱신을 확인한다.
- 1번 방식에서 배경 블러가 외부 휠 자체를 흐리지 않는 화면 레이어 순서인지 확인한다.

## 화면 밖 위치 표시

플레이어에게 등록된 스게봇이 350cm 이상 떨어지고 화면 밖에 있을 때만 얼굴·방향 화살표와 `N m`를 표시한다.
거리는 플레이어 Pawn과 스게봇 사이의 3차원 거리이며 cm를 m로 변환한다.
화면 안에 들어오면 숨기며, 카메라 바로 뒤의 대상은 아래쪽으로 표시한다.
ESC/패드 Start 일시정지 메뉴와 시스템 설정에서는 숨기고 게임으로 복귀하면 다시 표시한다.
핑 목적지와 명령은 취소하지 않는다. 스캔 실행 여부, 타깃 마커 수명과 외곽선에 의존하지 않는다.

표시 시작 거리는 컨트롤러 BP의 `Ter | Companion | Location > SugetLocationMinDistance`에서 설정한다.
색과 폰트는 위치 위젯 BP의 `Suget | Location > MarkerColor`, `MarkerFont`에서 설정한다.

### 담당 범위

`UTerSugetLocationWidget`은 얼굴·방향 화살표·거리를 그리는 독립 위젯이다.
플레이어, 스게봇, 월드, 카메라, 스캔, 입력, Experience를 조회하지 않는다.
위젯은 자신을 화면에 추가하거나 게임을 일시정지하지 않는다.

`ATerPlayerController`가 활성 스게봇과 카메라를 조회하고 월드 위치를 화면에 투영한다.
화면 안 여부, 거리 제한, ESC 메뉴 상태를 판정한 다음 표시 데이터만 전달한다.
색과 폰트는 위치 위젯 BP 기본값에서 설정한다. 별도 얼굴 텍스처는 필요하지 않다.
기존 `WBP_SugetScanMarker`의 실제 기본값은 350cm, 청록색 `(0.1, 0.8, 1, 1)`,
폰트 `/Game/Ter/UI/Fonts/FNT_Presentation`이었다. 거리와 색 기본값은 유지했다.
같은 글꼴을 쓰려면 새 위치 위젯 WBP의 `MarkerFont`에 `FNT_Presentation`을 지정한다.
미지정 시 엔진 기본 폰트를 사용하며, HUD 등록 전의 네이티브 기본 위치 위젯도 이 폰트를 사용한다.

| 파일 | 역할 |
| --- | --- |
| `Source/TerGame/UI/Companion/TerSugetLocationWidget.h/.cpp` | 표시 데이터 수신, 얼굴·거리·화살표 그리기 |
| `Source/TerGame/Player/TerPlayerController.h/.cpp` | 데이터 계산, HUD 등록, 기본 위젯과 중복 방지, 메뉴 숨김 |

위젯은 `TerGame` 모듈에 있다. `TerUI` 플러그인에 게임 모듈 의존성을 추가하지 말고 게임 측 HUD WBP에서 포함한다.
기존 HUD 에셋이나 Experience의 UI 확장 태그는 이번 작업에서 변경하지 않았다.

### Blueprint 연결

1. `TerSugetLocationWidget`을 부모로 하는 WBP를 만들거나, HUD Designer에 해당 위젯을 자식으로 추가한다.
2. 위치 위젯은 HUD의 전체 화면 영역을 채우도록 배치한다. Canvas라면 앵커 `(0,0)~(1,1)`, 오프셋 0으로 둔다. 크기를 내용에 맞추는 옵션은 끈다.
3. HUD가 생성·활성화되면 `Get Owning Player`를 `TerPlayerController`로 캐스팅하고 `Register Suget Location Widget`에 **자식 위치 위젯**을 전달한다.
4. HUD가 제거·비활성화되면 같은 인스턴스로 `Unregister Suget Location Widget`을 호출한다. 단순 비활성화에도 해제가 필요하다.
5. `Get Suget Location Widget`이 전달한 인스턴스를 반환하는지 확인한다.

등록된 외부 위젯은 HUD가 소유한다. 컨트롤러는 외부 위젯의 부모, 슬롯, 위치, 크기와 수명을 변경하지 않는다.
컨트롤러가 표시 여부를 `Collapsed` / `HitTestInvisible`로 갱신하므로, 별도 HUD 표시 정책은 부모 컨테이너에서 적용한다.
작은 영역 안에 배치하면 그 영역의 가장자리에 표시되므로 원래 화면 가장자리 동작을 유지하려면 전체 화면을 채워야 한다.

외부 위젯이 등록되면 기본 위치 위젯을 숨기며, 등록 해제 시 기본 표시로 돌아간다.
외부 위젯을 먼저 등록한 경우 기본 위젯은 생성하지 않는다.
스게봇이 없어도 HUD 등록은 가능하고, 이후 활성 스게봇이 생기면 데이터가 공급된다.
다른 플레이어 소유 위젯은 등록하지 않으며, 교체된 이전 HUD의 늦은 해제 요청은 새 등록에 영향을 주지 않는다.
HUD 제거 전에 반드시 등록을 해제해야 컨트롤러의 참조가 해제된다.

```cpp
#include "Player/TerPlayerController.h"
#include "UI/Companion/TerSugetLocationWidget.h"

// 기존 HUD의 BindWidget 자식 LocationMarker를 등록한다.
if (ATerPlayerController* PC = Cast<ATerPlayerController>(GetOwningPlayer()))
{
    PC->RegisterSugetLocationWidget(LocationMarker);
}

// HUD 제거/비활성화 시:
if (ATerPlayerController* PC = Cast<ATerPlayerController>(GetOwningPlayer()))
{
    PC->UnregisterSugetLocationWidget(LocationMarker);
}
```

### 컨트롤러 없이 독립 사용

`SetMarkerData(InDirection, InDistanceMeters, bVisible)`만 호출하면 된다.

- `InDirection`: 카메라 기준 2D 방향. 오른쪽 +X, 아래쪽 +Y. 내부에서 정규화한다. 0 벡터는 아래쪽으로 표시한다.
- `InDistanceMeters`: 미터 단위 실수. 화면에는 반올림한 `N m`로 표시한다.
- `bVisible`: 호스트가 결정한 표시 여부. false면 위젯을 Collapsed로 숨긴다.

방향은 월드 좌표나 커서의 절대 위치가 아니다. 예: `(1,0)` 오른쪽, `(-1,0)` 왼쪽, `(0,-1)` 위쪽.
호스트는 실제 타깃의 화면 안/밖 여부와 메뉴 상태를 판정해야 한다.
컨트롤러에 등록했다면 HUD에서 매 Tick 이 함수를 중복 호출하지 않는다.

### 검증 범위

- 위젯의 게임플레이 조회 의존성 제거, 등록·교체·해제 경로와 메뉴 숨김 호출부를 정적으로 확인했다.
- AGENTS.md의 빌드 금지 지침에 따라 이번 변경의 C++ 빌드, Blueprint 컴파일, PIE와 패키징은 실행하지 않았다.
- 빌드 후 전체 화면 HUD 등록 → 기본 표시 중복 없음 → 화면 안 숨김 → ESC 및 설정창 숨김 → 복귀 → HUD 해제 후 기본 표시 복구를 확인해야 한다.
