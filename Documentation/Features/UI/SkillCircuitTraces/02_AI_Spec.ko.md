# AI 인수인계: Skill Circuit Traces

기준 브랜치 `develop`, 기준 커밋 `36ea4015bf61a184251668478a2fda10abf7b845`. 2026-11-18 03:22 KST, 미커밋 변경 포함.

## 구현 에셋

`Content/Ter/UI/Style/Materials/M_UI_SkillCircuitTraces.uasset`

- `MD_UI`, `BLEND_Translucent`, `MSM_Unlit`.
- 그래프는 TextureCoordinate, Custom(Float1), VectorParameter, ScalarParameter 3개, Multiply로 구성되어 총 7개 표현식이다.
- Custom 출력은 UV 좌표에서 선분 SDF 최소 거리와 패드/비아 링을 계산한다. 분기선은 좌우 타일 경계 y=.20과 .74에서 이어져 2x2 반복에서도 경계가 연결된다.
- 타일 경계에서 `frac`의 도함수가 커지지 않도록 AA 폭은 반복 전 `scaledUV`에서 계산한다.
- 출력은 `LineColor`를 Emissive에, 선 마스크와 `LineOpacity`의 곱을 Opacity에 연결한다.
- 기본값 `LineColor=(1,1,1,1)`, `LineOpacity=.7`, `TraceWidth=.004`, `PatternScale=2`.
- 텍스처 샘플은 없다. 머테리얼 인스턴스 파라미터로 밝기/굵기/밀도를 조정한다.

## 관련 UI

`WBP_SkillScreen`은 `TerSkillScreenWidget`이다. `Overlay_0` 안에 `SkillCircuitTraces` Image를 추가하고 머테리얼을 Brush Resource로 할당했다. `HitTestInvisible`로 설정되어 입력은 통과한다. 전체 배경 UV 기준 정적 타일 장식이라 실제 SkillTree main-edge points에 부착되지는 않는다.

## 되돌림/범위

잘못 해석해 임시 변경했던 `M_UI_SkillIcon`은 추가 노드 3개를 제거하고 Emissive/Opacity 출력을 기존 `Multiply_0`/`Multiply_3`에 되돌렸다. 확인 시 기존 13 nodes, 13 connections, 기존 출력 두 개였다. `TerSkillTreeWidget` 및 기존 스킬 머테리얼은 수정하지 않았다.

## 검증 및 다음 단계

에디터에서 머테리얼 재컴파일과 preview capture를 확인했고, WBP 디자이너 프리뷰에서 Image 레이어 추가를 확인했다. 프로젝트 빌드 및 PIE는 실행하지 않았다. 런타임 밀도/가독성과 실제 노드 위치에 종속된 배선 여부는 PIE 확인이 남아 있다.

## Skill Tree 연결선 방향과 오프셋

기준 develop / aaa3c144a · 2026-12-09 KST · 미커밋 변경 포함

BuildEdgePoints가 부모와 자식의 연결 기준점에 독립 오프셋을 반영한 뒤 기존 끝점 절삭과 공통 폴리라인 경로를 사용한다. 강제 축의 간격이 짧으면 해당 축의 직선 구간을 남기기 위해 바깥 구간의 각도가 달라진다. 중간 길이와 임곗값 변경은 롤백했다.

## Trace 각도 통일

기준 develop / aaa3c144a · 2026-12-09 KST · 미커밋 변경 포함

중앙 축 변위가 부족한 경우 반대 축의 직선을 양끝에 분배하고 대각선을 두 구간으로 유지해 모든 전환이 45도가 되도록 한다.
