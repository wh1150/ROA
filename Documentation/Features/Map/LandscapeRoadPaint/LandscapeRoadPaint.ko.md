# 랜드스케이프 도로 칠하기 (FutureSlums Landscape)

기준일: 2026-11-25. `L_M1_OldCity_P`의 `Landscape`(FutureSlums) 위에 `Road_*` 스플라인 16개(약 3.9km)를 따라 흙길 노면을 칠한 작업과, 도로 폭이 바뀌었을 때 다시 칠하는 방법을 정리한다.

## 결과 요약

- 칠하는 곳: 바탕 편집 레이어 `Layer`. **레이어 가중치만 쓰고 높이는 건드리지 않는다.**
- 도로 홈과 기본 칠은 다른 사람이 만든 PCG(`BP_SlumRoadNetwork` → `TerSlumRoadGround`)가 `SlumRoad_SlumRoadNetwork` 편집 레이어에 만든다.
  - 이 레이어는 PCG를 다시 생성할 때마다 지워지므로 직접 수정하지 않는다.
  - 이 작업은 그 아래 `Layer`에 칠하고, 결과는 PCG 레이어와 합쳐져서 보인다.
- 노면 구성(도로 영역 평균, PCG와 합친 최종값): Soil 0.50 · Asphalt 0.33 · Dirt_Fine_02 0.08 · 물웅덩이 0.09.
  - 노면은 Soil(모래흙) 위주에 Dirt_Fine_02(다져진 흙) 패치가 섞인다.
  - 부서진 아스팔트 조각이 있고, 그 둘레 1~2m에는 완충 띠를 둔다.
  - 바퀴 자국 2줄과 물웅덩이가 있다.
- 물웅덩이는 강도 0.75로 문지른 느낌이다. 중심 약 0.6~0.75, 가장자리는 약 50cm에 걸쳐 옅어진다.
- 경계 계단 현상 확인: 25cm 격자 사이에 35% 넘게 튀는 지점을 센다.
  - 물웅덩이: 0
  - 아스팔트·흙: 0.12%. PCG 레이어 자체가 가진 수준과 같다.

## 관련 에셋

| 에셋 | 내용 |
|---|---|
| `Ter/Map/M1_OldCity/Landscape/M_M1_Landscape_FS`, `MI_M1_Landscape_FS` | FutureSlums `MM_Landscape`/`MI_LandscapeDay` 복제본이다. 원본은 그대로 두었다. Dirt_Fine_02 레이어를 추가했고, 물웅덩이 거칠기를 `PuddleRoughness`(0.05)에 연결했다. |
| `Ter/Map/M1_OldCity/Landscape/LayerInfos_FS/LI_Dirt_Fine_02` | Dirt_Fine_02 레이어. FinalWeightBlending 방식이다. |
| `FutureSlums/LandscapeLayer/*_LayerInfo` | Asphalt, Soil, SoilPuddle, AsphaltPuddle 레이어. PCG와 공용이다. |

Dirt_Fine_02는 MilitaryTrench 레이어 함수(Top)를 쓴다. 이 지형은 격자가 25cm라서 Tiling을 0.5×0.248=0.124로 맞춰 약 2m 반복이 되게 했다.

## 다시 칠하기 (도로 폭 변경 시)

### 준비

1. 에디터에서 `L_M1_OldCity_P`를 열고, UE_MCP_Bridge가 실행 중인지 확인한다(`%USERPROFILE%\.ue-mcp\bridge\<port>.token` 존재).
2. `Landscape`의 머티리얼이 `MI_M1_Landscape_FS`인지, 타깃 레이어에 다음 다섯 개가 있는지 확인한다.
   - Asphalt, Soil, SoilPuddle, AsphaltPuddle, Dirt_Fine_02
   - 없으면 스크립트가 시작할 때 오류로 멈춘다.
3. PCG 도로(`SlumRoad_SlumRoadNetwork`)를 다시 생성해야 한다면 먼저 생성한다. 물웅덩이 비율을 PCG 칠에 맞춰 계산하기 때문이다.
4. Node.js 18 이상이 필요하다.

### 실행

```powershell
cd Documentation/Features/Map/LandscapeRoadPaint/scripts
node --max-old-space-size=8000 run_road_paint.js --road-width 900 --dry-run   # 계산만, 결과 수치 확인
node --max-old-space-size=8000 run_road_paint.js --road-width 900             # 백업 → 쓰기 → 검증 → 저장
```

| 옵션 | 기본값 | 설명 |
|---|---|---|
| `--road-width <cm>` | 450 | 도로 폭. 450일 때가 현재 칠해진 상태다. |
| `--roads <접두어 또는 a,b,c>` | `Road_` | 대상 스플라인 라벨. 예: `--roads Road_North_Connector` |
| `--landscape` / `--edit-layer` / `--pcg-layer` | `Landscape` / `Layer` / `SlumRoad_SlumRoadNetwork` | 대상 지형과 편집 레이어 |
| `--out <dir>` | `Saved/LandscapeRoadPaint/<시각>` | 중간 데이터, 로그, 백업 위치 |
| `--dry-run` | – | 계산과 예상 수치만 출력하고 쓰지 않는다. |
| `--no-save` | – | 쓰기까지만 하고 패키지 저장은 사용자가 한다. |

### 실행 단계

1. `Road_*` 스플라인 액터를 World Partition에서 로드한다.
2. 도로마다 `gen_road.py`를 에디터 Python으로 실행해서 칠할 값을 계산한다. 도로 하나에 약 10~60초 걸린다.
3. 도로 전체를 덮는 범위에서 현재 `Layer` 값과 PCG 레이어 값을 읽는다.
4. 도로별 값을 합친다. 교차로에서는 가장 가까운 도로의 값을 쓴다.
5. 50cm(×폭 비율)로 블러를 건다.
6. 도로 영향 범위 안에서만 기존 `Layer` 값과 섞는다. 도로 밖은 바이트 단위로 그대로 둔다.
7. PCG 레이어가 흙을 더하고 아스팔트를 빼는 것을 감안해서, 물웅덩이 값을 점마다 다시 계산한다. 최종 비율이 목표대로 나오게 하기 위해서다.
8. 랜드스케이프 패키지 파일을 `<out>/backup`에 복사한 뒤 레이어 5개를 쓴다.
9. 다시 읽어서 대조하고, 랜드스케이프 패키지만 저장한다.

### 도로 폭 파라미터

`SCALE = road-width / 450`. 아래 가로 방향 거리는 모두 `SCALE`에 비례한다. 노이즈 크기(무늬 크기)는 폭과 무관하게 같다.

| 항목 | 450 기준 | 900 |
|---|---|---|
| 칠 반폭 `HALF` (좌우가 따로 0.75~1.15배로 흔들림) | 350cm | 700cm |
| 가장자리 감쇠 (w−60 ~ w+170) | 230cm | 460cm |
| 가장자리 들쭉날쭉 | ±80cm | ±160cm |
| 흙 번짐 (w+100 ~ w+250~500) | 최대 약 5m | 약 10m |
| 바퀴 자국 위치 / 폭(σ) | ±0.42w / 70cm | ±0.42w / 140cm |
| 블러 σ | 50cm | 100cm |

- 칠 반폭이 도로 반폭(225cm)보다 넓다. 노면 가장자리를 PCG 홈 바깥까지 자연스럽게 번지게 하려는 것이다. `Road_North_Connector`에서 잰 PCG 홈은 폭 약 5m였다.
- 폭이 커지면 처리 범위가 넓어져서 도로별 계산과 쓰기 시간이 대략 폭에 비례해 늘어난다.
- 바퀴 자국 수(2줄)는 그대로다. 폭이 넓은 도로에서 차선처럼 보이게 하려면 `gen_road.py`의 `rc`·`rut` 부분을 수정한다.

## 조절 지점 (`gen_road.py`)

| 변수 | 의미 |
|---|---|
| `HALF` | 칠 반폭. 도로 폭과 노면 폭의 비율을 바꾸려면 여기를 조절한다. |
| `fine` | Dirt_Fine_02 양 (기본 0.35~0.8 × core) |
| `remnant` / `halo` | 아스팔트 조각 문턱 `ss(0.42, 0.62, n_asph)` / 둘레 완충 띠 `ss(0.34, 0.50, ...)`. 범위를 낮추면 조각이 늘어난다. |
| `pud`, `PUD_K` | 물웅덩이 위치와 강도. `PUD_K` 0.95는 블러 후 중심 약 0.75가 된다. |
| `k_boost`, `0.6 * remnant²` | PCG 레이어가 흙을 더하는 만큼(평균 약 0.5) 상쇄하는 보정값 |

## 주의 사항

- **높이를 쓰지 않는다.** 예전에 바퀴 자국과 물웅덩이를 파던 코드는 제거했다.
- **경계 계단의 원인:** 물웅덩이나 아스팔트 문턱이 좁으면 경계가 25cm 격자를 따라 계단처럼 보인다. 칠한 값을 최대치에서 자르거나 2배로 올리는 방식도 같은 문제를 만든다. 지금은 블러와 PCG 보정으로 해결했다.
- **크래시 이력:** 랜드스케이프 Nanite는 프록시별로 켤 수 없다(`bEnableNanite`는 `LandscapeInherited`). Python으로 프록시 하나에 켜면 에디터 assert 크래시가 난다.
  - 지형 전체에 켜면 파일이 약 45MB에서 219MB로 늘고, 이번 작업에서는 다시 열었을 때 지형이 안 보이는 문제가 있어서 되돌렸다.
- **머티리얼 교체 시:** 머티리얼을 `Landscape` 액터에만 바꾸면 프록시에 전파되지 않을 수 있다. 다른 머티리얼로 한 번 바꿨다가 되돌리면 70개 프록시 모두 따라온다.
- **백업과 복구:** 실행할 때마다 `<out>/backup`에 칠하기 전 랜드스케이프 파일이 남는다. 에디터를 닫고 덮어쓰면 복구된다.
