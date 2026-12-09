# 진행 현황: Skill Circuit Traces

기준 브랜치 `develop`, 기준 커밋 `36ea4015bf61a184251668478a2fda10abf7b845`. 2026-11-18 03:22 KST 기록, 새 에셋과 문서는 미커밋이다.

## 완료

- `M_UI_SkillCircuitTraces` 생성 및 UI/Translucent/Unlit 설정.
- 흰색 PCB식 보조 배선, 45도·직각 분기, 네모 패드와 원형 비아를 UV 기반으로 제작.
- `LineColor`, `LineOpacity`, `TraceWidth`, `PatternScale` 파라미터 제공.
- 반복 경계의 십자 이음 현상을 미리보기에서 발견했고, 반복 전 UV 기준 AA 계산으로 수정.
- 컴파일된 Material HLSL을 읽고 Pixel Shader statistics를 확인했다. 미리보기에는 분기 배선이 보이고 반복 경계에 별도 십자선이 남지 않는다.
- 기존 `M_UI_SkillIcon` 변경은 원래 13개 노드/13개 연결과 출력으로 되돌렸다.

## 미완료/미검증

- `WBP_SkillScreen`의 `Overlay_0`에 `SkillCircuitTraces` Image를 추가하고 `M_UI_SkillCircuitTraces`를 브러시에 할당했다. `HitTestInvisible`로 설정하고 위젯 에셋을 저장했다.
- 현재 패턴은 정적 UV 장식이다. 동적 메인 연결선의 실제 경로를 따라 분기하지 않는다.
- PIE에서 실제 화면 구성, 노드 주변 배치, 해상도별 반복 밀도를 확인하지 않았다. 디자이너 프리뷰에서 이미지 레이어가 트리 뒤에 있는 것은 확인했다.
- 프로젝트 C++ 빌드는 수행하지 않았다.

## 다음 단계

PIE에서 배선의 반복 밀도와 노드 주변 배치를 확인한다. 경로에 부착된 분기가 필요하면 `UTerSkillTreeWidget::DrawEdgeDecor`의 실제 경로 좌표를 사용해 별도 라인 생성으로 연결한다.

## Skill Tree 연결선 방향과 오프셋

기준 develop / aaa3c144a · 2026-12-09 KST · 미커밋 변경 포함

이전 Counter Diagonal, 길이, 임곗값 변경을 롤백했다. 가로·세로 선택과 연결 기준점 오프셋을 구현했다. 변경 범위 diff 확인 완료. 빌드와 PIE는 미실행이다.

## Trace 각도 통일

기준 develop / aaa3c144a · 2026-12-09 KST · 미커밋 변경 포함

대표 좌표 및 Line Bend 경계값의 기하 검산과 변경 범위 diff 검사 완료. C++ 빌드와 PIE는 미실행.
