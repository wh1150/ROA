# 스게봇 명령 휠 HUD 이식 안내

## 현재 상태

휠 도형을 `UTerSugetCommandWheelWidget`으로 분리했다. HUD 담당자는 이 위젯을 기존 HUD 안에 배치하고 컨트롤러에 등록하면 된다. 기존 휠과 중복으로 화면에 표시되지 않도록 기본 휠은 자동으로 숨긴다.

기본 노출 방식은 3번(오른쪽 휠 + 그라데이션 배경 블러)이다. 비교가 필요하면 `SugetWheelMode 1/2/3`으로 전환할 수 있다.

휠은 원형 고리, 선택 강조, 바깥 페이드, 번호, 가운데 선택 이름, 기울기 애니메이션을 직접 그린다. 플레이어·스게봇·카메라·Experience·블러 머티리얼을 참조하지 않는다. 다른 HUD에 넣어도 위젯 자체는 입력 모드를 변경하거나 화면에 자신을 추가하지 않는다.

이번 분리는 기존 HUD 에셋을 직접 수정하거나 새 UI 확장 태그를 등록하는 작업까지 포함하지 않는다. 기본 화면은 그대로 동작하도록 기존 어댑터가 새 휠을 자식으로 생성한다. 실제 1~4번 명령 기능은 아직 구현되어 있지 않다.

## 파일과 담당 범위

| 파일 | 담당 |
| --- | --- |
| `Source/TerGame/UI/Companion/TerSugetCommandWheelWidget.h/.cpp` | 독립 휠, 외부 데이터 API, 선택 이벤트 |
| `Source/TerGame/UI/Companion/TerSugetPingWidget.h/.cpp` | 기존 화면 어댑터. 기본 휠 배치, 조준점, 월드 핑, 배경 블러 |
| `Source/TerGame/Player/TerPlayerController.h/.cpp` | 실제 입력, 조준 지점 고정, 카메라 요청, 휠 개폐, HUD 위젯 등록 |
| `Content/Ter/UI/Materials/M_SugetWheelGradientBlur.uasset` | 3번 방식의 오른쪽 화면 블러. 독립 휠의 필수 에셋은 아님 |

`UTerSugetCommandWheelWidget`은 `TerGame` 모듈에 있다. 기존 `TerUI` 플러그인에 `TerGame` 의존성을 추가하지 말고, 게임 측 HUD WBP에서 이 위젯을 포함하는 방식으로 연결하면 된다.

## 권장 연결: 기존 게임 입력을 그대로 사용

### Blueprint 순서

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

### C++ 연결 예시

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

## 독립 위젯 API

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

## 이벤트와 명령 연결

| 이벤트 | 전달값 / 발생 시점 |
| --- | --- |
| `OnSelectionChanged(Index, Label)` | 선택 인덱스가 바뀔 때. 기울기 보간 중에도 갱신. 취소 영역 진입 또는 닫힘은 `-1`, 빈 텍스트 |
| `OnSelectionCommitted(Index, Label)` | 열린 휠에 확정 요청이 들어왔고 선택된 칸이 있을 때 |
| `OnSelectionCanceled()` | 취소 요청 또는 중앙 취소 영역에서의 확정 요청 |

4칸이면 인덱스 0/1/2/3이 각각 12시/3시/6시/9시에 해당한다. 표시 문구 `1번`과 인덱스 `0`을 혼동하지 않는다. 실제 명령을 연결할 때는 표시 문자열 대신 인덱스와 게임 측 명령 목록을 대응시킨다.

기존 컨트롤러를 사용하는 경우 좌클릭 해제는 확정/중앙 취소 이벤트를 보낸 뒤 휠을 닫고 조준을 종료한다. 우클릭·T키로 조준 종료·열린 휠에서 포커스 상실 등의 취소는 취소 이벤트를 보낸다. HUD 교체/등록 해제는 표시 교체만 수행하며 명령 취소 이벤트를 만들지 않는다.

`OnSelectionChanged(-1)`은 단순한 선택 해제 알림이므로 이를 명령 취소로 중복 처리하지 않는다. `SetWheelOpen(false)` 자체도 `OnSelectionCanceled`를 발생시키지 않는다. 컨트롤러에 등록한 상태에서 HUD가 별도로 `ConfirmSelection`을 호출하면 확정 이벤트가 중복될 수 있다.

이벤트는 로컬 UI 알림이다. 실제 스게봇 명령, 권한 확인, 서버 RPC는 이 위젯에 구현되어 있지 않다. 필요한 명령은 게임플레이 담당 코드에 연결한다.

## 배치와 기존 HUD 효과

휠은 **자신에게 배정된 영역의 정중앙**에 그려진다. 화면 오른쪽 배치는 부모 슬롯에서 설정한다. 기울기와 바깥 페이드까지 수용하려면 정사각형 한 변에 대략 `2 × 197 × 1.18 × RenderScale` 이상의 여유를 준다. 예를 들어 배율 1.0이면 약 465×465, 2.0이면 약 930×930 논리 단위다. 화면 해상도와 UMG DPI 배율을 함께 고려한다.

중앙은 투명한 구멍이며 불투명한 중앙 원이 없다. 위젯은 기본적으로 입력을 가로채지 않는다. 기존 드래그 입력을 유지하려면 부모 HUD도 게임 입력과 마우스 캡처를 유지해야 한다. CommonUI 호스트를 새로 만들 경우 Menu 전용 입력 모드로 전환하지 않는다.

기존 `UTerHUDSurfaceWidget`의 `HUDContent`에 포함시켜 공통 Retainer 효과를 적용할 수 있다. 이 경우 HUD 자체의 블러·색수차 등은 부모 효과이고, 월드 배경 블러와는 다른 효과다. 매 프레임 움직이는 강조와 기울기가 보이도록 Retainer의 갱신 설정도 함께 확인한다.

`TerUI`의 확장 지점을 사용할 때는 `UTerUIExtensionData`로 등록하는 **호스트 WBP** 안에 휠을 넣고, 호스트에서 위 등록 절차를 수행하면 된다. 기존 팀의 확장 태그와 레이어 정책은 유지한다. 새 태그나 별도 UI 정책은 이번 변경에서 만들지 않았다.

## 블러·조준점은 어디에 남아 있나

기존 `UTerSugetPingWidget`은 계속 조준점, 월드 핑, 1번 방식의 전체 블러와 3번 방식의 오른쪽 그라데이션 블러를 담당한다. 외부 휠을 등록해도 이 어댑터는 유지되며 **기본 휠만** 숨긴다.

기존 어댑터는 `AddToPlayerScreen(30)`으로 올라간다. 1번 방식의 `UBackgroundBlur`는 자신보다 아래에 합성된 UI도 흐릴 수 있으므로, 외부 휠이 포함된 HUD의 화면 레이어가 이 어댑터보다 위인지 확인한다. HUD 내부 Canvas의 자식 ZOrder만으로 서로 다른 화면 루트의 순서를 바꿀 수는 없다. 팀의 레이어 정책상 위 배치가 불가능하면 배경 블러를 HUD 호스트의 휠 아래 레이어로 이관해야 한다. 3번 방식의 후처리 블러는 월드 장면에 적용된다.

따라서 휠만 이식할 때 블러 머티리얼이나 카메라 코드를 복사할 필요가 없다. 배경 효과까지 HUD 체계로 통합하려면 이 어댑터의 표시 수명과 `ClearGradientBlur` 정리 경로를 별도로 이관해야 한다. 현재 3번 블러의 경계는 화면 X 비율 기준 `0.52~0.70`에 고정되어 있어, 외부 휠을 다른 위치로 옮겼다고 자동 추종하지는 않는다.

## 검증 상태와 인수 확인

이번 변경은 네이티브 C++ 및 UFUNCTION/델리게이트 선언을 추가한다. 프로젝트 지침에 따라 빌드·UBT·Live Coding·Blueprint 컴파일은 실행하지 않았다. 새 클래스를 에디터에서 사용하는 단계는 팀의 정상적인 빌드 및 에디터 재시작 이후에 진행해야 한다.

정적 검사에서는 기존 도형 그리기 코드의 이관, 원근 보정 선택 계산의 배율 독립성, 입력 기준 유지, 위젯의 게임플레이 참조 분리, 기본/외부 위젯 교체 경로를 확인했다. 변경 후 네이티브 빌드·Blueprint 배치·PIE 화면은 아직 검증되지 않았다.

빌드가 반영된 환경에서 다음을 확인한다.

- 외부 위젯 미등록 상태에서 기존 1/2/3번 방식의 배치·페이드·기울기·블러가 유지된다.
- 외부 휠을 등록하면 기본 휠이 사라지고 HUD 슬롯에 휠 하나만 표시된다.
- 2/3/4/8칸에서 첫 항목이 12시에 오며, 마우스 방향과 중앙 문구·강조·확정 이벤트가 일치한다.
- 드래그 12 미만에서는 휠이 열리지 않고, 휠을 연 뒤 중앙 84 안에서 놓으면 취소된다.
- 선택 후 조준 종료, 우클릭 취소, T키 종료, 포커스 상실 시 이벤트가 중복되지 않는다.
- HUD 제거 시 등록 해제되고 기본 휠로 복귀한다. 이전 HUD의 늦은 해제가 새 HUD의 등록을 해제하지 않는다.
- 해상도/DPI 변경 및 Retainer 적용 상태에서 가장자리 잘림과 기울기 갱신을 확인한다.
- 1번 방식에서 배경 블러가 외부 휠 자체를 흐리지 않는 화면 레이어 순서인지 확인한다.
