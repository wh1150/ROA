# 모듈 소켓 머티리얼 사용 안내

2026-10-13

`/Game/Ter/UI/FrontEnd/Inventory/Materials/M_Inventory_ModuleSocket`을 UI용으로 구성했다.
`T_ModuleSocket`의 알파가 0인 영역은 그리지 않고, 흰색 소켓 부분만 표시한다.
머티리얼 인스턴스의 `Appearance → BaseColor`에서 소켓 RGB 색상을 조절한다.
BP에서는 해당 머티리얼의 Dynamic Material Instance에
`Set Vector Parameter Value`, Parameter Name=`BaseColor`로 색을 전달한다.
색상의 A는 사용하지 않으며 투명도는 원본 텍스처 알파를 따른다.

위젯 Image의 Brush에 이 머티리얼 또는 인스턴스를 지정하면 된다.
이번 작업에서는 위젯 Brush를 교체하지 않았다.
