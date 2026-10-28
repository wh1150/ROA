# 진행도

## P1 — 구현 완료

- 기존 GAS 등급 태그를 Target VM에 노출.
- BP 등급별 HP 배치 맵과 보스 표시 중 다른 적 배치 옵션 추가.
- 보스 실제 전투 시작 메시지와 늦은 HUD 생성용 스냅샷 요청 연결.
- 락온과 별개인 BossViewModel 수명 및 사망·소멸 정리.
- BP 형제 Surface, BossHealthInfo, 기존 HP 위젯의 MVVM 연결.

## P2 — 검증

- C++/UHT 최종 빌드 성공: `Saved/Logs/TargetRankHealth_FinalBuild.log`.
- 새 BossHealthInfo 및 수정한 TargetInfoHUD/TargetInfoHUDSurface BP 컴파일 오류 0.
- PIE: 실제 보스 AI StartCombat으로 메시지 수신, 보스 VM 및 이름·HP Manual MVVM 주입 확인.
- PIE: EndCombat과 ClearLockOnTarget 후 보스 패널 Visible 및 VM 유지 확인.
- `Ter.UI.TargetInfo.RankHealth` 단독 실행 성공: GAS 등급 읽기, Elite 입장 연출 완료 대기, 보스 표시 중 Elite 박스 위 배치, 락온 해제 시 보스 유지, native GAS HP 0 → 패널 Collapsed, 보스 사망 후 Elite 중앙 상단 복원을 확인했다.
- 기존 `TEST.ArmorGauge`, `TEST.UpdateCaches` 성공. 전체 TargetInfo 테스트 실행은 기존 `FTerTargetArmorDockingTest`의 Slate 객체 정리 중 크래시(`TerTargetArmorDockingTest.cpp:445`)로 중단됐다. 새 RankHealth 테스트는 에디터 재시작 후 단독 성공했다. 이번 변경과 해당 크래시의 인과관계는 확정하지 않았으며 테스트 정리 코드 수정은 하지 않았다.
- 최종 `git diff --check`로 변경 소스의 공백 오류를 확인한다.

## 보스 아머 좌상단 고정 수정 — 완료

- 원인: 보스 중복 HP 숨김 경로가 기존 HP 위치 갱신을 건너뛰어 아머 합류 좌표가 `(0,0)`에 남았다.
- 실제 보스 BP 패널의 좌표·아래 경계를 공유하도록 수정했다. 최초 레이아웃 전 목적지도 기존 중앙 상단 위치를 재사용한다.
- `Saved/Logs/BossArmorDockOrigin_Build.log`: 빌드 성공.
- `Ter.UI.TargetInfo.RankHealth`: 좌상단 초기 좌표·HealthDockLift가 남아 있어도 아머가 중앙 상단 HP 아래로 합류하는 회귀 테스트 성공.
- 사용자가 보스방 실제 플레이에서 정상 배치를 확인했다: “ㅇㅋ 굳 잘 붙는다”.
- 테스트의 deprecated SetBrushSize 호출은 SetDesiredSizeOverride로 정리했고 후속 코드 정리 빌드에서 컴파일을 확인했다.

## 최근 변경 코드 정리

- 보스 패널 상태 반영 및 좌표 영역 계산을 클래스 내부 함수로 통합.
- 아머 합류 시 중복된 패널 좌표 변환 제거, 아머 전용 경로의 불필요한 등급 배치 조회 생략.
- 외부 패널 참조를 NativeDestruct에서 정리하고 보스 메시지 함수·멤버·주석을 역할별로 모음.
- BP 레이아웃·디자인 속성·연출 동작 유지. 새 Tick·타이머·장기 위치 캐시 없음.
- `Saved/Logs/TargetRankHealth_CleanupBuild.log`: 최종 빌드 성공.
- `Ter.UI.TargetInfo.RankHealth`: 성공. 등급 배치, 보스 유지·사망, 초기 좌상단 좌표 방지·아머 합류 동작 검증.
- 관련 BP 3개(TargetInfoHUD, TargetInfoHUDSurface, BossHealthInfo) 컴파일 오류 0.
- 변경 소스와 문서의 `git diff --check` 통과. BP 레이아웃 에셋을 정리 목적으로 수정하지 않았다.

## 보스 최초 합류 대기 정지 수정

- 보스 중복 InfoPanel의 Hidden 상태로 최초 아머 합류 준비 조건이 영원히 미충족되는 경로 확인.
- 별도 보스 HP 사용 여부를 합류 준비 조건에 반영. 일반 적 준비 조건과 BP 시간 설정 유지.
- 회귀 테스트: 별도 보스 HP가 있으면 유지 시간이 증가하고, 별도 패널도 없이 HP가 숨겨졌으면 기존처럼 대기하는지 확인.
- `Saved/Logs/BossArmorDockReadiness_Build.log`: 빌드 성공.
- 실제 Slate 위젯을 생성한 `Ter.UI.TargetInfo.RankHealth` 회귀 테스트 성공. 별도 보스 HP 표시 중 유지 시간 진행 및 별도 패널 없는 Hidden HP 대기를 각각 검증했다. 초기 테스트는 Row의 Slate 미생성으로 숨김 경로를 타는 fixture 오류가 있어 수정 후 재실행했다.
- 실제 인게임의 전체 합류 연출은 이번 수정 후 아직 사용자 확인 전이다.

## 이전 자동 시각 검증 상세

자동 PIE 조회에서 HUD 전체의 CachedGeometry가 0으로 보고됐다. 바인딩과 desired size, 상태 전환은 확인했지만 화면 중앙 상단의 실제 시각적 배치는 별도 인게임 확인이 필요하다. 새 창 PIE에서도 `capture_game_view`가 viewport 오류를 반환했다. 자동화 도구의 GAS 속성 변경 호출이 실제 선택한 PIE 보스의 델리게이트를 갱신하는지 확인되지 않아 그 결과로 사망 성공을 주장하지 않는다. 사망 경로는 native GAS 변경 회귀 테스트로 검증했다.
