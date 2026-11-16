## 2026-11-14 · RGB 프레임 마스크

상태색 연결 범위는 모듈 정보 카드의 기존 C++ 표시 경로다. `UTerInventorySocketWidget::RefreshCardColors`에서 기존 엔트리 상태색이 바뀔 때 디자이너 이미지 `InfoBackground_1`의 Color and Opacity를 적용해 Dots/CRT/그리드 합성 결과를 한 번에 착색한다. 기존 MVVM 입력은 `ApplyModulePresentation`이다. 신규 MID, Tick, 머티리얼 파라미터는 없다. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 KST.

모듈 정보 카드 후속 수정. `WBP_ModuleInfoWidget`의 InfoBackground와 InfoBackground_1은 같은 InfoOverlay의 Fill/Fill, 패딩 0, 기본 변환이다. 두 MI는 같은 Tile_Chamfer 텍스처를 쓰는데 배경의 FrameDesign은 (130,40,0,0), FixedMargins는 Panel_Angled의 (118,37,27,30)이었다. 배경 MI에 외곽선 MI의 FrameDesign (70,66,0,0), FixedMargins (13,42,13,21), CornerScale 1을 적용했다. 위젯 레이아웃과 마스크 텍스처는 사용자의 편집 상태를 보존했다. 추가 런타임 갱신은 없다. 기준 develop / 3af4e63d8 및 미커밋 변경, 2026-11-14 KST.

기준: develop / 3af4e63d8 + 기존 미커밋 변경. 갱신: 2026-11-14 KST.

승인 범위는 공유 M_UI_LayeredBackground에서 지정 RGB 마스크 영역에만 최종 배경 레이어를 표시하는 기능이다. 실제 Opacity 입력 MaterialExpressionMultiply_1을 보존하고 새 Multiply에 선택 커버리지를 연결한다. Emissive 입력 MaterialExpressionMultiply_0 및 활성 Composite의 패턴 그라디언트는 그대로 둔다. straight RGB는 건드리지 않고 alpha만 곱하여 가장자리 이중 감쇠를 피한다.

Use Frame Mask(false) StaticSwitch가 꺼졌을 때 커버리지는 상수1이다. Frame Mask Texture LinearColor 샘플 하나의 R/G/B를 Mask Red(false)/Green(false)/Blue(true) StaticSwitch로 선택하고 Max 합집합 후 비율 유지 coverage를 곱한다. 원본 RGB 텍스처는 수정하지 않았다. FrameDesign/FixedMargins/CornerScale 및 GetUserInterfaceUV의 Normalized UV/Pixel Size로 M_UI_Frame의 실제 Fixed frame margins and aspect fit 코드와 같은 좌표 보정식을 사용한다. 같은 위젯 크기와 같은 설정에서 프레임과 맞는다. 후속 프레임 UV 식 변경 시 두 마스터 동기화 필요. 런타임 텍스처→프레임 프리셋 검색/로딩은 없다.

새 예제 MI_BG_FrameMasked만 생성했다. 기존 참조 MI 11개 설정 및 두 사용자 미저장 패키지는 보존했다. 기본 마스터 통계는 수정 전후 PS36/샘플3으로 동일하나 이는 에디터 정적 통계이며 GPU 시간 측정이 아니다. 마스크 활성 시 추가 텍스처 샘플/UV 계산이 필요하다. StaticSwitch는 MI에서 정적으로 설정하고 프레임별 파라미터 갱신은 추가하지 않았다.

로컬 저작 스크립트 Saved/AddLayeredBackgroundFrameMask.py, 백업/적용 보고 Saved/Backups/LayeredBackground-Mask-20261114. 정적 핀 이름이 A/B가 아닌 True/False임을 확인하고 새 노드만 이어 수정했다. 에디터 스크립트는 실행된 기능 구현물이며 런타임 의존성이 아니다.

# UI 레이어 배경 머테리얼 — 설계

## 2026-11-13 · 패턴 그라디언트

후속 확인에서 열려 있는 머테리얼 에디터의 임시 사본과 실제 에셋이 모두 이전 합성식이었다. 두 사본의 활성 Composite를 동일하게 수정한 뒤 마스터만 저장했다. 미저장 SocketHeader MI의 값은 편집하지 않았다.

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 요청 범위는 공유 마스터의 점과 그리드 합성이다. Emissive와 Opacity가 실제 사용하는 Composite Custom 노드에서 Gradient premultiplied 값 `L1`로 `1 - L1.a + L1.rgb` 틴트를 계산한다. Box Grid, Dots, Cross Grid, Line Grid, Fine Grid의 premultiplied RGB에만 곱한다. 원래 패턴 알파와 레이어 순서를 사용한다. Gradient 스위치가 꺼지면 틴트는 1로 접힌다. 기존 파라미터와 MI 할당을 사용한다.

## 요구사항

비슷한 느낌의 스택 배경(Border/Image 2~5장)을 하나의 마스터 머테리얼 + MI로 통합한다(사용자 결정: A 소켓 타일,
B 투톤 바, C 모듈 소켓, D 패널 배경. HP바(MI_UI_Border_AA)와 SDF 버튼은 이미 단일 머테리얼이라 제외).

## 구조

- `M_UI_LayeredBackground`: MD_UI, Translucent. 레이어마다 Custom 노드 1개가 premultiplied `float4(rgb*a, a)`를
  반환하고 `Use <Layer>` StaticSwitch(기본 false)로 연결된다. False 입력은 Constant4(0)라 꺼진 레이어 코드는 컴파일에서 제거된다.
- Composite Custom 노드: `o = L + o*(1-L.a)`를 L0..L8 순서로 적용 → 직선 색 `o.rgb/o.a`, 불투명도 `o.a`.
  UMG에서 위젯을 겹친 프레임버퍼 블렌딩과 같은 식이다.
- 출력에 VertexColor를 곱한다(위젯 Color and Opacity, Border Brush Color/Tint 반영). 기존 머테리얼들도 실제 렌더에서
  Border 틴트가 반영되었음을 프리뷰로 확인했다(초록 점, 남색 타일).
- 파라미터 이름은 사람이 읽는 이름(공백 포함), Group = `NN Layer`, Switch SortPriority=-1.
- 각 레이어 식은 원본 머테리얼 그래프를 옮겼다: M_UI_Gradation(Gradient), M_UI_BoxGrid(Box Grid), M_UI_Noise(Texture,
  RadialGradientExponential 전개), M_UI_Dots/M_Inventory_DotsGradation(Dots, Backdrop=1이면 불투명 검정 바탕),
  M_UI_CrossGrid(Cross), M_Inventory_GridBack(Line Grid), M_Inventory_GridFront(Fine Grid, 하드코딩 상수는 파라미터화),
  M_Inventory_CRT(CRT, Time 사용, DotStrength>1 외삽 허용).
- 공통: `px = |ddx(u)|,|ddy(v)|`, `suv = UV/px*max(px)` (짧은 변 0..1 정사각 셀).
- 추가 파라미터: Fill Inset Pixels(SocketIconEntry 4px 패딩), Texture Offset X/Y Pixels(기존 노이즈 Image의 ±80px
  RenderTransform 이동).

## 위젯 변경 (BP 계층)

- 루트 Overlay(HeaderBack 등, 애니메이션 대상)는 유지하고 배경 레이어만 교체. 레이어 위젯은 모두 is_variable=false,
  C++ 참조 없음을 확인 후 삭제.
- 내용을 감싸는 Border(MainSocketEmpty_1, AdditionalSlotEmpty)는 Background 브러시만 MI로 교체하고 Tint를 흰색으로 리셋.
- 새 Image는 Overlay 슬롯 Fill/Fill, 기존 배경 위치(index 0, 블러가 있는 패널은 index 1)에 삽입.
- RC로 위젯을 추가/삭제하면 컴파일 시 WidgetVariableNameToGuidMap ensure가 1회 발생하고 컴파일러가 자동 보정한다.
  보정 후 저장했으며 재컴파일 시 재발하지 않음을 확인했다.

## 결정 근거

- 레이어 순서를 고정한 이유: 파라미터로 순서를 바꾸면 셰이더 분기/퍼뮤테이션이 커진다. 대상 스택은 고정 순서로 재현 가능했다.
- 원본 대비 픽셀 비교로 MI 값을 보정했다(SocketInfoPanel Texture Opacity 0.045, Cross Opacity 0.02).
