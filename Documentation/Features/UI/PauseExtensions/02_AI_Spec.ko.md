# 설계

목적: 컨트롤러의 락온/Pause 위젯 클래스·소유 참조 제거, 기존 Extension 공급 경로 통일.
락온의 중복 BeginPlay 생성/EndPlay 제거 경로를 삭제하며 기존 Extension 데이터는 보존한다.
Pause는 인벤토리와 동일한 요청 기반 Extension 등록으로 Menu 레이어에 생성한다.

TerUIManagerSubsystem이 플레이어/태그별 마지막 요청 화면을 약한 참조로 추적한다.
FindActiveExtensionWidgetForPlayer는 기본 활성 화면만 반환하며, Pause의 하위 메뉴 일시 비활성화는
bIncludeInactive=true로 조회한다. Pause CloseMenu/NativeDestruct에서 ForgetExtensionWidget을 호출한다.
약한 참조는 위젯/월드를 유지하지 않고 subsystem 종료 시 비우며 새 Push 시 무효 플레이어를 제거한다.
매 프레임 수집/정렬은 추가하지 않는다. 고정 태그 조회만 수행한다.

컨트롤러는 요청 시에만 Pause native 타입을 확인해 CloseMenu/OnClosed 계약을 사용한다.
특정 WBP 경로/클래스 속성·저장 인스턴스는 없다. OnClosed는 AddUniqueDynamic으로 중복 방지한다.
NativeOnDeactivated는 하위 화면 push에도 호출되므로 논리적 닫힘 처리로 쓰지 않는다.
기존 저장/로드, LeaveGame, 사망/리스폰의 ClosePauseMenu 호출은 유지한다.

마이그레이션 백업: Saved/Backups/PauseExtension. 무관한 카메라 왜곡/사용자 MI 수정은 보존한다.
