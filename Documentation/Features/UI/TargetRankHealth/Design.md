# 등급별 타겟 HP 설계

## 요구사항과 결정

보스는 락온과 무관하게 전투 시작부터 사망까지 중앙 상단 HP를 유지한다. 엘리트는 스캔 후 중앙 상단, 일반 적은 스캔 박스 위에 표시한다. 보스와 다른 적을 동시에 표시할 때는 다른 적을 일반 적처럼 배치한다는 사용자 결정을 따른다.

기존 TargetInfoWidget은 락온 종료 시 자기 자신을 Hidden 처리하고 RenderOpacity도 변경한다. 보스 HP를 그 자식으로 넣으면 종료 연출에 함께 숨겨진다. 따라서 BP wrapper의 형제 패널로 구성했다. 기존 Surface Named Slot의 내용은 직접 UserWidget이어야 `FindHUDContent`가 기존 타겟 HUD를 찾을 수 있으므로 그 안에 새 Overlay를 삽입하지 않았다. 원래 Surface의 순서도 유지한다.

## 책임

- `ABossAIController::StartCombat`: 유효한 전투 시작 후 보스에 알림.
- `ABossBaseCharacter`: 해당 플레이어를 약하게 보관하고 시작 메시지를 발행한다. 살아 있는 동안 요청 시 스냅샷을 재전송한다. EndCombat에서 기록을 지우지 않는다.
- `UTerTargetInfoViewModel`: 초기화 시 타겟 ASC의 기존 등급 태그를 읽는다. Boss → Elite → Normal 우선순위다. 등급은 대상 초기화 시 결정되는 정적 분류로 취급한다.
- `UTerTargetInfoWidget`: 기존 락온 대상과 별도 BossViewModel을 유지한다. 소유 플레이어 필터, 동일 보스 중복 이벤트 무시, HP 0/OnDestroyed 정리를 수행한다. 보스가 현재 락온 대상이면 기존 InfoPanel만 숨겨 HP 중복 표시를 막고 코너스캔·아머 연출은 유지한다.
- BP wrapper: 독립 Surface 생성·연결·정렬·상단 여백.
- BossHealthInfo BP: 이름과 기존 HP 자식 위젯의 Manual MVVM 소스 주입. 디자인·레이아웃은 BP 책임.

## 수명과 비용

보스 메시지는 시작/스냅샷 시에만 발생한다. 새 Tick, 월드 액터 검색, 매 프레임 VM 생성은 없다. 같은 보스 재시작 메시지는 VM을 다시 만들지 않는다. 보스 교체·HP 0·액터 소멸·NativeDestruct에서 델리게이트를 해제한다.

기존 HealthBarPlacement 조회 지점만 태그별 유효 배치 조회로 교체했다. 위치 투영·보간·상단 안전 영역·코너스캔 완료 시점은 기존 경로를 유지한다. 상단 보스 패널은 BP Construct에서 기존 상단 여백을 읽는다. 런타임에 여백을 계속 바꾸는 별도 동적 배치 기능은 추가하지 않는다.

단일 보스 패널은 마지막으로 유효하게 시작된 보스를 표시한다. 멀티플레이에서 서버의 시작 메시지를 클라이언트에 운반하는 복제 계층은 별도 요구사항이며 이번 로컬 메시지 연결과 구분한다.

## 보스 아머 합류 좌표 수정

중복 HP 패널을 숨기는 조기 반환 때문에 그 패널의 InfoPositionRatio가 초기값에 남았고, 아머 합류와 선택바가 이를 참조하여 좌상단에 배치되는 문제가 있었다. 동일 보스를 락온한 경우에만 별도 BossSurface의 CachedGeometry를 현재 HUD 좌표로 변환해 사용한다. 합류 높이도 실제 패널의 아래 경계를 기준으로 계산한다. 첫 레이아웃 전에는 기존 GetHealthScreenTopPosition을 재사용한다. 레이아웃 컨테이너 생성·재배치나 별도 화면 좌표 하드코딩은 추가하지 않았다.

## 정리 후 내부 책임

- `RefreshBossHealthPanel`: BP 패널 가시성과 `OnBossTargetChanged` 알림을 한 경로에서 처리한다. 프레임 갱신에 추가하지 않고 연결·보스 변경·해제 시에만 호출한다.
- `GetBossHealthPanelBounds`: 현재 BP geometry의 Min/Max를 HUD 좌표계로 변환한다. 아머 합류는 이 결과를 한 번 구해 왼쪽·하단을 사용한다. 매 프레임 이동 가능한 정보를 장기 캐싱하지 않는다.
- `UsesBossHealthPanel`: 현재 락온과 유지 중인 보스가 같은 대상을 가리키는지 판정한다.
- NativeDestruct: 메시지·VM·액터 구독 해제 후 외부 보스 패널 참조도 해제한다. 위젯이 재생성될 때 BP가 다시 연결한다.

정리 범위는 최근 등급별 HP/보스 아머 합류 변경과 그 보스 메시지 발행 코드다. 기존 UI 전체 또는 무관한 전투 로직을 리팩터링한 작업이 아니다. 좌표 중복 변환 감소는 코드로 확인했으나 CPU/GPU 시간 개선을 측정하지 않았다.

## 보스 최초 합류 준비 조건 수정

`UpdateArmorDocking`은 보이는 아머에서 부모 HP 가시성·부착 해제·리드라인/복호화 완료를 확인한 뒤 ArmorLeaderElapsed를 증가시킨다. 보스 HP를 분리한 뒤 부모의 중복 InfoPanel은 계속 Hidden이므로 이 준비 조건이 영원히 false가 되는 경로가 있었다. 부모 HP 가시성 조건에 `UsesBossHealthPanel()`을 함께 인정한다. 일반 적은 기존 가시성 조건을 유지하고 유지 시간·이동 시간·코너스캔 완료 조건은 변경하지 않는다. 새 타이머나 Tick은 추가하지 않는다.
