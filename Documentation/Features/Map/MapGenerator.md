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

지도 방향은 `+Y`가 화면 위쪽인 탑뷰를 기준으로 원본 이미지와 일치합니다. 이미지 오른쪽은 Generator 로컬 `-X`, 이미지 위쪽은 로컬 `+Y`이며 Actor 회전은 그 이후 적용됩니다. 건물과 미리보기 Spline은 같은 변환을 사용하고, Spline 편집을 이미지 좌표로 되돌릴 때도 역변환을 적용합니다. 이전 버전의 좌우 반전된 결과는 맵을 백업한 뒤 `Process Image → Generate Buildings`로 재생성해야 합니다.

1. `MapGenerater` Actor를 배치하고 Actor Scale을 `(1,1,1)`로 유지한 상태에서 `Mask Texture`를 지정합니다.
2. `Calibration Pixel A`, `Calibration Pixel B`, `Calibration Distance Meters`를 입력한 뒤 `Calibrate Scale`을 누릅니다. 또는 `World Units Per Pixel`을 직접 입력합니다.
3. `Process Image`를 누릅니다. 기존 외곽선 편집 내용은 새 처리 결과로 교체됩니다. 단, 이미지 읽기에 실패하면 기존 Spline을 유지합니다.
4. 뷰포트에서 생성된 Spline의 제어점을 편집합니다. 편집 내용을 유지하려면 맵을 저장합니다.
5. `Generate Buildings`를 눌러 건물의 바닥 형상을 생성하거나 갱신합니다. 생성된 건물의 위치와 바닥 형상은 Spline을 기준으로 관리하므로, 건물 Actor를 직접 수정하는 방식은 기준 편집 경로가 아닙니다.
6. `Placement Mesh`와 `Placement Actor Class` 중 하나만 지정합니다. `Placement Region`을 선택하고 배치 간격과 오프셋을 설정한 뒤 `Generate Spline Placement`를 누릅니다.
7. 맵 축척이나 미리보기 높이를 바꾸려면 값을 수정하고 `Apply Scale`을 누릅니다. 기존 PCG 배치가 있고 배치 설정이 유효하면 PCG 결과도 재생성합니다.

이미지를 다시 처리하면 가져온 영역과 외곽선 구성이 교체됩니다. 따라서 건물과 폴리곤의 연결값은 재가져오기 전후에 동일한 대상을 보장하는 고정 ID가 아닙니다. 폴리곤 연결 추적 기능이 추가되기 전에 생성한 기존 건물은 명시적으로 삭제한 뒤 재생성해야 합니다.

`Clear Preview`는 편집 가능한 외곽선과 PCG 배치 결과를 제거하며, 생성된 건물은 제거하지 않습니다. `Clear Generated Buildings`는 해당 Generator가 소유하고 추적 중인 건물만 제거합니다.

## Slum 건물·디테일·도로 PCG

`Map Generation → Settlement PCG → Generate Settlement PCG`를 사용합니다. 이미지 처리와 축척 적용 후 이 버튼 하나로 세 종류를 생성합니다. `Generate Buildings`로 만든 임시 건물은 해당 Generator가 추적 중인 것만 교체하며, 원본 외곽선 Spline은 유지합니다.

- 기본 건물: `/Game/MapAssets/TheIronCapital/Models/SM_slum_1~6`. 영역마다 하나를 시드 기반으로 선택합니다. 메시의 비율과 바닥 피벗을 보정하고, 영역 안에 들어가는 직사각형을 탐색해 균일 축척을 적용합니다. 과도하게 큰 건물을 만들지 않도록 최대 축척은 2배입니다. 다각형 내부 표본으로 맞추는 근사 방식이므로 좁고 복잡한 오목 경계는 검토가 필요합니다.
- 기본 디테일: 같은 폴더의 `SM_slum_detail_1~3`, `SM_slum_details_4~7`. `Details Per Building`은 목표 개수이며 기본값은 2입니다. 건물 외곽에 랜덤 배치하되 다른 건물의 바운드, 디테일 바운드, 도로 픽셀과 겹치는 후보를 제외합니다. 공간이 부족하면 개수를 줄입니다. 디테일의 원래 크기는 유지합니다.
- 도로: RGB 마스크의 G 영역을 세선화해 중심선을 추출하고 거리장으로 폭을 추정합니다. `Minimum Road Length Meters`보다 짧은 구간을 제외합니다. PCG의 `Spawn Map Road Splines` 노드가 런타임 `MapRoadSpline` Actor를 만듭니다. `Road Meshes` 배열은 **직선 `SM_road_1`, 곡선 `SM_road_2`, 분기 `SM_road_3` 순서**입니다. 전체 Spline 길이를 기준으로 타일 간격을 나누고, 진행 방향 변화가 15도 이상인 구간에 곡선을, 세 경로 이상이 모이는 끝점 군집에 분기를 배치합니다. 짧은 제어점 구간마다 곡선·분기 타일을 압축하지 않습니다. 메시의 X축을 진행 방향으로 사용하고 피벗과 폭을 보정하며 Actor별·메시별로 인스턴스를 묶습니다. 정점 변형은 사용하지 않습니다. `Road Surface Height`는 기본 10cm입니다.
- 건물·디테일 그래프는 네이티브 `Create Points → Static Mesh Spawner` 분기를 사용합니다. 인스턴스는 에디터 전용 Generator가 아닌 런타임 컨테이너에 저장합니다. 도로 Actor는 `UPCGManagedActors`로 관리합니다.

`Settlement Seed`를 유지하면 같은 입력의 배치가 재현됩니다. `Generate Settlement PCG`를 다시 누르면 이전 결과를 정리한 후 재생성합니다. `Clear Settlement PCG`는 해당 Generator의 결과만 삭제합니다. 다른 Actor와 원본 메시·재질 에셋은 수정하지 않습니다. `Generate Buildings`를 다시 누르면 Settlement를 지우고 임시 건물 모드로 돌아갑니다. `Apply Scale`은 Settlement가 있는 경우 재생성합니다.

생성된 `MapRoad_PCG_*` Actor에서 Spline 제어점을 수정하고 `Rebuild Road`로 메시를 다시 만들 수 있습니다. `Widths`는 제어점별 도로 전체 폭(cm)입니다. Generator 전체 재생성은 원본 마스크에서 도로를 다시 추출하므로 이 수동 도로 편집을 교체합니다. 건물 외곽선 편집은 반영되지만, 도로 외곽선 미리보기의 수동 편집은 중심선 추출에 사용되지 않습니다.

Generator를 이동·회전하거나 건물 외곽선을 수정한 뒤에도 `Generate Settlement PCG`를 눌러 배치 좌표를 다시 계산합니다. PCG Component의 일반 Generate 버튼은 마지막으로 계산된 좌표와 도로 경로를 실행합니다.

현재는 평면 지도 기준이며 지형 투영, 교차로 전용 접합 메시, 도로 메시의 타일 경계 봉합은 구현하지 않았습니다. 넓은 도로·급한 꺾임·교차로는 겹침과 틈을 시각적으로 확인해야 합니다. 메시의 기존 충돌 데이터를 사용하며 없는 충돌 데이터를 자동 생성하지는 않습니다. 패키징 검증은 별도입니다.

## 남은 구현 단계

- 교차로 연결 정보 구성 및 접합부 보정
- 도로 스타일 DataAsset, 직선·곡선 Mesh, 진입 각도와 도로 폭에 따른 교차로 선택
- 교차로 접합부에서 도로 구간 자르기 및 연결 상태 검증
- 도로 생성 결과를 게임에서 사용할 메시로 베이크하거나 내보내기. Generator는 에디터 전용이며, Building은 TerGame Runtime 모듈로 이동되어 게임에 포함될 수 있습니다. 기존 맵의 TerEditor.MapBuilding 참조는 CoreRedirect로 보존합니다.

기존 `Generate Spline Placement`의 도로 모드는 계속 **도로 외곽선**을 따라 배치합니다. 위의 `Generate Settlement PCG`가 중심선 기반 도로 표면 생성 기능입니다.

## 검증

자동화 테스트 필터는 `Ter.MapImport`입니다.

- 기존 이미지 영역 추출 테스트
- 축척 보정·재적용, Spline 편집 내용 유지, 기존 Actor 재사용, 가져오기 실패 시 기존 결과 유지, 복제, 축척 Undo/Redo
- 격리된 에디터 월드에서 실제 PCG Mesh 배치 간격, 중복 없는 재생성, Actor 생성 및 결과 정리
- 실제 `.umap` 저장·재로드를 통한 Spline 편집 좌표, 처리된 형상 데이터, 생성된 건물의 소유 관계 유지. 테스트 패키지는 `Saved/Automation/MapGeneratorPackages` 아래에만 생성합니다.

화면에서의 시각 검증과 패키징된 결과물 검증은 별도로 수행해야 합니다. 화면 없이 실행하는 자동화 테스트가 통과했다고 해서 이 두 검증까지 완료된 것은 아닙니다.
