# 스킬 트리 PCB 보조 배선 머테리얼

기준 브랜치 `develop`, 기준 커밋 `36ea4015bf61a184251668478a2fda10abf7b845`. 2026-11-18 03:22 KST 기록이며 새 머테리얼과 문서는 미커밋 상태다.

## 목적

스킬 트리의 메인 연결선을 대체하지 않고, 주변에 배치할 흰색 PCB 분기선과 패드 장식을 제공한다.

## 에셋

- `/Game/Ter/UI/Style/Materials/M_UI_SkillCircuitTraces`
- UI 도메인, Translucent, Unlit 머테리얼이다.
- UV 공간에 45도·직각 분기선, 네모 패드, 원형 비아를 절차적으로 그린다.
- 기본 흰색이며 텍스처 샘플을 사용하지 않는다.

## 사용 방법

`WBP_SkillScreen`의 `Overlay_0`에 `SkillCircuitTraces` Image가 추가되어 있으며 `M_UI_SkillCircuitTraces`가 브러시에 연결되어 있다. 전체 화면 배경 위, 스킬 트리 콘텐츠 아래에 렌더링되며 `HitTestInvisible`이라 입력을 가로채지 않는다.

머테리얼 파라미터는 Material Instance에서 조정한다.

- `LineColor`: 선 색상. 기본 흰색.
- `LineOpacity`: 선 투명도. 기본 `0.7`.
- `TraceWidth`: UV 타일 기준 선 굵기. 기본 `0.004`.
- `PatternScale`: UV 반복 수. 기본 `2`.

## 확인한 내용과 제한

머테리얼 에디터 미리보기에서 분기 배선, 패드, 반복 경계의 이음선을 확인했다. WBP 디자이너에서도 Image가 스킬 트리 콘텐츠 아래에 놓인 것을 확인했다. 현재는 UV 타일 장식이며, C++에서 그리는 개별 메인 선의 경로를 실시간으로 추적하지 않는다. 메인 경로마다 정확히 분기해야 하면 스킬 트리의 선 지오메트리와 연결하는 별도 작업이 필요하다.

PIE 화면에 실제 적용한 확인은 아직 하지 않았다. 프로젝트 C++ 빌드도 수행하지 않았다.
