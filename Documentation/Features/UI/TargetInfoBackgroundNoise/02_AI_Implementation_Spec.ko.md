# AI 공유: 타겟 배경 포스트프로세스 설계

## 요구와 범위

타겟 상자 내부에 기존 MI_TargetInfoBackgroundNoise를 표시하되 적보다 뒤, HUD보다 앞서 합성한다.
이번 요청은 별도 Post Process 버전 생성이다. 기존 UI 머티리얼, BP 계층, 카메라와 적 설정은 수정하지 않는다.
C++ UI 레이아웃이나 런타임 자동 연결을 추가하지 않는다. 연결 책임은 BP에 둔다.

## 그래프

M_BackgroundNoise를 별도 이름으로 복제하여 MD_POST_PROCESS/BLEND_OPAQUE로 바꾸고
BL_SCENE_COLOR_AFTER_TONEMAPPING에서 PostProcessInput0와 합성한다.
T_RowLine × BaseColor, RadialGradientExponential × 0.15를 원본에서 유지한다.
미사용 TextureCoordinate는 제거하고 텍스처와 방사형 그라데이션 UV 모두
`(ViewportUV - RenderBox.xy) / max(RenderBox.zw - RenderBox.xy, epsilon)`로 연결했다.

사각 마스크는 RenderBox의 유효한 크기를 검사하며 ddx/ddy 기반 픽셀 폭으로 가장자리를 페더한다.
CustomStencil이 TargetStencil(1~255)과 같고 CustomDepth <= SceneDepth + DepthBias인 픽셀은 합성에서 제외한다.
SceneTexture 노드 UV는 연결하지 않아 엔진 기본 SceneTexture 좌표 변환을 사용한다.
RenderBox는 VectorParameter의 RGBA 출력으로 Custom 입력에 연결한다. RGB로 연결하면 아래쪽 Y가 누락된다.

최종 RGB = lerp(PostProcessInput0, NoiseRGB,
원본 NoiseOpacity × EffectOpacity × 사각 coverage × (1 - visibleTargetMask)).
EffectOpacity 기본 0은 비활성일 때 원본 화면이 그대로 나오도록 한다.
원본 MI의 BaseColor만 새 MI에 복사했으며 관련 없는 RefractionDepthBias override는 복사하지 않는다.

## 구현 위치

- 생성: Scripts/Editor/CreateTargetInfoPostProcessMaterial.py
- 결과: Content/Ter/UI/Hud/TargetInfo/Material/M_PP_TargetInfoBackgroundNoise.uasset
- 인스턴스: 같은 폴더 MI_PP_TargetInfoBackgroundNoise.uasset

스크립트는 기존 결과 에셋이 있으면 중단하여 이후 디자이너 수정을 덮어쓰지 않는다.
프로젝트 기존 CustomDepth 3과 스캔 스텐실 사용 경로가 있으므로 연결 단계에서 값 충돌을 확인한다.
머티리얼의 BP 사용법과 좌표 변환 계약은 인수인계 문서에 기록했다.
