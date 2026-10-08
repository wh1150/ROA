# Dialogue 마이그레이션 검증 결과

검증일: 2026-10-07. Computer-Use 없이 headless Unreal 프로세스와 정식 DLL/게임 빌드를 사용했다.

## 적용

- 등록된 원본 7개: 스키마 5 → 9, 생성 스크립트 7개 재컴파일.
- DialogueId, NodeId, TextId, 실행 흐름·Presentation·포맷 인자 타입의 이전/이후 파싱 결과 비교.
- 번역 JSON 기존 25개 항목의 키·원문·번역 값 유지.
- PO 2개와 layout sidecar 2개: 적용 전후 SHA-256 동일.
- dry run에서는 원본·PO·레이아웃 총 11개 파일의 SHA-256 동일.
- 적용 저널은 `Committed` 상태이며 원본 파일 백업을 유지한다.

적용 보고서: `C:/Ter/Saved/DialogueMigration/Applied_20261007.json`.
보고서의 recoveryJournal 경로에 트랜잭션 원본 백업이 있다.

## 실제 실행에서 발견하여 수정한 문제

1. Editor `-game`에서 Asset Registry 초기 검색 시작 전에 StringTable 0개로 준비 완료 처리.
   비동기 초기 검색을 시작하고 완료 신호를 기다린 후 탐색하도록 수정했다.
   재실행 로그에서 기다림 → 테이블 3개 탐색 → Experience UI 활성화를 확인했다.
2. B_UITestExperience의 ActivateTerUI Action이 UBlueprint를 Outer로 가져 Cook에서 None으로 제거됨.
   해당 단일 Blueprint를 백업하고 설정을 유지한 채 runtime CDO 소유 Action으로 교체,
   컴파일·저장·재Cook했다. PublishedMigration 테스트에도 소유 관계 검사를 추가했다.
   백업: `C:/Ter/Saved/DialogueMigration/B_UITestExperience.BeforeUIRepair_20261007.uasset`.

## 검증 결과

- TerGameEditor Development 정식 빌드: 성공.
- TerGame Win64 Development 정식 빌드: 성공.
- Dialogue 자동화: 64개 통과(성공 63, 기존 경고 포함 성공 1), 실패/미실행 0.
  보고서: `C:/Ter/Saved/Tests/DialogueMigration_20261007_Complete/index.json`.
- Editor 기반 실시간 suite: 57개 체크 통과, 실패 0.
- Win64 Cook/Stage/Package: 성공.
- 패키지 `-culture=en`: 실시간 체크 57개 통과, 종료 코드 0.
- 패키지 `-culture=ko`: 실시간 체크 57개 통과, 종료 코드 0.
  로그: `C:/Ter/Saved/Logs/DialoguePackageSmoke_20261007_EN.log`,
  `C:/Ter/Saved/Logs/DialoguePackageSmoke_20261007_KO.log`.

실시간 suite는 세 선택 분기, 큐브 Wait 동기화, Forget 동시 대화,
Timed line 수동 넘김 거부, 중첩 SubDialogue 복귀, Timeout과 늦은 응답 거부를 검사한다.
Parallel/Join/Merge와 취소·재진입·예산 제한은 native 자동화 테스트로 검사한다.

## 범위 제한

NullRHI 실행이므로 화면 렌더링·폰트 외형·오디오 출력은 검증하지 않았다.
en/ko는 시작 문화별 실행과 원문 fallback 확인이며, 동일 세션에서 언어를 바꾸는
동작이나 모든 문구의 번역 품질을 검증한 것은 아니다. Shipping/다른 플랫폼은 미검증이다.
기존 체크포인트는 자동 변환하지 않는다. 외부 레벨·기존 비관련 에셋은 수정하지 않았다.
Cook에서 나온 기존 애니메이션·샘플 입력 매핑 경고는 이번 범위에서 수정하지 않았다.
