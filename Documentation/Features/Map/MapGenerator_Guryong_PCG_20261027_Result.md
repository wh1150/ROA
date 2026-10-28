# 구룡마을 Slum PCG 생성 결과

- 결과 맵: `/Game/Ter/Map/Generated/L_Guryong_PCG_20261027_v2`
- 보존한 원본 맵: `/Game/Ter/Map/Generated/L_Guryong_RGB_20261027_v1`
- Generator: `Guryong_MapGenerator_PCG_20261027`
- 축척: 67.5884450327 cm/pixel. 지도 영역 약 1182.80 × 607.62 m.
- 시드: 2710. 건물마다 디테일 목표 2개.

| 구분 | 생성 개수 |
|---|---:|
| SM_slum_1 | 44 |
| SM_slum_2 | 51 |
| SM_slum_3 | 51 |
| SM_slum_4 | 53 |
| SM_slum_5 | 55 |
| SM_slum_6 | 49 |
| 건물 합계 | 303 |
| SM_slum_detail_1 | 66 |
| SM_slum_detail_2 | 41 |
| SM_slum_detail_3 | 38 |
| SM_slum_details_4 | 72 |
| SM_slum_details_5 | 58 |
| SM_slum_details_6 | 79 |
| SM_slum_details_7 | 102 |
| 디테일 합계 | 456 |
| 도로 중심선 Spline Actor | 87 |
| 교차 지점 Spline Actor | 47 |
| 도로 타일 인스턴스 | 615 |
| 도로 메시 컴포넌트 | 186 |

도로에는 직선 `SM_road_1`, 곡선 `SM_road_2`, 분기 `SM_road_3` 모두 사용됐습니다. 디테일 606개를 목표로 탐색했으며, 도로·건물·기존 디테일과 겹치는 후보를 제외해 456개를 배치했습니다. 건물과 디테일은 PCG 인스턴스이고, 도로는 PCG managed resource에 등록된 런타임 Actor입니다. 도로는 제어점마다 타일을 압축하지 않고 전체 Spline 길이로 간격을 나누며, 진행 방향 변화가 15도 이상이면 곡선을 선택합니다. 세 경로 이상이 모이는 끝점 군집에는 분기 메시를 배치합니다.

## 검증

- `TerGameEditor Win64 Development` 전체 빌드 성공.
- `Ter.MapImport` 자동화 테스트 7개 통과: 기존 이미지 처리·축척 편집·저장 기능, PCG 간격 배치, 도로 중심선과 좌우 방향, Settlement 교체·중복 없는 재생성·범위를 제한한 정리. 제어점을 2개에서 501개로 늘려도 100m 도로가 동일한 25개 타일로 생성되는 회귀 테스트 포함.
- 실제 6종 건물·7종 디테일·3종 도로 에셋으로 PCG 생성 후 메시별 인스턴스와 도로 구간 확인.
- 같은 입력과 시드로 두 번 생성한 결과의 개수·위치·축척·도로 메시 구성이 일치.
- `.umap` 저장 후 재로드해 같은 결과 확인.
- 재로드된 PCG 관리 리소스를 정리해 건물·디테일 인스턴스와 도로 Actor 모두 제거되는 것 확인. 정리 결과는 저장하지 않고, 생성 결과가 있는 맵을 다시 로드해 복원 확인.
- 실제 PIE 월드에서 건물 303개, 디테일 456개, 도로 타일 615개와 도로 Actor 134개 유지 확인. 인스턴스 메시 컴포넌트 199개(건물·디테일 13개 + 도로 186개)의 표시 상태가 켜져 있으며 누락된 재질 슬롯은 0개입니다.
- PIE 화면으로 검토했습니다. 짧은 제어점 구간에 곡선·분기 메시가 압축되어 생기던 삼각형 형태는 개선됐으나, 교차 지점의 Y자 방향 및 도로 가장자리의 겹침·틈은 남아 있습니다. 검토용 조명과 바닥 Actor는 PIE에서만 만들었으며 결과 맵에는 저장하지 않았습니다.

기계 판독 결과: `Saved/MapGeneration/Guryong_PCG_20261027/generation_result.json`. 최종 자동화 보고서: `Saved/Automation/MapSettlement_Final_20261027/index.json`.

PIE 수량·재질 검사: `Saved/MapGeneration/Guryong_PCG_20261027/pie_result.json`. 화면: `overview_typed_pie.png`, `road_typed_pie.png`(같은 폴더).

## 사용

Generator를 선택하고 `Map Generation → Settlement PCG → Generate Settlement PCG`를 누릅니다. 상세 사용법은 [MapGenerator.md](MapGenerator.md)를 참고하세요. 이 맵을 열기 전에 현재 작업 맵의 변경사항을 저장하세요.

## 한계

RGB 마스크는 AI로 만든 근사 형상입니다. 높이·지형·건물 용도는 입력에서 추정하지 않습니다. 건물은 영역마다 하나를 균일 축척으로 맞추며 최대 2배로 제한했습니다. 교차 지점은 제공된 Y자 메시의 대략적인 배치이며 각 도로의 진입 각도까지 맞춘 접합은 아닙니다. 교차로 접합, 급한 굴곡의 메시 연결과 텍스처 타일 경계는 후속 시각 보정 대상입니다. 도로 타일은 Actor별·메시별 인스턴스로 묶지만 실제 플레이 거리와 플랫폼에서 성능 측정이 필요합니다. 배치 결과 맵에는 조명·지형을 추가하지 않았으며 패키징된 빌드는 아직 검증하지 않았습니다.
