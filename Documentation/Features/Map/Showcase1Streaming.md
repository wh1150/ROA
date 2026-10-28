# Showcase1 지역 스트리밍

Ch1의 기존 Levels 구성을 유지하며 기본 Level Streaming Volume으로 Showcase1의 로드와 언로드를 제어합니다.

| 항목 | 설정 |
|---|---|
| Persistent Level | `/Game/Ter/Map/Ch1/Ch1_P` |
| 대상 서브레벨 | `/Game/MapAssets/Subway/Maps/Showcase1` |
| 볼륨 Actor | `LSV_Showcase1_Region` — Ch1_P 소속 |
| 스트리밍 방식 | 기존 `LevelStreamingDynamic` 유지 |
| Initially Loaded / Initially Visible | 모두 OFF |
| Streaming Usage | Loading And Visibility |
| Disabled / Editor Pre Vis Only | 모두 OFF |
| Collision | No Collision — 캐릭터 이동을 막지 않음 |

플레이어 **카메라 시점**이 볼륨 안에 들어오면 Showcase1을 로드하고 표시합니다. 밖으로 나가면 언로드합니다. 에디터의 Levels 눈 아이콘은 게임 중 로드 조건과 별개입니다.

## 범위

Showcase1의 메시 Actor 795개의 바운드를 합치고 XY에 15m, Z에 5m 여유를 두었습니다.

- 중심(cm): `(-6974.343, 4237.830, -924.367)`
- 전체 크기: 약 `841.59 × 464.11 × 96.31m`
- 추가된 볼륨의 Brush는 실제 박스 형상이며 Persistent Level에 저장했습니다.

Showcase1에는 지하철 외부까지 이어지는 충돌 바닥 `CubeHISMA`의 Cube 인스턴스 5개가 포함되어 있습니다. 이 바닥까지 포함해 범위가 넓게 설정되어 있습니다. 로드 범위를 지하철 입구 주변으로 좁히려면, 외부에서도 필요한 공통 바닥을 상시 로드 레벨로 분리한 뒤 볼륨을 조정해야 합니다.

현재 기본 PIE 시점 `(0, 0, 64)`와 확인된 PlayerStart 위치들은 이 볼륨 안에 있습니다. 따라서 현재 위치에서 플레이를 시작하면 Showcase1이 바로 로드되는 것이 정상입니다. 영역 밖에서 시작하는 경우에는 진입 전까지 언로드 상태로 유지됩니다.

볼륨 크기는 Outliner에서 `LSV_Showcase1_Region`을 찾아 변경할 수 있습니다. 해당 레벨을 Blueprint로 별도 로드·언로드하도록 추가할 경우 볼륨 제어와 충돌하지 않도록 관리 주체를 정해야 합니다.

## 변경 범위와 복구

실제 맵 변경은 `Content/Ter/Map/Ch1/Ch1_P.umap`에만 적용했습니다. Showcase1 원본 맵의 파일 해시가 변경되지 않은 것을 확인했습니다. 기존 다른 서브레벨의 변경사항은 저장하거나 수정하지 않았습니다.

백업과 검증 자료는 `Saved/LevelStreaming/Showcase1_20261027_175845/`에 있습니다.

- `Ch1_P.before.umap`: 이번 변경 직전 Ch1_P 파일. 기존 미커밋 변경도 포함합니다.
- `configuration_result.json`: 연결, 위치, 박스 바운드, 저장 확인.
- `runtime_result.json`: 실제 PIE 스트리밍 상태 전이.

## 검증

PIE에서 플레이어의 카메라 시점을 옮기고 다음 상태가 각각 1초 이상 유지되는 것을 확인했습니다. 테스트에서 레벨 로드·표시 플래그를 직접 변경하지 않았습니다.

| 단계 | Loaded | Visible |
|---|---|---|
| 영역 밖 | false | false |
| 진입 | true | true |
| 이탈 | false | false |
| 재진입 | true | true |

검증 중의 시점과 이동 상태를 복원하고 PIE를 종료했습니다. 최종 열린 맵은 Ch1_P이며 미저장 맵 패키지는 없었습니다.

이 검증은 에디터에 에셋이 이미 상주한 PIE 환경의 기능 검증입니다. 첫 디스크 로드 시간, 프레임 지연 개선, 패키징 실행 결과를 측정한 것은 아닙니다. Standalone 및 패키징 실행 검증은 별도로 남아 있습니다.
