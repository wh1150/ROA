# 모듈 소켓 구현 명세

2026-10-13

검사 시 M_ModuleSocket은 MD_Surface/Opaque인 빈 머티리얼이었다.
T_ModuleSocket은 512×512 RGBA이며 RGB는 모두 255, 알파는 0~255다.
최종 요청에 따라 Texture RGB와 BaseColor를 Multiply한 결과를 Final Color로 연결한다.

- Domain: User Interface.
- Blend Mode: Translucent.
- Vector Parameter BaseColor, 기본 white, Group Appearance.
- Texture RGB × BaseColor RGB → Emissive/Final Color.
- Texture Sample T_ModuleSocket, A → Opacity.
- 기존 텍스처와 위젯 디자인은 수정하지 않는다.
- 백업: Saved/Backups/ModuleSocket-20261013/M_Inventory_ModuleSocket.uasset.

컴파일 통계: VS 47, PS 48, pixel texture samples 1.
