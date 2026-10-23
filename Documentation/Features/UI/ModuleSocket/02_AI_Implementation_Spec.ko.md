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

## 2026-10-23 — 소켓 선택 표시(SocketSelectionIndicator) 측정 규칙

UpdateSelectionIndicator는 표시기 GetCachedGeometry로 위치를 계산한다. Hidden/Collapsed 위젯은 Paint되지 않아
캐시 크기가 0이므로, 크기 0이면 RenderOpacity 0 + SelfHitTestInvisible로 한 프레임 배치해 측정한다.
측정 후 위치를 계산하면 불투명도를 위젯 Archetype(Designer) 값으로 복원하고 표시한다.
ResetSocketSelection의 Hidden 처리와 BP 레이아웃·브러시 소유는 변경하지 않는다.
