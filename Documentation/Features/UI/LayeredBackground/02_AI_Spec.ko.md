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
