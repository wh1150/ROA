# 타겟 배경 노이즈 포스트프로세스 사용법

## 생성 에셋

경로: `/Game/Ter/UI/Hud/TargetInfo/Material/`

- `M_PP_TargetInfoBackgroundNoise`: Post Process, Scene Color After Tonemapping.
- `MI_PP_TargetInfoBackgroundNoise`: BP에서 Dynamic Material Instance를 만들 때 사용할 원본.

기존 UI 머티리얼과 위젯은 변경하지 않았다. 현재 카메라와 락온 상태에는 자동 연결하지 않았다.
이 머티리얼은 UMG Image의 Brush가 아니라 카메라/Post Process의 Blendable에 넣는다.
화면 영역에 노이즈를 합성하면서 해당 스텐실의 보이는 적 실루엣을 제외한다.
실제 3D 배경 물체를 추가하는 방식은 아니다.

## BP 연결

1. 카메라 효과를 관리하는 BP에서 `Create Dynamic Material Instance`를 한 번 호출한다.
   Parent는 `MI_PP_TargetInfoBackgroundNoise`로 지정하고 반환값을 변수로 저장한다.
2. 실제 화면을 렌더링하는 Camera Component의 `Add or Update Blendable`에 저장한 MID를 넣는다.
   Weight는 1, 카메라의 Post Process Blend Weight도 효과가 적용되는 값으로 설정한다.
   별도 Post Process Volume으로 시험할 경우 Infinite Extent(Unbound)를 켜고 같은 MID를 연결한다.
3. `Set Vector Parameter Value`로 `RenderBox`를 설정한다.
   RGBA 순서가 `(왼쪽 X, 위쪽 Y, 오른쪽 X, 아래쪽 Y)`이며 모두 뷰포트 기준 0~1 좌표다.
   예: `(0.3, 0.2, 0.7, 0.8)`은 화면 가운데의 사각 영역이다. A는 투명도가 아닌 아래쪽 Y다.
4. 락온한 적의 대상 Mesh Component에 `Set Render Custom Depth(true)`를 적용한다.
   `Set Custom Depth Stencil Value`와 MID의 `TargetStencil`을 같은 값으로 맞춘다. 기본값은 1이다.
   기존 스캔/아웃라인이 이미 사용하는 값은 덮어쓰지 말고 해당 시스템과 조율한다.
5. `Set Scalar Parameter Value`로 `EffectOpacity`를 1로 설정하면 표시된다. 기본값 0은 꺼짐이다.
   락온 해제, 타겟 소멸 또는 유효한 영역이 없을 때는 0으로 되돌린다.
6. 타겟 이동/화면 크기 변경 시 영역을 갱신한다. MID 생성이나 Blendable 추가를 매 프레임 반복하지 않는다.

프로젝트는 이미 `r.CustomDepth=3`으로 스텐실 사용이 활성화되어 있다.
같은 스텐실 값을 가진 다른 물체도 사각 영역 내에서 제외된다. 특정 적만 제외하려면 값의 소유를 관리한다.
CustomDepth가 SceneDepth보다 뒤에 있는 가려진 적은 제외하지 않는다.
투명 메시가 CustomDepth를 쓰지 않는 경우 해당 부분은 별도 머티리얼 설정이 필요하다.

## 기존 타겟 바운드와 좌표

타겟 위젯의 `Get Target Screen Bounds`는 **그 위젯의 로컬 좌표**를 반환한다.
픽셀 좌표라고 가정하여 Get Viewport Size로 바로 나누면 DPI/부모 변환 때문에 틀어질 수 있다.

`Get Cached Geometry` → `Local to Viewport`로 Min/Max를 변환한 뒤,
반환되는 **Pixel Position**을 같은 플레이어 뷰포트의 픽셀 크기로 나눠 RenderBox에 전달한다.
단일 플레이어 전체 뷰포트 기준이며 분할 화면의 플레이어 영역 보정은 아직 검증하지 않았다.
현재 함수는 ScreenBounds를 반환하므로 코너 애니메이션의 임시 확장/축소 영역과 자동 일치하는 연결은 아니다.
애니메이션 도형 자체를 따라가려면 BP 연결 단계에서 원하는 영역/표시 시간을 선택해야 한다.

## 조절 값

| 파라미터 | 의미 |
|---|---|
| BaseColor | 기존 MI_TargetInfoBackgroundNoise에서 복사한 노이즈 색 |
| RenderBox | 뷰포트 정규화 Min X/Y, Max X/Y |
| EffectOpacity | 0은 꺼짐, 1은 기존 UI의 강도. 원본의 방사형 마스크 × 0.15를 유지 |
| TargetStencil | 제외할 적의 스텐실 ID, 1~255 |
| DepthBias | 가시성 깊이 비교 오차 허용, cm. 기본 1 |
| EdgeSoftnessPixels | 사각 영역 가장자리 페더 폭, 픽셀. 기본 1 |

## 확인 범위

에셋 저장, 부모/파라미터/그래프 연결, 에디터 셰이더 컴파일을 확인했다.
게임 카메라 연결, 실제 적 실루엣 합성, 패키징과 분할 화면은 아직 검증하지 않았다.
