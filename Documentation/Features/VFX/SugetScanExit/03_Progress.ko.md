# 진행 상태

## 구현 완료

- 종료 블링크 공통 셰이더와 BP 기간·횟수 설정.
- 스겟 궤도·플레이어 띠와 오브젝트 아웃라인·거리 텍스트에만 적용하도록 범위 정정.
- 얼굴·월드 표면·주변 장식의 기존 페이드 복구.
- 설정한 블링크가 끝난 뒤에 메시 반환 및 전체 스캔 정리.
- 기존 시간 시계·재사용 풀·완료 이후 갱신 중단 유지.

## 검증

- 변경 머테리얼 3개 저장, 추가 입력 연결 확인.
- 세 머테리얼 모두 새 에디터 프로세스에서 컴파일 통계 조회 성공.
- `TerGameEditor Win64 Development` 빌드 성공.
  로그: `Saved/Logs/ScanExitBlink_Build_Verify.log`.
- 새 에디터에서 네이티브 기본값과 `BP_SugetBot.ScanComponent` 상속값
  (0.24초, 3회) 확인.
- 공통 셰이더를 별도 테스트 머테리얼로 렌더하고 GPU 픽셀을 읽었다.
  0.24초/3회와 1.2초/5회의 시작 전·각 on/off·완료·완료 후 22개 샘플이
  공통 C++ 점멸 함수와 일치했다. 결과: `Saved/TEST_ScanExitBlink_Result.json`.
  테스트 머테리얼은 검증 후 언로드하고 제거했다.
- 실제 월드에서 모든 연출의 시각적 타이밍, 일시정지·슬로모션 검증은 미완료.

## 범위 정정 후 검증

- 머테리얼 범위 복구 저장 완료 (`Saved/Logs/ScanExitBlink_Scope.log`).
- 범위 정정 및 공유 페이드 Tick 관리 제거 후 최종 C++ 빌드 성공
  (`Saved/Logs/ScanExitBlink_Scope_FinalBuild.log`).
- 기존 22개 GPU 검사는 공통 점멸 함수에 대한 검사이며, 범위 정정 후 월드 전체 시각 검증을 의미하지 않는다.

## 대상별 BP 설정 분리

- 스겟의 시작 지연·기간·횟수, 플레이어의 점/테두리 시작 지연·기간·횟수 분리 완료.
- 기존 오브젝트 설정 이름과 값 유지, Object 카테고리로 구분.
- 설정한 지연·기간과 C++ 메시 수명 및 상위 스캔 종료 시각 연동.
- 두 머테리얼 저장 및 셰이더 컴파일 통계 확인 완료.
- C++ 빌드 성공 (`Saved/Logs/SeparateScanBlinkTiming_Build.log`).
- 새 에디터에서 BP_SugetBot의 9개 설정 상속값과 두 머테리얼의 RGBA 입력 및 컴파일 확인.
  결과: `Saved/SeparateScanBlinkTiming_Verified.json`.
- 실제 월드에서 변경한 설정별 타이밍 시각 검증은 미완료.

## 스캔 코드 정리

- 함수 역할 분리, 고정 파라미터 이름과 장식 모드의 클래스 내부 정리 완료.
- 마커 생성·스타일 공유·복제 메시 생성·종료 블링크 분리 완료.
- Paint 임시 배열 재사용, 꺼진 마커의 표시 계산 생략, 공통 종료 계산 반복 제거.
- 기존 BP 설정 변경 전 스냅샷: `Saved/ScanCleanup_BPBefore.json`.
- 수명·중복 시작 거부·완료·취소·풀 재사용·마커 점멸 회귀 테스트 추가.
- 최종 빌드 성공: `Saved/Logs/ScanCleanup_FinalBuild.log`.
- `Ter.Suget.Scan.TEST.Lifecycle` 회귀 테스트 성공, 프로세스 종료 코드 0.
  로그: `Saved/Logs/ScanCleanup_Test_Final.log`.
- 첫 테스트는 로컬 컨트롤러 설정이 누락된 테스트 환경에서 실패했다. 테스트 환경에
  SetAsLocalPlayerController와 시작 실패 시 중단 처리를 추가한 뒤 재실행하여 통과했다.
- BP_SugetBot의 9개 블링크 설정 변경 전후 일치 및 WBP_SugetScanMarker 클래스 로드 확인 완료.
  결과: `Saved/ScanCleanup_BPAfter.json`, `Saved/Logs/ScanCleanup_BPVerify.log`.
- 실제 월드 전체의 시각 검증·성능 실측은 미완료.
