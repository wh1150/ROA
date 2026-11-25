# KeyHint 외형 설정
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:19 KST · 미커밋 변경 포함

빌드 후 WBP 디자이너에서 배치된 KeyHint를 선택하고 Details의 Ter → KeyHint → Appearance를 열거나, /Game/Ter/UI/FrontEnd/Common/WBP_KeyHint (부모 TerKeyHintWidget)의 Class Defaults를 엽니다.
- Key Icon Override에 Texture2D를 지정하면 키보드와 패드 모두 그 그림을 사용합니다. 비우면 기본 키 아이콘을 표시합니다.
- Override Icon Color를 켜고 Icon Color Override에서 색과 알파를 지정합니다.
- Override Background Color를 켜고 Background Color Override에서 색과 알파를 지정합니다. 기존 배경 브러시에 곱해지는 색입니다.

아이콘과 두 색을 한 인스턴스에 지정하고, 다른 KeyHint가 기존 외형을 유지하는지 확인합니다. 설정을 비우거나 끈 뒤 기본 외형이 돌아오는지, 키보드와 패드를 전환하거나 메뉴를 다시 열어도 설정이 적용되는지 확인합니다. 별도 ViewModel 또는 View Binding은 필요 없습니다.