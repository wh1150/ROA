# HUD 배치·레이어·월드 시간 상세 설계

## 요구와 책임

가독성을 위해 타겟 렌더박스 중앙 기준의 아머 사분면을 우선하며 재배치를 최소화한다.
공간 부족 시 다른 사분면을 허용하되 높이를 보존한다. UI 계층과 정렬은 BP만 결정한다.

## 배치

TerTargetInfoWidget.UpdateArmorWidgets는 ArmorIndex 순으로 안정적인 충돌 우선순위를 유지한다.
예약 영역은 실제 패널 사각형이며 화면 너비 전체의 높이 띠를 예약하지 않는다.
UpdateInfoPlacement의 아머 후보 탐색은 현재 유효한 사분면 위치를 유지한 뒤,
선호 사분면 → 같은 높이의 다른 쪽 → 높이 조정 순으로 처리한다.
후보 비용은 높이 변화 4배와 수평 변화로 비교한다. 기존 회피 경유점과 보간을 재사용한다.

UpdateHealthAutoPlacement는 설정된 기본 위치의 패널 전체를 HealthSafeAreaInsets와 비교한다.
고정된 임시 위치를 검사하지 않으므로 구역 복귀 시 기존 배치로 돌아올 수 있다.
비율/픽셀 소수점 오차는 UE_KINDA_SMALL_NUMBER로 허용한다.
UpdateFixedInfoPlacement와 UpdateFallbackInfoPlacement는 GetHealthScreenTopPosition을 공유한다.
HealthDockLift의 기존 적용 경로와 도착 후 2초 대기는 유지한다.

2026-10-18 추가: ScreenBounds가 화면 사각형을 부분 이탈하는 조건을 패널 검사와 OR로 합친다.
투영 실패로 ScreenBounds가 무효인 경우에도 bHealthAtScreenTop을 켜 동일한 고정 배치 경로를 사용한다.
기존 ScreenTopCenter 설정의 조기 제외 조건은 부착 중일 때 해제한다.
기본 배치와 부착 중 실제 배치가 다르므로 설정값만으로 안전 구역 검사를 생략하면 안 된다.
아머의 ParentHUD/InfoKind 조기 반환, 원래 모드 복귀 및 기존 보간/2초 대기를 유지한다.

## BP 배치 경로

TerUIManagerSubsystem.RegisterLayerWidget은 로컬 플레이어, 레이어 태그, 생성된 위젯을 보관한다.
루트가 있으면 TerUIRootLayout.AttachLayerWidget BP 이벤트로 전달하고,
없으면 루트 생성 완료 후 등록된 요청들을 재전달한다. 같은 위젯의 중복 등록은 무시한다.
UnregisterLayerWidget은 수명 종료 시 등록을 해제한다. 월드/플레이어 제거 시 목록을 정리한다.
원래 컨트롤러와 타겟 HUD의 위젯 소유 관계는 유지한다. 아머는 부모의 레이어 태그를 사용한다.
구체적인 BP 클래스, 컨테이너 이름, 정렬 값은 C++ 등록 코드에 들어가지 않는다.

## 시간

TerHUDAnimationLibrary.GetHUDDeltaSeconds는 월드 없거나 일시정지면 0을 반환한다.
C++ 연출과 CoreTicker 기반 HUD/버스트 페이드가 이 값을 사용한다.
TerUIUserWidget의 bUseWorldTime은 기본 false이며 HUD 계열에서만 활성화한다.
BP Tick에는 월드 delta를 전달한다. BP 애니메이션은 엔진의 보호된 GetAnimationState로 조회하고
Playing인 상태만 Paused로 저장한다. 다시 진행할 때 현재도 Paused인 상태만 Playing으로 복귀한다.
Stop/재생성된 상태를 강제로 재생하거나 재생 시간을 초기화하지 않는다.


## 이벤트 자막 전용 하단 슬롯
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-20 22:33 +09:00 · 미커밋 변경 포함

기존 HUD BottomCenter와 다이얼로그 전용 슬롯이 같은 태그였고 자막 등록 데이터는 이미 전용 태그였다. 기존 사용자 배치를 보존하면서 HUD 디자이너 슬롯의 ExtensionPointTag만 등록 태그와 맞췄다. 일반 BottomCenter와 Combat.BottomCenter 및 메시지 구독은 기존 경로를 사용한다. C++과 반복 실행 비용 변경 없음.
