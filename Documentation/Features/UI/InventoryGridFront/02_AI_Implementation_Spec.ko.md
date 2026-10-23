# Grid Front 점 패턴 구현 명세

2026-10-13

## 변경 범위

M_InventoryGridFront만 변경한다. MF_InventoryGridFront의 기존 격자·십자가 로직과
Back 머티리얼, 사용자 위젯 디자인은 수정하지 않는다.
발견한 참조자는 WBP_InventoryPlayerWidget이며 기존 머티리얼 참조로 새 패턴을 사용한다.

## 그래프

- Scalar Parameter 4개: DotEveryX, DotEveryY, DotRadiusPixels, DotBrightness.
- Custom 노드 1개: Dots at base-grid intersections (pixel AA).
- Max 노드 1개: 기존 Pattern과 Dot 마스크를 합친다.
- 기존 Color * Grid 노드의 B 입력만 합친 결과로 교체한다.
- Opacity 경로는 유지한다.

Custom 입력은 기존 SquareUV, GridScale 및 위 파라미터다.

```text
cells = SquareUV * max(GridScale, 1)
interval = max(round(DotEveryXY), 1)
delta = (frac(cells / interval + 0.5) - 0.5) * interval
pixelSize = 각 cells 성분의 ddx/ddy 벡터 길이, 최소 0.00001
distance = length(delta / pixelSize)
mask = 1 - smoothstep(max(radius - 0.5, 0), radius + 0.5, distance)
result = mask * max(brightness, 0) * step(0.00001, radius)
```

점은 격자 원점/교차점에 정렬된다. 원형 거리장을 픽셀 단위로 평가하며 가장자리 약 1픽셀에
완화 구간을 둔다. 간격의 0 나눗셈과 반지름 0에서 남는 점을 방지한다.
페이드·GridScale을 별도로 복제하지 않는다.

### 점 색상 분리

DotColor Vector Parameter와 DotColor * Dot 마스크 Multiply를 추가했다.
최종 RGB는 Max(GridColor * 기존 Pattern, DotColor * Dot 마스크)다.
기존 Max 노드를 재사용하고 기존 격자 Multiply의 B는 원래 Pattern으로 복원했다.
DotColor의 최초 기본값은 당시 GridColor와 동일해 기존 외형을 유지한다.
색상은 RGB를 사용하고 점 밝기는 DotBrightness로 조절한다.
아래 19 → 25 노드/PS 105 통계는 색상 분리 전 기록이다.

## 검증과 복구

노드 수 19 → 25. 컴파일 통계 VS 47 → 47, PS 81 → 105.
get_statistics의 num_samplers는 변경 전후 2이고 추가 텍스처 샘플 노드는 없다.
소스 C++ 변경과 DLL 빌드는 필요 없다.
원본은 Saved/Backups/InventoryGridDots-20261013/M_Inventory_GridFront.uasset에 보관했다.
점 밝기 0으로 기존 패턴만 표시할 수 있다.
