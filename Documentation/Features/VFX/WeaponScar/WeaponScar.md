# 검흔 시스템 — 데칼 전용

공격별 설정과 공격 외 연출에서의 재사용 API는 [검흔 재사용과 공격별 설정](WeaponScarReuse.ko.md)을 참고한다. 아래 계산 도식에는 이전 프레임 추적 방식의 설명이 남아 있다.

현재 자동 공격 검흔은 캐릭터 몸 중심에서 검 끝의 연장점까지 검사한다. 전용 검흔 Notify State는 몸 기준점에 RayOriginHeightOffset을 더해 시작하며, 입력별 검사선 차이는 위 링크의 최신 가이드를 따른다.

자동 공격 검흔은 초반 방향을 고정하고, 표면상의 접촉 이동 거리를 누적해 직선 길이에 반영한다. 곡선 이동도 길이에 포함하지만 작은 이동과 급격한 역방향 반동은 제외한다. 전용 State와 외부 입력의 곡선 처리는 유지하며 공격 Notify 종료 후에는 더 늘어나지 않는다.

몬스터용 별도 표현의 신규 에셋과 수동 배치 방법은 [몬스터 검흔 머티리얼 테스트](MonsterScarDecal.md)를 참고한다. 아래 내용은 현재 기존 검흔 컴포넌트의 동작이다.

## 구성

`AttackTrace 시작/종료 → 몸 기준점에서 Blade Tip 방향 Ray → 접촉점 수집 → 데칼 배치 → 불꽃 → 수명/Fade → 무기별 풀 재사용`

- `UTerWeaponScarComponent`가 검흔을 관리한다. 기존 AttackTrace의 데미지 판정은 변경하지 않는다.
- Procedural Mesh 생성/갱신, 정점·인덱스·UV·생성 시간 버퍼, 메시 곡선 보간/가장자리 투영, 메시용 머티리얼 참조를 제거했다.
- `bUseDecals`와 `ScarMaterial` 옵션을 제거했다. 항상 `DecalMaterial`을 사용한다.
- `TerGame.Build.cs`의 ProceduralMeshComponent 의존성을 제거했다. 다른 BP/에셋의 사용 여부가 확인되지 않았으므로 `.uproject`의 플러그인 활성화와 기존 메시용 머티리얼 에셋은 유지한다. 검흔 코드에서는 사용하지 않는다.
- 데칼 머티리얼, 노멀/Height 텍스처와 현재 Height 기반 노멀 연결은 변경하지 않는다.

### 검흔을 남기는 대상

| 대상 | 판정 기준 |
| --- | --- |
| 벽·바닥·정적 지형 | WorldStatic Ray에 검출되고 Mobility가 Static인 표면 |
| 몬스터의 Skeletal Mesh | Enemy 타입으로 후보가 검출되고, 메시의 Physics Asset 검사에서 유효한 충돌점과 뼈 이름을 얻은 대상 |

같은 Ray에 벽과 몬스터가 잡히면 가까운 유효 접촉점을 사용한다. 검흔이 화면에 표시되려면 대상 메시와 머티리얼이 데칼을 수신해야 한다. 일반적인 이동 Static Mesh는 현재 지원하지 않는다.


**접촉점을 찾고 → 점들을 한 구간으로 묶고 → 데칼의 모양을 정하고 → 대상 뼈에 부착한다.** 아래 설명과 그림도 이 순서를 따른다.

- **계산 도식**: 현재 코드가 계산하는 과정을 보여준다. 좌표·크기·시간 간격은 설명용 예시다.
- **인게임 사진**: 실제 외형을 확인할 자리다. 각 설명 아래의 *여기에 이미지*를 촬영한 사진으로 교체한다.

도식과 재생성 스크립트는 `images/weapon-scar/`에 있다. 실제 검흔 모양과 피부 밀착 정도는 인게임 사진으로 확인한다.

## 접촉 검사

### 1. 몸 기준점에서 칼끝으로 검사한다

검흔의 기준은 **몸 기준점에서 Blade Tip까지 쏜 Ray가 표면과 만나는 위치**다.

![몸 기준점에서 Tip으로 향하는 Ray와 이전/현재 두 끝점의 보간](images/weapon-scar/01-contact-rays.png)

*그림 1. 주황 점이 접촉점이다. 오른쪽의 회색 Ray는 이전 자세, 파란 Ray는 이번 Tick에서 검사하는 자세다.*

1. **공격 시작**: 플레이어 원점에 높이 오프셋을 더한 위치에서 Tip까지 즉시 한 번 검사한다. Base 소켓은 시작점으로 쓰지 않는다.
2. **공격 진행**: 이전/현재 몸 기준점과 Tip을 함께 보간한다. 기본 4자세 설정은 새 Ray 3회를 검사하며, 이동이 크면 검사 수가 늘어난다.
3. **결과 선택**: 벽과 몬스터 중 가까운 유효 접촉점을 선택한다. 내부 시작이나 유효하지 않은 법선은 제외한다.

무기 위치는 `PostUpdateWork` Tick에서 갱신한다. 보간은 두 프레임의 끝점을 잇는 계산이며, 실제 과거 애니메이션 포즈를 복원하는 것은 아니다.

| 대상 | 검사 방법 | 얻는 정보 |
| --- | --- | --- |
| 벽·정적 지형 | WorldStatic Complex Ray | 표면의 위치와 법선 |
| 몬스터 | Enemy Simple Ray로 후보 검색 → Skeletal Mesh 직접 검사 | Physics Asset 충돌점과 맞은 뼈 이름 |

몬스터 메시 검사는 Simple `LineTraceComponent`를 사용하며, 같은 자세에서 같은 메시를 중복 검사하지 않는다.

### 2. 연결할 점과 분리할 점을 정한다

![최소 길이 보류, 급회전 분리, 접촉 단절 및 정적 표면 중간점 검사](images/weapon-scar/02-contact-segments.png)

*그림 2. 점이 검출되어도 바로 그리지는 않는다. 짧으면 보관하고, 연결 조건을 벗어나면 새 구간을 시작한다.*

| 상황                         | 처리                                  |
| -------------------------- | ----------------------------------- |
| 이전 점과 너무 가까움               | 점을 추가하지 않음. 기본 간격은 2cm              |
| 전체 경로가 너무 짧음               | 시작점부터 보관. 기본 5cm에 도달하면 보관한 점도 함께 반영 |
| 방향·법선이 크게 변하거나 점 사이가 너무 멂  | 별개 검흔으로 분리                          |
| 접촉이 끊기거나 표면·뼈가 바뀜          | 현재 구간 종료                            |
| 정적 표면에서 두 점 사이 중간점에 표면이 없음 | 빈 공간을 잇지 않도록 분리                     |

급회전은 누적 보정한 진행 방향 `LastDirection`과 비교한다. 몬스터의 뼈 부착 구간은 정적 표면의 중간점 검사를 생략한다. 표시 직전에는 양 끝을 평균 표면에 투영한 길이도 최소 길이를 만족해야 한다.

![Pasted image 20261019093648](<images/weapon-scar/Pasted image 20261019093648.png>)

## 데칼 배치와 굽힘

**한 구간을 데칼 하나로 표현하고, 접촉점에 맞춰 방향·길이·굽힘을 조절한다.**

![접촉점의 사인 곡선 근사와 데칼 투영 방향 및 깊이](images/weapon-scar/03-decal-placement.png)

*그림 3. 파란 점은 접촉점, 초록 선은 근사한 검흔이다. 사각형은 투영 범위이며, 그 안에 머티리얼이 가느다란 선을 그린다. 옆면도의 표면 오프셋은 과장해 표시했다.*

### 1. 방향과 모양을 정한다

1. **방향**: 접촉 법선의 평균으로 표면 방향을 정한다. 첫 점과 끝 점을 이 표면에 투영해 검흔의 길이 방향을 얻는다.
2. **굽힘**: 중간점들이 옆으로 얼마나 벗어났는지 측정해 `sin(πu)` 형태의 곡선에 맞춘다. 완만한 한 줄로 근사하므로 임의의 S자 전체를 그대로 재현하지는 않는다.
3. **위치**: 양 끝의 중간점에 굽힘 보정과 표면 오프셋을 더해 중심을 정한다.
4. **크기**: 길이, 굽힘을 담을 폭 범위, 표면 안쪽으로 투영할 깊이를 설정한다.

| 데칼 로컬 축 | 방향과 크기 |
| --- | --- |
| X | 표면 안쪽 / 투영 깊이 |
| Y | 검흔의 옆 방향 / 굽힘을 포함하는 폭 범위 |
| Z | 검흔 진행 방향 / 길이 |

`DecalSize`에는 각 전체 크기의 절반을 넣는다. 접촉점이 바뀐 구간만 Tick에서 한 번 갱신한다.

### 2. 코드에서 굽힘을 계산하는 식

`P0`는 첫 점, `P`는 각 접촉점이다. `N`은 평균 법선, `D`는 길이 방향, `S = N × D`는 옆 방향이다.

```text
u = Clamp(Dot(P - P0, D) / Length, 0, 1)  // 길이 방향의 위치
w = sin(πu)                              // 곡선의 기준 형태
BendDistance = Σ(Dot(P - P0, S) × w) / Σ(w²)
Bend = Clamp(BendDistance / Span, -0.35, 0.35)
```

분모가 너무 작으면 `BendDistance`는 0이다. `Span`은 굽힘을 포함하는 데칼의 전체 폭 범위다.

컴포넌트의 `Width`도 이 범위에 맞게 머티리얼 값으로 환산한다. 따라서 머티리얼 인스턴스의 `Bend`와 `Width`는 실행 중 컴포넌트가 덮어쓴다.

![Pasted image 20261019093733](<images/weapon-scar/Pasted image 20261019093733.png>)

## 몬스터 부착

**맞은 뼈에 대한 상대 위치를 저장해, 뼈가 움직일 때 검흔도 함께 움직이게 한다.**

![맞은 순간 뼈 기준으로 저장한 좌표를 이동한 뼈의 Transform으로 복원](images/weapon-scar/04-monster-attachment.png)

*그림 4. 왼쪽에서 저장한 뼈 기준 좌표를 오른쪽의 현재 뼈 위치로 옮긴다. 뼈가 이동·회전해도 같은 상대 위치를 유지한다.*

### 1. 맞은 순간 저장하고, 이후 뼈를 따라간다

1. **저장**: 접촉점과 법선을 맞은 뼈 기준 좌표로 바꾼다.
2. **부착**: 해당 뼈 이름으로 데칼을 부착한다. 다른 뼈를 맞으면 새 검흔 구간을 시작한다.
3. **추종**: 접촉이 끝나도 수명 동안 뼈의 위치·회전을 따라간다.

```text
맞은 순간: P_local = Inverse(T_hit) × P_world
이동 이후: P_world_new = T_now × P_local
```

`T_hit`는 맞은 순간, `T_now`는 현재 뼈의 Transform이다. 위 식은 위치 변환의 개념 표기다. 코드에서는 역변환과 데칼 부착으로 처리한다. 계산용 Transform의 스케일을 제거하고 데칼의 절대 스케일을 유지해 cm 단위의 폭과 거리를 보존한다.

### 2. 대상에 필요한 설정

| 항목 | 필요한 조건 |
| --- | --- |
| 후보 검색 | Enemy 타입으로 Query 가능한 캡슐/Hurtbox 등 |
| 실제 접촉점 | Skeletal Mesh의 Physics Asset과 초기화된 Physics Body |
| 화면 표시 | 메시의 Receives Decals와 피부 머티리얼의 데칼 수신 설정 |

Character는 주 메시, 그 외 액터는 첫 Skeletal Mesh를 사용한다. 검흔 컴포넌트가 대상 충돌 설정을 강제로 바꾸지는 않는다.

몬스터의 기본 투영 깊이는 **32cm**다. Physics Asset과 피부 사이의 간격을 수용하기 위한 값이며, 다른 부위에도 찍히면 줄인다. 벽의 기본 깊이 **8cm**와 별도로 조절한다.

### 3. 추종 범위와 한계

뼈의 이동·회전은 따라가지만 피부 스키닝 변형까지 정확히 따라가지는 않는다. 관절에서 어긋나거나 인접 표면에 함께 투영될 수 있다. 일반적인 이동 Static Mesh의 추종은 지원하지 않는다.

몬스터 검흔도 무기별 풀과 수명으로 관리한다. 수명 동안 여러 검흔이 겹칠 수 있지만 영구 누적하지는 않는다.

![Pasted image 20261019093849](<images/weapon-scar/Pasted image 20261019093849.png>)
## 풀과 소멸

- BeginPlay에서 무기별 `MaxScars`개 데칼과 MID를 준비하고 재사용한다. 별도 WorldSubsystem은 없다.
- 비활성 항목을 우선 사용하고 풀이 가득 차면 마지막 점 생성 시간이 가장 오래된 항목부터 재사용한다.
- 한 구간의 점 한도에 도달하면 마지막 점을 다음 데칼의 시작점으로 넘긴다.
- 경과 시간은 구간 첫 점 기준, 전체 Fade는 마지막 점의 수명 끝에서 `FadeDuration` 동안 감소한다. 기본 A/B/C는 시작·종료 시각을 받아 셰이더에서 계산하며, 시간 파라미터가 없는 사용자 머티리얼은 기존 CPU `Age`/`ScarFade`를 사용한다. 정점마다 따로 사라지는 방식이 아니라 데칼 전체가 사라진다.
- 수명 종료/대상 제거 시 숨기고 부모에서 분리한다. 무기 제거 시 데칼과 불꽃 컴포넌트를 정리한다.
- 불꽃은 무기별 Niagara 컴포넌트 하나를 재사용한다. 접촉 중 위치와 방향을 갱신하고 접촉 종료 시 비활성화한다. 월드 공간 입자의 루프 시스템을 사용한다.

## BP 설정

기존 검흔 컴포넌트와 AttackTrace 연결을 그대로 사용한다. Use Decals 체크는 더 이상 필요하지 않다. `DecalMaterial`에 기존 A/B/C 인스턴스를 지정하면 된다. 제거된 Use Decals/Scar Material 속성을 BP 그래프에서 직접 읽고 있었다면 해당 노드를 정리해야 한다.

| 속성 | 기본값 | 의미 |
| --- | --- | --- |
| DecalMaterial | MI_WeaponScarDecal_A | 데칼 머티리얼 |
| Width | 4cm | 검흔 폭 |
| DecalProjectionDepth | 8cm | 벽 투영 전체 깊이 |
| MonsterDecalProjectionDepth | 32cm | 몬스터 투영 전체 깊이 |
| Lifetime | 3초 | 마지막 접촉점 이후 반환까지의 시간 |
| FadeDuration | 1초 | 수명 마지막 구간의 전체 Fade |
| SampleDistance | 2cm | 접촉점 추가 최소 간격 |
| MinScarLength | 5cm | 표시할 최소 길이 |
| MaxTurnAngle | 70도 | 방향 변화에 따른 구간 분리 기준 |
| MaxConnectionDistance | 30cm | 연속점 최대 연결 거리 |
| SurfaceOffset | 0.15cm | 표면 바깥쪽 위치 보정 |
| RayOriginHeightOffset | +30cm | 플레이어 원점에서 월드 위쪽 오프셋 |
| BladeSamplesPerUpdate | 4 | 전용 State/외부 입력의 이전·현재 포함 최소 자세 수; 공격의 고밀도 포즈는 이동량으로 보간 |
| MaxBladeSampleTravel | 10cm | 보간 구간의 목표 끝점 이동 간격 |
| MaxBladeSubsteps | 16 | 보간 구간 수 상한; 최소 자세 수 설정 우선 |
| MaxScars | 8 | 무기별 데칼 풀 개수, 1~32 |
| MaxPointsPerScar | 96 | 기존 BP 동작 보존용 예산. 실제 접촉점 한도는 max(2, (값-1)/3+1)로 기본 32개 |

## 머티리얼과 텍스처

에셋 경로: `/Game/Ter/Player/Combat/WeaponScar/`

- 데칼: `M_WeaponScarDecal`, `MI_WeaponScarDecal_A/B/C`
- 불꽃: `NS_WeaponScarSparks`
- 노멀: `T_WeaponScarDetail_N` — 512×256 RGB, Normalmap 압축, sRGB 끔, Clamp. 원본 에셋을 보존하며 현재 추가 디테일 출력 경로에서는 사용하지 않는다.
- Height: `T_WeaponScarDetail_H` — 512×256, 소스는 16-bit grayscale PNG. Grayscale 압축, sRGB 끔, Clamp. R 채널을 사용한다. 0.5가 기준면이고 낮은 값이 홈, 높은 값이 돌출이다. 런타임 정밀도는 플랫폼/압축 설정에 따라 달라질 수 있다.
- 원본 PNG: `SourceArt/WeaponScar/T_WeaponScarDetail_N.png`, `SourceArt/WeaponScar/T_WeaponScarDetail_H.png`.

현재 추가 디테일 경로는 `DetailHeightTexture → NormalFromHeightmap → DetailNormalStrength 혼합/Normalize → BlendAngleCorrectedNormals → Normal`이다. 큰 홈의 기존 노멀과 합성하며 곡선/폭에 맞춘 UV를 사용한다. 실제 메시 변위나 구멍 생성은 하지 않는다.

- `DetailHeightTexture`: Height 텍스처 교체.
- `HeightNormalStrength`: 기본 8. 0은 Height 요철 끔, 4는 약하게, 16은 강하게 확인할 초기 값. UI 슬라이더 0~32.
- `DetailNormalStrength`: 추가 디테일 혼합량 0~1, 기본 0.5. 사용자 인스턴스 오버라이드는 유지한다.
- `NormalStrength`: 기존 큰 홈의 노멀 강도.
- 이전 `DetailNormalTexture` 노드와 노멀 텍스처 에셋은 보존한다. 현재 Normal 출력에는 연결되지 않는다.

Height에서 노멀을 만들 때 엔진 함수의 텍스처 샘플 비용이 발생한다. 데칼 제거/정리 작업에서는 이 머티리얼 경로를 변경하지 않았다. 발광이 강할 때보다 냉각된 검흔을 비스듬한 조명에서 보면 요철을 확인하기 쉽다.
