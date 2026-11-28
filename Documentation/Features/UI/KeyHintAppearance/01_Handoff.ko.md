# KeyHint 외형 설정
기준 develop / d6a3e5533a53de984b4653b0a56bbb8da42bee05 · 2026-11-19 19:19 KST · 미커밋 변경 포함

빌드 후 WBP 디자이너에서 배치된 KeyHint를 선택하고 Details의 Ter → KeyHint → Appearance를 열거나, /Game/Ter/UI/FrontEnd/Common/WBP_KeyHint (부모 TerKeyHintWidget)의 Class Defaults를 엽니다.
- Key Icon Override에 Texture2D를 지정하면 키보드와 패드 모두 그 그림을 사용합니다. 비우면 기본 키 아이콘을 표시합니다.
- Override Icon Color를 켜고 Icon Color Override에서 색과 알파를 지정합니다.
- Override Background Color를 켜고 Background Color Override에서 색과 알파를 지정합니다. 기존 배경 브러시에 곱해지는 색입니다.

아이콘과 두 색을 한 인스턴스에 지정하고, 다른 KeyHint가 기존 외형을 유지하는지 확인합니다. 설정을 비우거나 끈 뒤 기본 외형이 돌아오는지, 키보드와 패드를 전환하거나 메뉴를 다시 열어도 설정이 적용되는지 확인합니다. 별도 ViewModel 또는 View Binding은 필요 없습니다.
## 버튼 상태 및 진행 바 색

기준 develop / 86f9bf48a · 2026-11-27 23:51 KST · 미커밋 변경 포함

WBP_KeyHint의 클래스 기본값이나 KeyHint 인스턴스에서 Ter > KeyHint > Appearance > State Tint를 편집한다. 기본, 호버, 누름, 비활성 및 진행 바 채움 색은 모두 흰색이다. 서로 다른 색을 지정해 각각의 버튼 상태와 부분 채움을 확인한 뒤, 흰색으로 되돌려 기존 색이 표시되는지 확인한다.

## 요소별 상태 색

기준 develop / 86f9bf48a · 2026-11-28 00:13 KST · 미커밋 변경 포함

State Tint 아래 Icon, Background, Text, Progress에서 각각 기본·호버·누름·비활성 색을 지정한다. 한 그룹에만 색을 넣고 나머지를 흰색으로 두어 다른 요소가 같은 색으로 물들지 않는지 확인한다. 이전 버튼 상태 색은 Background에 표시되며, 이전 Progress Fill Tint는 Progress의 Normal Tint로 표시된다.
