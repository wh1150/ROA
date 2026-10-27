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
