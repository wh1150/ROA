# 아머 Signal Loss 진행도

2026-10-18

- 요구 확정: 각 아머 인포에 표시, 복호화 완료 후 1초 유지하고 Collapsed.
- 구현 완료: ArmorVM 소진 FieldNotify, 기존 ArmorName 복호화, 독립 시계/유지/Collapse.
- 구현 완료: 부모 재표시 차단, 남은 패널 회피, 합류 행 높이 재계산, 모델 교체/재생 처리.
- BP 노출 완료: 문구·복호화 시간·유지 시간.
- 색상 추가 구현 완료: 기본 빨강, 같은 BP 카테고리에 Signal Loss Color 노출.
- 색상 회귀 검사 추가: 복호화 중 빨강, 런타임 색 변경, 복구 시 원래 색/알파 복원.
- 색상 추가분 정식 빌드 성공. 아머 회귀 테스트 3개(ArmorDocking/ArmorShields/ArmorSignalLoss) 통과.
- 색상 변경 전 미저장 에셋·맵 없음 확인 후 에디터를 정상 종료하여 Live Coding 재생성을 피했다.
- 정식 TerGameEditor Development 빌드 성공.
- 별도 NullRHI 프로세스에서 타겟 인포 테스트 8개 모두 통과:
  ArmorDocking, ArmorShields, ArmorSignalLoss, HUDSurface, LockOnEntry,
  Presentation, TextReveal, ViewModel. 최종 테스트 프로세스 exit 0.
- Signal Loss 복호화/1초 유지/재표시 방지/재생/이미 소진된 대상의 초기 숨김 검증 완료.
- Live Coding 클래스 재생성 과정에서 위젯 소멸자 크래시가 발생했다.
  에디터 종료 상태에서 정식 빌드하고 새 프로세스에서 위 검사들을 통과했다.
- 실제 게임 플레이 화면 검증은 미수행.

## 리드라인 파괴 연출

기준 develop / 18dac38c5 · 2026-11-29 17:00 KST · 미커밋 변경 포함

리드라인 파괴 유지와 게이지 고정을 구현했다. WBP_ArmorInfoGauge의 GlitchBreakBox 참조 및 소스 확인 완료. 빌드와 PIE 미실행.

## 아머 파괴 직후 선택 변경

기준 develop / 18dac38c5 · 2026-11-29 17:11 KST · 미커밋 변경 포함

TerGameEditor Development 빌드와 NullRHI Ter.UI.TargetInfo.ArmorSignalLoss 회귀 테스트 통과. 새 검증 항목은 소진 직후 선택 변경 시 Leader 상태 및 선 불투명도 유지다. PIE 시각 확인은 미수행.

## 실제 아머 WBP 파괴 재현

기준 develop / 18dac38c5 · 2026-11-29 17:25 KST · 미커밋 변경 포함

실제 WBP_ArmorInfo를 로드하는 회귀 케이스에서 파괴 직전 50% 채움, 파괴 시작 후 채움 보존, 블링크 중 패널 표시를 점검한다. 최종 빌드 성공. PIE 화면 확인은 미수행.

실제 WBP를 로드한 NullRHI ArmorSignalLoss 회귀 테스트 통과. 로그 Saved/Logs/ArmorActualWBP-Automation.log.

## 최초 락온 중 파괴

기준 develop / 18dac38c5 · 2026-11-29 17:31 KST · 미커밋 변경 포함

최초 락온의 숨김 패널과 선 알파 0 상태를 실제 WBP 테스트에 추가했다. 소스 확인 완료. 이번 변경 이후 빌드·자동 테스트·PIE 미실행.

## 배치별 폭과 공통 파괴 연출

기준 develop / 18dac38c5 · 2026-11-29 17:34 KST · 미커밋 변경 포함

공통 파괴 경로를 합류 상태까지 확대하고 실제 WBP 회귀 테스트에 합류 완료 케이스를 추가했다. diff 확인 완료. 이번 변경의 빌드, 자동 테스트, PIE는 미실행.

## 파괴 처리 코드 정리

기준 develop / 18dac38c5 · 2026-11-29 17:37 KST · 미커밋 변경 포함

파괴와 Signal Loss 흐름을 분리했다. Rider 메서드 추출이 C++ 범위에서 적용되지 않아 직접 편집했다. 선언과 참조, diff 검사 완료. 빌드·자동 테스트·PIE 미실행.

## 본 옆 파괴 안내 위치 고정과 종료 블링크

기준 develop / 18dac38c5 · 2026-11-29 17:46 KST · 미커밋 변경 포함

통합 아머의 본 옆 파괴 안내에 화면 위치 고정과 종료 블링크를 추가했다. 정적 검사 완료. 빌드, 자동 테스트, PIE 미실행.

## 글리치와 Signal Loss 동시 시작

기준 develop / 1af4023ff · 2026-11-30 16:01 KST · 미커밋 변경 포함

동시 재생 구현 및 실제 WBP를 사용하는 기존 회귀 케이스에 시작 프레임 검증 추가. diff 검사 완료. 이번 변경의 빌드, 자동 테스트, PIE는 미실행.

## 리드라인 패널의 Signal Loss

기준 develop / 1af4023ff · 2026-11-30 17:05 KST · 미커밋 변경 포함

리드라인의 시작 및 글리치 종료 후 진행 경로를 수정하고 기존 회귀 테스트에 검증을 추가했다. 경로 한정 diff 검사 완료. 빌드, 자동 테스트, PIE는 미실행이다.
