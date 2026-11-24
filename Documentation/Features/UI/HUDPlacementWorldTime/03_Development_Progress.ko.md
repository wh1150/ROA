# 진행도 (2026-10-18)

## HP 자동 상단 배치 보완

- 구현 완료: 렌더박스의 화면 4방향 부분 이탈과 투영 실패 시 기존 중앙 상단 배치로 이동.
- 구현 완료: 기본 배치가 ScreenTopCenter여도 박스 부착 연출 중에는 패널 이탈 검사 수행.
- 기존 보간, 중앙 상단 목적지, 도착 후 2초 대기 및 원래 모드 복귀 유지.
- 검증 완료: Live Coding 컴파일 성공 및 에디터 패치 적용 로그 확인.
- 검증 완료: Ter.UI.TargetInfo.Presentation 통과. 4방향 이탈/무효 바운드,
  ScreenTopCenter의 부착 중 판정 및 기존 보간·2초 유지·복귀 검사 포함.
- 실제 플레이 화면에서 카메라 이동에 따른 시각적 확인은 이번 보완에서 수행하지 않음.

- P1 구현/검증 완료: 아머 사분면 우선·기존 위치 유지·실제 패널 영역 충돌 및 고정 인덱스 순위.
- P2 구현/검증 완료: 4방향 표시 가능 구역, 기존 중앙 상단 목적지 공유, 도착 후 2초 대기·복귀.
- P3 구현/검증 완료: 레이어 등록 API, 루트 BP 부착 이벤트와 HUDGroup/HUDWidgets 호스트.
- P4 구현/검증 완료: HUD native/BP Tick 월드 시간 및 BP 애니메이션 정지 상태 보존 기능.

## 검증 결과

- TerGameEditor Win64 Development 빌드 성공: Saved/Logs/HUDPlacementWorldTime-build.log.
- Ter.UI.TargetInfo 테스트 7개 통과: ArmorDocking, ArmorShields, HUDSurface, LockOnEntry,
  Presentation, TextReveal, ViewModel. 사분면·위치 유지·안전 구역 경계 검사 포함.
- Ter.UI.CombatHUD.OwnerAndLastAttackTimer 통과. 월드 일시정지 중 페이드 유지와 재개 포함.
- 변경 BP 4개 컴파일 오류 0: RootLayout, PlayerStateWidget, TargetInfoHUD, TargetInfoHUDSurface.
- HUDTest PIE: 타겟 Surface 1개와 아머 Surface 4개 모두 HUDWidgets 아래에 부착됨.
  타겟/아머 내용 위젯의 직접 viewport 추가 없음. HUDGroup → MenuLayer → ModalLayer 순서 확인.
- HUDTest PIE: PauseMenu 열기·닫기 정상. 메뉴가 활성화되어도 HUD 5개는 HUD 호스트에 유지됨.
- HUDTest PIE: 락온 시작 직후 pause하면 오랜 실제 시간이 지나도 입장 완료가 되지 않음.
  재개 후 입장 완료 확인. PlayerState 쉴드 표시값 1.0에서 0.25 요청도 pause 중 1.0 유지,
  재개 후 0.25 도달 확인. PIE 정상 종료 확인.

## 연결 정리

- HUDTest 레벨 BP의 과거 CreateWidget → AddToPlayerScreen 경로는 BeginPlay 연결을 끊음.
  컨트롤러 소유 경로만 실행되며 레벨의 다른 게임 설정은 변경하지 않음.
- Surface 내부 HUDInfo의 인스턴스 기본값에도 HUD Layer Tag를 명시함.
- 기존 WBP_TargetInfoHUD의 사용자 변경을 보존하고 레이어 설정만 추가함.

## 검증 범위

- 패키징/Cook 실행은 미검증.
- 현재 로드된 HUD에는 별도 UMG 타임라인 애니메이션이 없었으므로 해당 상태 Pause/Resume 분기는
  빌드 검증 범위다. 실제 사용 중인 C++ 연출·BP Tick 쉴드 보간·HUD 페이드는 위와 같이 검증함.
- 첫 PIE의 진단용 에디터 속성 수정이 TransBuffer에 PIE 객체를 남겨 종료 오류가 발생했음.
  런타임 에디터 속성 변경 도구를 배제한 최종 재검증에서는 정상 종료함.


## 이벤트 자막 전용 하단 슬롯
기준 develop / 475b47e565ed0395d6f1749ee25e468195723b02 · 2026-11-20 22:33 +09:00 · 미커밋 변경 포함

태그 불일치를 에디터에서 확인하고 전용 슬롯 태그를 수정했다. 쓰기 도구 응답 타임아웃 뒤 저장된 uasset과 NarshaMCP 계층 재조회에서 새 태그를 확인했다. PIE와 실제 표시 검증은 미실행이다.
