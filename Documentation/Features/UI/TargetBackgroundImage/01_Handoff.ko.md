# 타겟 인포 Image 배경 연결

WBP_TargetInfoHUD의 Designer에서 Image를 직접 배치하고 이름을 `BackgroundImage`로 설정한다.
이름이 다르거나 중첩 WBP 안에 있다면 Pre Construct에서 `Bind Background Image`에 Image를 전달한다.
Class Defaults의 `Target Info / Appearance / Materials / Background Material`에 UI 머티리얼 인스턴스를 지정한다.
기존 `MI_TargetInfoBackgroundNoise` 같은 UI용 에셋을 사용한다. `MI_PP_...`는 Image용이 아니다.

런타임 변경은 `Set Background Material`을 호출한다. None을 전달하면 이미지 리소스를 비운다.
연결된 Image의 브러시 리소스만 변경하며 크기·Tint·슬롯·가시성·계층 순서는 BP가 결정한다.
Background Material이 비어 있으면 초기화 시 Designer의 기존 브러시는 그대로 둔다.

배경은 Overlay에서 내용보다 먼저 배치하고 Hit Test Invisible로 설정하는 것이 적절하다.
렌더박스에 맞출 크기와 위치, 생성/소멸 애니메이션은 BP에서 연결한다.
`Get Target Screen Bounds`의 Min/Max는 타겟 위젯 로컬 좌표이며 Min 위치와 Max-Min 크기로 활용한다.
코너스캔 애니메이션의 임시 확장/축소 영역을 자동으로 따라가는 기능은 이번 변경에 포함하지 않는다.

이번 변경은 기능 노출이며 기존 WBP에 Image를 추가하거나 레이아웃을 변경하지 않았다.
화면 위젯 Image이므로 월드의 적보다 뒤로 합성되지는 않는다.
