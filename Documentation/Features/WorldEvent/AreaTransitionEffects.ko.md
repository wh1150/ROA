# 공간 전환 연출 설정

에셋 위치: `/Game/Ter/VFX/Transition/AreaTransition/`. 공간 로드·이동·실패 처리는 [R5 저작 안내](R5_SpatialTransition.ko.md)를 따른다.

## 패턴과 책임

| 패턴 BP | 표현 | 주요 설정 |
|---|---|---|
| `BP_TerAreaTransitionPresenter` | HoloCage, 홀로 방과 3D 격자 | WorldWave MI의 `Grid3DBrightness`, `bMapFloorTiles` |
| `BP_TerAreaTransition_PhysicalTiles` | 흰 물리 타일 방과 바깥 바닥 | `bMapFloorTiles`, Physical WorldWave MI |
| `BP_TerAreaTransition_OpenSpace` | 벽 없는 바닥·공중 블록·수평선 | `bUseCeilingBlocks`, Open 계열 MI |

`ATerAreaTransitionEffectPresenter`가 단계 상태·타이머·Request/Phase ID·완료 보고를 소유한다. BP는 머티리얼·메시·MPC와 수치, `On*` 훅을 지정한다. `StartCover`·`StartReveal`·`Abort`는 BP에서 오버라이드하지 않는다.

`BP_TerAreaTransitionTestDriver`의 Claude 제작 기록상 선택 키는 `1` HoloCage, `2` PhysicalTiles, `3` OpenSpace다. `T` 실행, `Y` 중단, `P` 기존 패턴 순환이며 실제 입력은 배치된 Driver로 확인한다.

## 진행 순서와 조정

오브젝트 디더 소멸 → 플레이어에서 맵 타일 확산·안개 증가와 바닥 타일 뒤를 따르는 바닥 지형 디더 → 벽/천장 격리 → 맵 공백·3D 격자 → 벽 개방·플레이어 복원 → 맵 공개·안개 해제 → 종료 파동 → 보류된 스폰의 디더 등장 순서다. 방 패턴의 전체 시간은 자동 계산되며 `CoverDuration`·`RevealDuration`은 방 없는 패턴에서만 쓴다.

걷는 중 walkable `CurrentFloor`의 충돌 높이가 발 높이(캡슐 중심 − 반 높이)와 5cm 이내일 때만 그 높이와 충돌 액터를 쓴다. 순간 이동 직후처럼 정보가 오래됐거나 공중에서 시작하면 캡슐 채널·응답을 사용하는 아래 방향 trace로 다시 찾는다. 겹침 전용 볼륨은 무시하고 실제로 Block하는 면을 사용한다. 지면을 못 찾으면 발 높이를 쓰며 `FloorLift`를 더한다.

| 설정 | 역할 |
|---|---|
| `MapRadius` | 맵 확산 반경(cm) |
| `MapWaveSpeed` / `FloorWaveSpeed` | 초당 셀 수. 물리 바닥과 PP 경계를 맞추려면 같은 값 사용 |
| `ObjectWaveSpeed` | 오브젝트 소멸 전선 속도. 기본값은 타일보다 빠름 |
| `ObjectDissolveBand` | 오브젝트 디더 전선 폭(cm) |
| `WallDelay` / `CeilDelay` | 맵 전선 도착 이후 벽/천장 등장까지의 간격 |
| `RevealWallDelay` / `RevealFloorDelay` | 공개 때 벽/바닥 진행 간격 |
| `MapVoidFadeTime` / `MapTileInTime` | 격리 공백으로 전환/공개 타일 복귀 시간 |
| `bMapFloorTiles` | 바닥을 실제 방 ISM 타일로 확장. 반경 셀 수는 2~32로 제한 |
| `TerrainDissolveRadius` | 큰 정적 지형의 디더 반경(cm, 가장 가까운 가장자리). 0이면 안개가 켜진 MI의 `VoidFogEnd` 사용 |
| `bEndPulse`, `EndPulseSpeed`, `EndPulseRadius`, `EndPulseDelay` | 공개 뒤 종료 파동 사용·속도(칸/초)·반경(cm)·시작 지연(초). 음수 지연은 공개 시작 이후로 제한 |

## 오브젝트와 바닥 지형

Dialogue `TransitionArea`의 이동은 완성된 기존 방을 먼저 도착지에 평행 이동한다. `ApplySpatialOffset`이 MPC 원점을 즉시 갱신하고 `HideRoomActors`로 목적지를 격리한 뒤 Receiver가 같은 호출 안에서 플레이어를 이동한다. 방 스크롤·타일 진행 상태를 유지하고 두 번째 방이나 새 디졸브 파동은 만들지 않는다. 출발지·도착지의 숨김/스텐실 기록은 기존 공개·중단 정리까지 함께 보관한다. 도착 후 `RevealDelay` 대기와 공개 순서는 그대로다.

방은 월드 회전 `(0,0,0)` 고정이다. `TransitionArea`는 목표 yaw를 무시하고 플레이어·카메라·속도의 현재 월드 방향을 보존한다. 위치와 카메라 보간 기준만 평행 이동한다. 따라서 방 yaw용 MPC나 머티리얼 수정 없이 기존 월드 축 격자를 유지한다.

주변 숨김과 일반 디졸브 후보는 등록되고 게임에서 보이는 PrimitiveComponent의 렌더 바운드로 수집한다. 충돌이 없는 메시도 포함하며, 충돌 shape·editor helper·BSP 모델은 제외한다. 숨김은 기존 범위 상자와 안개 활성 시 `VoidFogEnd` 수평 원기둥의 합집합이며 안개 반경은 `MapRadius`로 자르지 않는다. 출발 디졸브의 방 겹침·MapRadius·크기/태그 분류는 유지한다. 안개 확장 영역 중 MapRadius 밖 이동 물체는 디졸브 파면이 닿지 않으므로 공개 시작에 복원하는 영역 숨김으로 처리한다.

월드 Actor 열거는 Cover 시작과 공간 이동 때만 수행한다. 전환 수명의 weak 후보 캐시를 0.5초마다 재검사하고, 새 레벨은 `LevelAddedToWorld`에서 해당 레벨만, 스폰은 `OnActorSpawned`에서 해당 Actor만 즉시 처리한다. 격리 중이면 콜백 안에서 바로 숨긴다. 기존 Actor의 visibility 변경·Component 추가는 최대 0.5초 뒤 재검사된다. 공개 시작/중단/EndPlay에서 delegate와 캐시를 해제한다. Insights의 `TerTransition_CollectRenderCandidates`, `TerTransition_RefreshRenderCache`, `TerTransition_ApplySpatialTransition`으로 후보 판정·월드 캐시 갱신·이동 호출 비용을 구분한다.

`TerTransitionKeep` Actor 태그, Volume/PostProcessVolume, DirectionalLight·SkyLight·대기·높이 안개·LocalFogVolume·구름·PP Component를 가진 Actor는 숨김/디더/스텐실 대상에서 제외한다. 환경 Component가 있는 가구도 Actor 전체를 남긴다. Point·Spot·Rect 라이트 부착 소품은 일반 렌더 바운드 규칙으로 수집하고, 실제 액터 숨김 때 동적 라이트도 렌더에서 빠지며 공개·중단 때 복원된다. 디더 진행 중에는 라이트 밝기를 별도로 페이드하지 않는다. 보이는 프리미티브가 없는 라이트 전용 액터는 일반 후보가 아니다. 일반 메시로만 만든 하늘 BP 등은 저작자가 태그를 붙여야 한다. 이 제외는 DimLights의 기존 하늘·태양 밝기 조절을 막지 않는다. `HideObjectTypes`는 기존 지면/Landscape 검색용으로 보존하며 BP 기본값은 덮어쓰지 않는다.

### 방 조명과 데칼 (D102·D104)

`Room` 타일 ISM·`CeilingBlocks` ISM·`UnderPlane`과 방의 `KeyLight`·`FillLightA/B`는 Channel 1만 사용한다(Channel 0·2 끔). 생성자와 `BeginPlay`의 `ConfigureRoomIsolation`이 연출 소유 컴포넌트에 적용하므로 기존 BP 컴포넌트 설정도 실행 때 정정한다. 맵 액터와 플레이어의 채널은 바꾸지 않으며 복원 검색도 하지 않는다. Channel 0 맵 라이트와 태양의 직접광은 방에 닿지 않고, 기존 `DimLights → UpdateLights → RestoreLights`의 하늘·태양 감광/복원은 유지한다. SkyLight·구운 간접광·Volumetric Lightmap은 조명 채널로 차단하지 못한다. 구운 그림자도 남을 수 있다.

방 프리미티브 세 개는 `SetReceivesDecals(false)`로 맵 데칼을 받지 않는다. 데칼 액터 검색·숨김·복원은 추가하지 않는다. 맵과 플레이어의 데칼 수신 설정은 유지한다. 플레이어 메시의 엔진 기본값은 수신 켬이며, Player 소스에는 이를 바꾸는 설정이 발견되지 않았다. 실제 BP/배치 인스턴스 값은 에디터에서 확인해야 한다. 플레이어 등 다른 수신 표면에 투영되는 데칼까지 차단하는 정책은 아니다.

읽기 전용 오프라인 메타데이터에서 `M_TerHoloPlayer_Dither`(Masked)·`M_TerHoloPlayer_Fresnel`(Translucent)·`M_TerTransitionBlock`·`M_TerRoomVoid`는 Unlit이다. 홀로 플레이어의 채널은 유지한다. `M_TerTransitionTile`은 BaseColor·Metallic·Specular·Roughness·Normal 출력을 가지지만 셰이딩 모델 값이 메타데이터에 없으므로 Default Lit으로 추정하며 라이브 확인은 남는다. 소스·Config에는 다른 조명 채널 사용 설정이 발견되지 않았다. 에디터 미실행으로 전체 맵/에셋의 Channel 1 사용 목록과 실제 MI override는 미확인이다. 기존 맵 라이트가 Channel 1을 함께 쓰면 격리가 깨지므로 PIE 전에 중복 사용을 확인한다.

알려진 범위: BSP와 단독 decal은 이번 Primitive 후보 경로에 포함하지 않는다. Particle/Niagara 등은 유효한 가시 Primitive bounds가 있을 때 Actor 단위 숨김에 포함되지만, 디더는 MeshComponent 재질에만 적용된다. ISM/HISM은 집계 bounds와 Actor 전체 단위이므로 개별 인스턴스만 숨기지 않는다. 무의미하게 큰 bounds는 과다 포함될 수 있다. 실제 PIE에서의 효과는 별도 확인이 필요하다.

일반 오브젝트는 `UTerTransitionDitherComponent`가 대상과 부착 액터의 메시 슬롯을 임시 MID로 교체한다. 종료/취소 때 자신이 적용한 MID가 남은 슬롯을 원래 재질로 복원한다. 사라지는 디더 동안 Static·Stationary 메시의 `CastShadow`를 끄고 종료·강제 완료·취소·컴포넌트 파괴 때 원래 값으로 복원한다. Movable 메시와 등장 디더는 그림자를 바꾸지 않는다. 정적 소품·벽 그림자는 디더 시작에 한 번에 사라지며 라이트맵에 구워진 그림자는 지우지 못한다. 플레이어·플레이어 부착 액터·연출 자신은 수집에서 제외한다. 바닥 액터·movement base·Landscape도 일반 오브젝트 파면에서는 제외하며, 맵 바닥 타일이 켜져 있을 때만 아래의 별도 처리를 받는다.

목적지에서 숨긴 Static 소품·벽도 기존 크기·높이·태그 규칙으로 오브젝트에 해당하면 공개 파면을 따라 디더로 등장한다. 액터 pivot 대신 바운드의 가까운 가장자리로 파면 도달 범위를 판정한다. 공개 시작의 즉시 복원에서 제외하고, 자신과 부착 액터에 디더 재질을 먼저 적용한 뒤 숨김을 해제한다. 실제 지면과 terrain 분류는 기존 타일 공개를 유지한다. 화이트아웃·방 개방·`RevealDelay`의 타이밍은 바꾸지 않는다. `ObjectDissolveMaterial`이 없으면 등장 디더는 적용되지 않는다.

일반 수집에서 방 범위(±(`RoomHalf + 3.5`)칸)에 겹친 액터는 크기와 무관하게 디더 후보가 된다. 그 외 맵 반경 원 안에서는 Pawn을 먼저 디더 대상으로 고른다. 나머지는 `TerTransitionTerrain` 태그가 있으면 지형으로 남기고, 그다음 움직이는 액터·`TerTransitionObject` 태그 액터를 디더 대상으로 고른다. 정적 액터는 가장 긴 변이 `DissolveMaxObjectSize` 이하면 디더하고, 큰 지형도 가장 가까운 가장자리가 `TerrainDissolveRadius` 안에 있고 윗면이 방 바닥보다 150cm 넘게 높으면 디더한다. 나머지는 PP 타일로 처리한다. 일반 디더 후보에는 맵 웨이브 제외 스텐실을 붙인다.

`GetMapFloorCells() > 0`인 패턴(현재 HoloCage·PhysicalTiles·OpenSpace)은 다음 바닥 규칙을 쓴다.

- 시작 때 찾은 바닥 액터와 movement base에는 덮기 시작에 즉시 디더를 붙인다. 원점은 `RoomRoot`, 속도 `v = max(FloorWaveSpeed, 0.1) × CellSize`다. 파면 시작 시각은 덮기 시작 + `max(TileFlipTime, 0.01) + (max(ObjectDissolveBand, 1) + CellSize × √2 / 2) / v`다. 디더 띠 전체와 칸 중심에서 픽셀까지 최대 반 칸 대각선을 여유로 두어 타일이 다 깔린 뒤 지운다. 바닥 타일은 칸 중심의 원형 거리로 퍼지며 덮기 바닥에는 벽·천장 지연이 없다. 기존 `GroundDissolveTime` 설정은 제거했다.
- 마감 시점은 덮기 시작 + `EffectiveCoverDuration − MapVoidFadeTime`이다. 넓은 지형의 남은 디더는 이때 강제 완료하고 액터 전체를 숨긴다. Landscape와 디더 재질이 없는 바닥도 마감에 정적으로 숨긴다.
- 디더는 기존 셰이더의 높이 가중 3D 거리 `√(d² + (0.6h)²)`를 유지한다. 솟거나 낮은 부분은 수평 바닥보다 늦게 지워지고, `MapRadius` 밖도 파면을 따라 지워질 수 있다. 기본 속도 2000cm/s에서 d=0, h=50/100cm의 추가 지연은 각각 0.015/0.030초, d=200cm에서는 약 0.0011/0.0044초다(강제 숨김 전 기준).
- 바닥에는 제외 스텐실을 쓰지 않는다. 덮기 동안 PP 타일 모양을 유지하고, 디더로 버린 픽셀 뒤로 실제 방 바닥 타일이 보인다.
- 끝난 바닥은 `HiddenActors`에서 `bDissolve=false`로 기록한다. 격리 진입·0.5초 재탐색도 바닥·movement base·Landscape를 정적으로 숨긴다. 공간 이동 뒤 도착지에서도 같은 규칙이다.
- 공개 시작에 바닥 타이머와 진행 중인 바닥 디더를 취소하고 원래 재질을 복구한다. 이미 숨겼다면 `RestoreHiddenStatic`으로 바로 보인다. 바닥은 등장 디더를 쓰지 않고 PP 맵 파동으로 공개한다. 조기 공개도 같은 경로다.
- 중단·리셋·EndPlay는 `CleanupAll`에서 타이머 취소 → 디더 취소·원래 재질 복구 → 숨김 복원을 수행한다. 숨길 때는 `SetActorHiddenInGame`만 사용해 충돌을 유지한다. 숨긴 적의 AI도 계속 동작한다.

맵 바닥 타일이 없는 패턴은 기존 바닥·Landscape 제외 동작을 유지한다. 확장 바닥은 평면이며 지형 전체의 모양을 따라가지는 않는다. `MI_TerTransitionTile`의 `FloorFogStart`·`FloorFogDistance`·`FloorFogColor`로 먼 바닥을 공백에 섞고 `FloorGlow`·`FloorGlowStart`로 먼 타일 밝기를 조정한다.

## 거리 안개와 종료 파동

WorldWave MI의 `VoidFogStrength`가 0이면 안개를 끈다. `VoidFogStart`·`VoidFogEnd`는 플레이어 기준 수평 거리(cm), `VoidFogInTime`은 덮기 때 안개가 차오르는 시간이다. 공개 때는 맵 파동을 따라 걷힌다. `VoidFogMatchVoid=1`은 방향별 공백·하늘색을 따르고, 0은 `VoidFogColor`를 쓴다. OpenSpace는 `VoidFogEnd`를 블록 반복 경계(기록상 2200cm) 안으로 두고 PIE에서 경계를 확인한다.

종료 파동은 맵 공개 전선 도착 후 `EndPulseDelay`를 더한 시점에 한 번 실행한다. 모양은 MI의 `EndPulseStrength`·`EndPulseColor`·`EndPulseWidth`·`EndPulseEdge`, 시간·속도·반경은 BP에서 조정한다. 완료 보고는 파동과 플레이어 복원이 끝날 때까지 기다린다. C++이 쓰는 MI 값(`EndPulseStart`·`EndPulseSpeed`·`EndPulseRadius` 등)은 BP 값으로 조절한다.

## 3D 격자와 OpenSpace

3D 격자는 WorldWave PP 안의 해석적 선이다. `Grid3DBrightness=0`이면 격자 계산을 건너뛴다. 색·두께·간격·범위는 `Grid3DColor`·`Grid3DWidth`·`Grid3DSpacing`·`Grid3DSpacingZ`·`Grid3DRange`, 밀도는 `Grid3DCount`·`Grid3DLevels`로 조정한다. `Grid3DFadeIn`·`Grid3DFadeOut`은 덮기 끝/공개 시작의 페이드 시간이다. `Grid3DAlphaVar`·`Grid3DWidthVar`와 `Grid3DVarScale`·`Grid3DVarSpeed`는 선의 불규칙한 농도·굵기·흐름, `Grid3DSparkle*`는 반짝임이다. 큰 `Grid3DRipple`에서는 한 선이 갈라져 보일 수 있어 PIE로 조정한다.

OpenSpace는 벽·천장을 끄고 `CeilingBlocks` ISM을 쓴다. 개수·간격·높이·크기는 `CeilingBlockGridN`·`CeilingBlockCell`·`CeilingBlockHeight`·`CeilingBlockSizeRange`·`CeilingBlockThicknessRange`, 배치는 `CeilingBlockSeed`로 조정한다. `MI_TerTransitionBlock`의 `WaveAmp`·`WaveSpeed` 등은 부유 움직임, Open WorldWave MI의 `VoidGradient`·`SkyHorizonColor`·`SkyZenithColor` 등은 공백 배경을 정한다.

## 플레이어 복원

홀로 교체는 덮기 시작 후 `PlayerSwapDelay`에 실행한다. 공개 시작에 홀로 MID의 `SolidStart`를 기록하고 `PlayerSolidTime` 동안 단색 실루엣으로 돌아온 뒤 원래 재질을 복구한다. `PlayerRestoreMaterial`이 있으면 그 위에 임시 오버레이를 씌워 `PlayerRestoreTime` 동안 발부터 디더로 걷는다. 없으면 원래 재질로 바로 돌아온다. 홀로 재질이 없는 패턴은 이 복원을 생략한다.

`MI_TerPlayerRestoreOverlay`의 `HoloColor`·`SolidBrightness`를 홀로 플레이어 MI와 맞춰 이음새를 줄인다. `SolidStart`·`SolidTime`과 `DitherOrigin`·`DitherFrontStart`·`DitherFrontSpeed`·`DitherBand`는 실행 중 C++이 설정한다. 중단·EndPlay는 원래 슬롯과 오버레이를 복원한다.

## 검증 상태와 남은 확인

2026-11-11 R5-fix4: 바닥 높이 유효성·바닥 전용 디더/숨김/조기 공개 정리 경로를 C++에서 확인했다. WorldWave Custom 노드의 캐시 메타데이터(도구 보고 `is_stale=false`)에서 공백 전환·스텐실·안개·격자·종료 파동 계산을 읽었다. 에셋은 수정하지 않았고 실제 화면·테스트·PIE는 미검증이다. 빌드 결과와 리뷰 경로는 shared design handoff의 최신 `Codex → Claude` 항목을 따른다.

사용자는 PIE에서 다음을 확인한다.

- 세 패턴의 덮기·격리·공개·중단과, 종료 뒤 화면 효과/조명/재질 복원.
- 방 프리미티브 세 개와 키·필 라이트가 Channel 1만 사용하는지, 맵 라이트 영향과 방 표면의 데칼이 없는지 확인한다. Point 라이트 부착 램프는 범위 안에서 숨고 공개·중단 뒤 복원되며 Directional·SkyLight·`TerTransitionKeep` 액터는 숨지 않아야 한다. 공개 뒤 맵 조명·데칼과 플레이어/맵 채널이 원래대로인지 확인한다.
- PhysicalTiles 바닥 이음새·먼 타일 밝기·지형 관통, 공중 시작과 움직이는 발판 위 시작.
- 세 패턴에서 출발 지점 큰 바닥이 방 바닥 타일이 깔린 뒤 사라지고 발밑 구멍이 없는지, `MapRadius` 밖 바닥이 파면을 따라 사라지는 모습을 확인한다. 넓은 바닥·Landscape의 마감 시각 숨김/복귀가 끊겨 보이는지도 확인한다.
- 바닥 파면 시작 전·디더 진행 중 조기 공개와 중단 후 원래 재질·가시성 복귀, 디더 컴포넌트 잔류 없음, 충돌 유지와 플레이어 Z 연속성.
- HoloCage 격자의 플레이어 관통·벽 깜박임·유휴 상태 잔상, OpenSpace 블록과 수평선.
- 실제 레벨 스포너의 보류/해제와 등장 디더, 맵 반경 밖 모서리 오브젝트의 갑작스러운 등장 여부.

성능은 미측정이다. 0.5초 재탐색, 확장 ISM과 픽셀별 격자 루프를 실제 맵에서 측정해야 한다. spawn hold는 단독 소유여서 전환 중 Loading/Respawn의 hold 요청과 충돌할 수 있다. 다른 시스템의 stencil 변경은 시작 때 저장한 값으로 복원되며, 지면 하나에 벽까지 합친 메시와 숨긴 적의 지속 AI도 남은 제약이다.
