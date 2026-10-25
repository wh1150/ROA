# InventoryDots 구현 명세

대상: /Game/Ter/UI/FrontEnd/Inventory/Materials/Suget/M_InventoryDots.
Final Color = CenterColor RGB.
Opacity = Lerp(0, MF_InventoryCRTDots, DotStrength) × 기존 Opacity/RightFade 경로.
기존 점 Lerp의 ConstA를 1에서 0으로 수정해 점 사이 배경을 투명하게 한다.
기존 CRT 함수와 다른 머티리얼은 변경하지 않는다.
후속 정리 요청으로 출력에서 도달하지 않는 기존 그래프를 삭제했다. 54개 중 15개만 남겼다.
외부 수정 후 refresh_material_editor로 열린 편집기 복사본을 갱신한다.
