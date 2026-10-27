# Matrix_Combined

생성일: 2026-10-27

에셋 경로: `/Game/Ter/Map/Ch1/Matrix_Combined`

파일: `Content/Ter/Map/Ch1/Matrix_Combined.umap`

## 구성

Matrix 원본 Persistent Level과 연결된 하위 레벨 14개를 각각 참조하는 네이티브 Level Instance 15개로 구성한다. 원본 액터를 복사하거나 원본 맵을 병합하지 않는다. 컨테이너의 액터 폴더는 `Matrix`이고 각 인스턴스 라벨은 `LI_원본맵이름`이다.

모든 원본 경로의 공통 폴더는 `/Game/Reconstruction/Maps/Art/BG/Demo_Baked/`이다.

| 참조하는 원본 맵 | 재로드 검증 시 인스턴스 내부 액터 수 |
| --- | ---: |
| Matrix_XI_Demo_P_Baked | 28 |
| Matrix_XI_Architecture_Demo_Baked | 460 |
| Matrix_XI_Foliage_Demo_Baked | 3 |
| Matrix_XI_Blocking_VOL_Demo_Baked | 22 |
| Matrix_XI_ENV_Demo_Baked | 2 |
| Matrix_XI_ENV_VOL_Demo_Baked | 8 |
| Matrix_XI_NAVI_VOL_Demo_Baked | 38 |
| Matrix_XI_Object_Demo_Baked | 481 |
| Matrix_XI_Light_Demo_Baked | 83 |
| Matrix_XI_LD_Demo_Baked | 2 |
| Matrix_XI_LD_Load_Demo_Baked | 2 |
| Matrix_XI_LD_UnLoad_Demo_Baked | 33 |
| Matrix_XI_LD_Visible_Demo_Baked | 2 |
| Matrix_XI_Sequence_Demo_Baked | 2 |
| Matrix_XI_FX_Demo_Baked | 3 |

각 인스턴스의 Runtime Behavior는 `LevelStreaming`이다. 원본 스트리밍 항목의 좌표에 맞춰 모든 인스턴스의 위치는 `(0, 0, 0)`, 회전은 0, 스케일은 `(1, 1, 1)`이다.

## 원본 수정과 사용

원본 `.umap`을 수정하고 저장하면 이후 해당 Level Instance를 로드할 때 원본 콘텐츠를 사용한다. 에디터에서 이미 로드한 인스턴스는 리로드가 필요할 수 있다. 원본 Matrix Persistent Level에 새로운 하위 레벨을 추가하는 경우에는 컨테이너에도 해당 원본을 참조하는 Level Instance를 추가해야 한다.

Ch1의 Levels에 적용할 때는 이 컨테이너 맵을 등록하고 스트리밍을 제어한다. 같은 원본 Matrix 맵이나 개별 하위 레벨을 별도로 중복 등록하면 콘텐츠가 중복될 수 있으므로 함께 확인한다. 이번 작업에서는 Ch1의 기존 Levels 목록과 Streaming Volume 연결은 변경하지 않았다.

Level Instance 컨테이너 자체가 조명 베이킹을 격리하는 것은 아니다. 기존 라이트맵을 다시 베이킹하거나 BuiltData를 변경하지 않았다. 상위 월드의 World Settings, 게임 모드 및 Experience를 원본 Persistent Level에서 자동으로 승계하는 것으로 가정해서는 안 된다.

## 검증

- 새 맵 저장 후, 현재 열린 에디터에서 디스크의 에셋을 로드하여 원본 15개 참조를 확인했다.
- 별도 NullRHI 에디터 프로세스에서 저장된 맵을 다시 열어 15개 인스턴스 전부의 `is_loaded()` 및 `get_loaded_level()`을 확인했다.
- 15개 인스턴스의 원본 경로, 위치, 회전, 스케일을 검증했다.
- 원본 Demo_Baked 폴더의 맵과 BuiltData를 포함한 에셋 파일들의 SHA-256이 작업 전후 동일했다.
- 작업용 에디터 프로세스는 검증 결과를 기록한 뒤 종료했다. 해당 프로세스에서는 NarshaMCP와 UE_MCP_Bridge 플러그인을 비활성화했다.
- 기존 에디터의 열린 월드 `Ch1_P` 및 미저장 맵 `Ch1_Navi_VOL`, `Ch1_PreObjects`를 유지했다.
- `git diff --check`를 통과했다.

검증 중 원본 의존 에셋 로드 경로에서 BlueprintCompilationManager Ensure 두 종류와 누락 에셋/모듈 경고가 기록되었다. 모든 Level Instance 로드는 완료했지만 경고 없는 실행을 확인한 것은 아니다. 해당 현상의 원본 단독 맵 재현 여부는 비교하지 않았다. 조명 외관, PIE, 패키징, 내비게이션, Sequence 및 레벨 간 게임플레이 참조의 동작은 이번 검증 범위에 포함하지 않았다.

## 실행 기록

`Saved/LevelStreaming/MatrixCombined_20261027_191635/`

- `manifest.json`: 원본 레벨 목록, 좌표, 참조 관계, 작업 전 파일 해시와 에디터 상태.
- `creation_result.json`: 저장 결과 및 원본 파일 보존 확인.
- `validation_result.json`: 별도 에디터의 실제 15/15 로드 결과.
- `editor_state_result.json`: 기존 에디터의 원본 참조 및 미저장 맵 상태 확인.
- `create_combined.py`, `validate_combined.py`: 생성 및 검증 스크립트.
- `create.log`, `validate.log`: 엔진 실행 로그.
