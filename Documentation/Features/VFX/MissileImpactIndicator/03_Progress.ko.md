# 진행도

## 구현

- [x] 경고 진행도/공통 블링크 수명 관리 C++
- [x] 고정 형상 십자 그리드 + 시작/종료 강도와 커브
- [x] 공통 master와 요소별 MI, 열린 실린더, 글리프 보존 문구 material
- [x] 월드 스캔 마스크의 TextRender 지원
- [x] 경고 BP 조립과 실제 미사일 BP 연결

## 검증

- [x] TerGameEditor 빌드: 2026-10-28, Result Succeeded
- [x] 경고/미사일 Blueprint 컴파일: 오류 0
- [x] Ter.Boss.MissileIndicator.Timeline: Success
- [x] Ter.Boss.MissileActor.Flight: Success
- [x] Ter.Camera.DodgeWorldScan.Runtime / Timing: 모두 Success
- [x] 최종 diff와 반복 갱신 검토

## 한계

뷰포트 캡처가 실패하여 최종 화면 아트 검수는 미완료다. 임시 미리보기 Actor를 제거하고
원래 카메라/선택을 복원했으며 게임 맵을 추가 저장하지 않았다.
Runtime 테스트에 기존 Crunch AnimBP의 Divide by zero 경고가 기록되지만 테스트는 성공했다.
CPU/GPU 성능 향상 수치는 측정하지 않았다.

## 외형 분리 후속 작업 (2026-10-28)

- [x] 띠 높이/가장자리 페더 파라미터, 기본 높이 비율 0.25
- [x] 내부 원의 채움·그리드 제거 및 외측 페더
- [x] 긴 십자 바 색, 안쪽/바깥 원형 선의 두께·색·불투명도 독립 제어
- [x] 문구 전용 MI와 공통 색/발광, BGRA 입력 실수 수정
- [x] 변경 전 대상 에셋과 사용자의 미저장 띠 오버라이드 백업
- [x] 머테리얼 셰이더 컴파일 및 BP 컴파일 오류 0
- [x] 진단 RenderTarget 픽셀 검사: 내부 채움/그리드 0, 외측 표시 유지,
  바·안쪽 원·바깥 원의 독립 색상, 띠 상하 절단 확인

진단 Canvas 렌더에서는 Surface 재질의 깊이 테스트 때문에 표시가 일부 가려졌다.
검증 중에만 깊이 테스트를 꺼서 샘플링했고 finally에서 기존 설정으로 복원·저장했다.
실제 게임용 재질의 Disable Depth Test는 false로 유지한다.
검증 RT와 MID는 일회성 도구이며 런타임 코드에 readback/RT 갱신을 추가하지 않았다.
StyleVerification.png는 구분을 위한 임시 빨강/초록/파랑이며 실제 MI 색은 바꾸지 않았다.
- [x] 후속 회귀: Timeline Success (08:59:05 UTC), WorldScan Runtime Success (09:00:00 UTC).
  문구 MI 교체 후에도 실제 경고 메시/문구 마스킹을 유지한다.
- 사용자의 MI_MissileWarningBand 미저장 오버라이드는 바꾸거나 강제 저장하지 않았다.
  BP/공통 master/새 문구 MI만 저장했다. C++ 변경이나 추가 빌드는 없다.

## 공중 회전·블링크 속도 후속 작업

- [x] 회전 범위 확인: 공중 링과 경고 띠만
- [x] 단일 RotationSpeed 속성 및 태그 기반 컴포넌트 캐싱
- [x] 월드 시간/정지·역방향 속도 처리, 기본 블링크 3회/0.24초
- [x] 빌드 및 실제 경고 BP 태그/기본값 연결: 회전 25도/초, 블링크 0.24초/3회
- [x] Timeline 회귀: 대상 3개만 회전, 바닥 고정, 0/음수/정지 delta, 블링크 수명
- MissileIndicator_RotationBuild / RotationVerifyBuild 모두 Succeeded, BP 컴파일 오류 0.
  에디터 재시작 후 태그 3개와 25도/초·0.24초/3회 설정 재로드 확인.
  Timeline 최종 Success (2026-10-28 10:36:58 UTC).
  초기 역회전 검사의 참조가 고정 레이저를 가리키던 테스트 오류를 수정했다.
  프레임 수집/문자열/머테리얼 setter를 추가하지 않았고 회전 중 컴포넌트 3개의 transform만 갱신한다.
