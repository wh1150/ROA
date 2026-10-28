# 적 등급별 HP 표시

- Boss: `ABossAIController::StartCombat`에서 실제 전투가 시작되면 중앙 상단에 표시한다. 락온 해제·전투 이탈에도 유지하며 HP 0 또는 액터 소멸 시 숨긴다.
- Elite: 기존 코너스캔 입장 연출 후 중앙 상단으로 이동한다.
- Normal: 기존 입장 연출 후 코너스캔 박스 위에 표시한다.
- 보스 HP가 유지되는 동안 다른 적은 Elite도 박스 위에 표시한다. 기존 화면 밖/표시 가능 영역 이탈 시 상단 고정 기능은 유지한다.

## BP 설정

`WBP_TargetInfoHUD`의 **Target Info → Target → Health → Rank**:

- `Health Placement By Rank`: 기존 `Ter.Character.Type.Enemy.Boss / Elite / Normal` 태그에 따른 최종 배치.
- `Other Target Placement During Boss`: 보스 표시 중 다른 락온 대상의 배치. 기본 `Above Target`.
- 알 수 없는 등급은 기존 `Health Bar Placement`를 사용한다.

`WBP_TargetInfoHUDSurface`의 Overlay에는 기존 `HUDSurface`와 새 `BossSurface`가 나란히 들어 있다. `BossSurface`의 Named Slot에는 `WBP_BossHealthInfo`를 배치했다. 락온 위젯이 숨겨져도 별도 보스 패널에는 영향을 주지 않는다. C++은 컨테이너를 만들거나 위젯을 재배치하지 않는다.

보스 이름·간격·폰트는 `WBP_BossHealthInfo`에서 편집한다. HP는 기존 `WBP_TargetHPInfoWidget`을 재사용하므로 게이지 외형과 폭 매핑도 기존 설정을 따른다. 보스 패널의 상단 여백은 Surface BP의 Construct에서 기존 `HUDInfo.Health Bar Top Margin`을 화면 배율로 나눠 적용한다. 별도 상단 좌표 상수는 없다.

## 연결 경로

보스 AI 전투 시작 → `BossEncounter.Started` 메시지(플레이어 컨트롤러·보스 액터) → 타겟 HUD의 독립 Boss ViewModel → BP `OnBossTargetChanged` → 보스 이름·HP의 Manual MVVM 소스.

HUD가 늦게 만들어지는 경우 `BossEncounter.Request`로 살아 있는 보스의 기존 전투 스냅샷을 받는다. 전투 종료 메시지는 보스 HP를 숨기는 데 사용하지 않는다. 보스 HP 변경은 기존 GAS 델리게이트 → Target ViewModel 경로를 재사용한다.

현재 화면에는 보스 패널 하나를 제공한다. 동시 다중 보스 목록, 네트워크 메시지 복제는 이번 범위에 포함하지 않는다. GameplayMessageSubsystem 자체는 네트워크 전송 기능이 아니다.

검증 결과는 `Progress.md`를 참고한다.

## 보스 아머 합류 위치 수정

보스 HP 중복 표시를 숨겨도 아머 목록과 선택바는 실제 `BossSurface` 패널의 왼쪽·아래 경계를 따른다. 패널 좌표는 각 아머 HUD의 좌표계로 변환한다. 첫 레이아웃 전에는 기존 중앙 상단 HP 목적지를 사용하여 좌상단 `(0,0)`에 붙는 현상을 방지한다. BP 패널의 정렬·레이아웃은 그대로 유지한다.

코드 정리 후에도 BP 속성·함수 이름과 연결 방법은 동일하다. 보스 HP 영역 계산은 `GetBossHealthPanelBounds`, 패널 표시와 Manual VM 알림은 `RefreshBossHealthPanel`로 모았다.

보스 아머의 최초 합류 대기는 별도 보스 HP 패널도 표시 준비 완료로 취급한다. 중복 HP가 Hidden이라는 이유로 리드라인 유지 시간이 영원히 멈추지 않는다. 설정한 `Armor Leader Hold Duration`, 코너스캔 완료 조건과 `Armor Dock Move Duration`은 그대로 적용한다.
