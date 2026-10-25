# 모듈 소켓 진행도

## 2026-10-13

- 빈 M_ModuleSocket과 T_ModuleSocket의 RGB/알파 확인.
- 원본 머티리얼 백업.
- UI Translucent 설정, 텍스처 알파 Opacity 연결, BaseColor 파라미터 추가.
- recompile_material 및 save_loaded_asset 성공, 컴파일 통계 확인.
- 머티리얼 미리보기 캡처: Saved/Screenshots/MCP_20261013_163822.png.
- 실제 위젯 Brush 교체·PIE 검증은 수행하지 않았다.

### 열린 편집본 불일치 수정

첫 작업은 원본 UObject에 저장됐지만 기존 머티리얼 편집기는 이전 복사본을 표시하고 있었다.
후속 확인에서 Surface/Opaque와 연결 없는 Texture Sample 하나로 되돌아간 상태를 발견했다.
대상 편집기가 닫힌 상태를 확인한 후 기존 Texture Sample을 재사용해 다시 연결하고 저장했다.
새로 연 편집기 화면에서 User Interface/Translucent, BaseColor RGB → Final Color,
Texture A → Opacity의 실제 연결선을 확인했다.
증거: Saved/Screenshots/MCP_20261013_164336.png.
이 캡처에서는 왼쪽 렌더 미리보기가 검게 표시되어 소켓 외형 확인까지 성공했다고 보지 않는다.
저장 API와 두 출력 입력 노드 확인은 통과했다.

### 흰 라인 색상 곱셈 명시

사용자 정정에 따라 Texture RGB × BaseColor RGB Multiply를 추가하고 Final Color에 연결했다.
Texture A → Opacity는 유지했다. 편집기를 먼저 닫고 수정·저장 후 다시 열었다.
Multiply의 실제 입력 두 개와 Final Color/Opacity 입력 노드를 확인했다.
캡처: Saved/Screenshots/MCP_20261013_164836.png.

## 2026-10-23 — 소켓 선택 표시 미표시 수정

- 증상: ModuleSocketList 선택 시 SocketSelectionIndicatorImage가 리스트 왼쪽에 나타나지 않음.
- 원인: 생성 시 ResetSocketSelection이 첫 Paint 전에 표시기를 Hidden으로 만들어 캐시 지오메트리가 0으로 남았고,
  UpdateSelectionIndicator가 크기 0이면 계속 대기해 표시 단계에 도달하지 못했다.
- 구현 완료: TerInventoryPlayerPresentation.cpp에서 투명 배치로 1프레임 측정 후 Designer 불투명도로 표시.
- 검증: Live Coding 컴파일 성공. PIE 화면 확인은 사용자 확인 대기.
