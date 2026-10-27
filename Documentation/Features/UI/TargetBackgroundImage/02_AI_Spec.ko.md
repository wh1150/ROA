# 타겟 배경 머티리얼 BP 바인딩 설계

사용자 확정: PostProcess가 아닌 타겟 박스 안의 위젯 Image 배경.
기존 TerTargetInfoWidget에 BackgroundMaterial(EditAnywhere/BlueprintSetter),
BackgroundImage(BindWidgetOptional), BindBackgroundImage, SetBackgroundMaterial을 추가한다.
NativePreConstruct에서 설정된 머티리얼을 반영하므로 디자이너 미리보기에서도 사용할 수 있다.
Brush를 복사한 뒤 ResourceObject만 바꿔 기존 Image 크기/Tint 등을 보존한다.
초기화·바인딩 시 Material이 없으면 기존 Designer Brush를 유지한다.
명시적인 Setter(nullptr)는 기존 리소스를 비운다.

C++에서 Image/컨테이너를 만들거나 크기·위치·순서·부모·가시성을 설정하지 않는다.
기존 BP 계층은 변경하지 않는다. 별도 MID는 생성하지 않으며 필요하면 BP에서 Image의
Get Dynamic Material을 사용한다. 마커와 리더라인 머티리얼 설정은 건드리지 않는다.
