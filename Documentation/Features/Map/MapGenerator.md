# Map Generator: 축척 편집 및 PCG 배치

## 이번 단계에서 구현한 기능

- 원본 이미지의 형상 데이터와 편집 가능한 외곽선 Spline을 에디터 맵에 저장합니다.
- `Calibrate Scale`은 원본 이미지상의 두 픽셀 좌표와 실제 거리(m)를 이용해 픽셀당 월드 거리(cm/px)를 계산합니다.
- `Apply Scale`은 편집된 XY 좌표와 접선에 축척을 재적용하고 Z 오프셋은 유지합니다. 관리 중인 건물 Actor를 중복 생성하지 않고 갱신합니다.
- `Generate Buildings`는 현재 외곽선의 제어점을 이용합니다. 건물의 바닥 형상은 다각형이며, Spline의 곡선을 샘플링해 반영하지는 않습니다.
- `Generate Spline Placement`는 Generator Actor가 소유하는 PCG Graph를 구성합니다. 흐름은 `Get Actor Data → Spline Sampler → Transform Points → Static Mesh Spawner 또는 Spawn Actor`입니다.
- PCG 배치 간격과 오프셋은 이미지 축척과 무관하게 실제 거리(m)를 사용합니다. 닫힌 외곽선에서는 마지막 배치점과 첫 배치점 사이의 간격이 설정값보다 짧을 수 있습니다.
- PCG 재생성 시 해당 Generator의 PCG Component가 관리하는 결과만 정리합니다. 내부 구멍의 외곽선은 배치 대상에서 제외합니다.

## 에디터 사용 순서

1. `MapGenerater` Actor를 배치하고 Actor Scale을 `(1,1,1)`로 유지한 상태에서 `Mask Texture`를 지정합니다.
2. `Calibration Pixel A`, `Calibration Pixel B`, `Calibration Distance Meters`를 입력한 뒤 `Calibrate Scale`을 누릅니다. 또는 `World Units Per Pixel`을 직접 입력합니다.
3. `Process Image`를 누릅니다. 기존 외곽선 편집 내용은 새 처리 결과로 교체됩니다. 단, 이미지 읽기에 실패하면 기존 Spline을 유지합니다.
4. 뷰포트에서 생성된 Spline의 제어점을 편집합니다. 편집 내용을 유지하려면 맵을 저장합니다.
5. `Generate Buildings`를 눌러 건물의 바닥 형상을 생성하거나 갱신합니다. 생성된 건물의 위치와 바닥 형상은 Spline을 기준으로 관리하므로, 건물 Actor를 직접 수정하는 방식은 기준 편집 경로가 아닙니다.
6. `Placement Mesh`와 `Placement Actor Class` 중 하나만 지정합니다. `Placement Region`을 선택하고 배치 간격과 오프셋을 설정한 뒤 `Generate Spline Placement`를 누릅니다.
7. 맵 축척이나 미리보기 높이를 바꾸려면 값을 수정하고 `Apply Scale`을 누릅니다. 기존 PCG 배치가 있고 배치 설정이 유효하면 PCG 결과도 재생성합니다.

이미지를 다시 처리하면 가져온 영역과 외곽선 구성이 교체됩니다. 따라서 건물과 폴리곤의 연결값은 재가져오기 전후에 동일한 대상을 보장하는 고정 ID가 아닙니다. 폴리곤 연결 추적 기능이 추가되기 전에 생성한 기존 건물은 명시적으로 삭제한 뒤 재생성해야 합니다.

`Clear Preview`는 편집 가능한 외곽선과 PCG 배치 결과를 제거하며, 생성된 건물은 제거하지 않습니다. `Clear Generated Buildings`는 해당 Generator가 소유하고 추적 중인 건물만 제거합니다.

## 남은 구현 단계

- 도로 중심선과 폭 추출, 불필요한 짧은 가지 제거, 교차로 연결 정보 구성
- 도로 중심선 편집 및 도로 폭 수동 지정
- 도로 스타일 DataAsset, 직선·곡선 Mesh, 진입 각도와 도로 폭에 따른 교차로 선택
- 교차로 접합부에서 도로 구간 자르기 및 연결 상태 검증
- 도로 생성 결과를 게임에서 사용할 메시로 베이크하거나 내보내기. Generator는 에디터 전용이며, Building은 TerGame Runtime 모듈로 이동되어 게임에 포함될 수 있습니다. 기존 맵의 TerEditor.MapBuilding 참조는 CoreRedirect로 보존합니다.

현재 도로 영역의 PCG 배치는 **도로 중심선이 아닌 도로 외곽선**을 따라 배치합니다. 도로 표면을 생성하는 기능은 아닙니다.

## 검증

자동화 테스트 필터는 `Ter.MapImport`입니다.

- 기존 이미지 영역 추출 테스트
- 축척 보정·재적용, Spline 편집 내용 유지, 기존 Actor 재사용, 가져오기 실패 시 기존 결과 유지, 복제, 축척 Undo/Redo
- 격리된 에디터 월드에서 실제 PCG Mesh 배치 간격, 중복 없는 재생성, Actor 생성 및 결과 정리
- 실제 `.umap` 저장·재로드를 통한 Spline 편집 좌표, 처리된 형상 데이터, 생성된 건물의 소유 관계 유지. 테스트 패키지는 `Saved/Automation/MapGeneratorPackages` 아래에만 생성합니다.

화면에서의 시각 검증과 패키징된 결과물 검증은 별도로 수행해야 합니다. 화면 없이 실행하는 자동화 테스트가 통과했다고 해서 이 두 검증까지 완료된 것은 아닙니다.
