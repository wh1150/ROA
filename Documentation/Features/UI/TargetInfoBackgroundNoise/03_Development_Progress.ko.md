# 타겟 배경 포스트프로세스 진행도

2026-10-18

## 구현 완료

- 기존 UI 머티리얼을 보존한 Post Process 부모/인스턴스 생성.
- 원본 텍스처, 방사형 투명도, 인스턴스 색상 재사용.
- 화면 사각 영역과 실루엣 제외 스텐실/가시성 깊이 비교.
- BP용 RenderBox, EffectOpacity, TargetStencil, DepthBias, EdgeSoftnessPixels 파라미터.
- 생성 스크립트 및 인수인계/설계/진행도 문서.

## 검증 완료

- 에디터에서 두 에셋 저장을 로그로 확인.
- Domain Post Process, After Tonemapping 위치 및 MI 부모 확인.
- 파라미터 초기값과 BaseColor 원본 복사 확인.
- 그래프 17노드, 연결 진단 오류 없음.
- 에디터 compiled statistics 조회: pixel shader 144 instructions, 3 samplers, 8 pixel texture samples.
  이는 현재 에디터의 통계이며 패키징 대상별 성능 측정은 아니다.

## 미연결/미검증

- 실제 카메라 Blendable, 락온 타겟 스텐실 수명, RenderBox 갱신은 연결하지 않았다.
- 실제 적 실루엣과 가림, 타겟 변경/해제 연출, 해상도/DPI 조합은 게임 화면에서 미검증.
- 패키징, 분할 화면은 미검증. C++ 변경이 없어 C++ 빌드는 실행하지 않았다.

## 다음 단계

인수인계 문서에 따라 BP에서 MID를 생성하고 카메라에 연결한 뒤 영역과 스텐실을 공급한다.
EffectOpacity 0/1, 타겟 앞의 장애물, 기존 스캔 스텐실과 공존하는 경우를 확인한다.
