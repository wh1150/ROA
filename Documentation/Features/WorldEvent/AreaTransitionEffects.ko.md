# 공간 전환 연출 설정

에셋 위치: `/Game/Ter/VFX/Transition/AreaTransition/`. 공간 로드·이동·실패 처리는 [R5 저작 안내](R5_SpatialTransition.ko.md)를 따른다.

## 패턴과 책임

| 패턴 BP | 표현 | 주요 설정 |
|---|---|---|
| `BP_TerAreaTransitionPresenter` | HoloCage, 홀로 방과 3D 격자 | 기본 WorldWave MI의 `Grid3DBrightness` |
| `BP_TerAreaTransition_PhysicalTiles` | 흰 물리 타일 방과 바깥 바닥 | `bMapFloorTiles`, Physical WorldWave MI |
| `BP_TerAreaTransition_OpenSpace` | 벽 없는 바닥·공중 블록·수평선 | `bUseCeilingBlocks`, Open 계열 MI |

`ATerAreaTransitionEffectPresenter`가 단계 상태·타이머·Request/Phase ID·완료 보고를 소유한다. BP는 머티리얼·메시·MPC와 수치, `On*` 훅을 지정한다. `StartCover`·`StartReveal`·`Abort`는 BP에서 오버라이드하지 않는다.

`BP_TerAreaTransitionTestDriver`의 Claude 제작 기록상 선택 키는 `1` HoloCage, `2` PhysicalTiles, `3` OpenSpace다. `T` 실행, `Y` 중단, `P` 기존 패턴 순환이며 실제 입력은 배치된 Driver로 확인한다.

## 진행 순서와 조정

움직이는 오브젝트 디더 소멸 → 플레이어에서 맵 타일 확산 → 벽 격리 → 벽 개방 → 맵 공개 → 보류된 스폰의 디더 등장 순서다. 공중에서 시작하면 아래 지면을 trace해 방 높이를 정한다.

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

오브젝트 디더는 `UTerTransitionDitherComponent`가 대상과 부착 액터의 메시 슬롯을 임시 MID로 교체한다. 종료/취소 때 자신이 적용한 MID가 남은 슬롯을 원래 재질로 복원한다. 지면 액터는 숨김·디더에서 제외한다. 숨긴 액터의 충돌과 적 AI는 유지된다.

PhysicalTiles의 확장 바닥은 평면이다. 굴곡진 지형에서는 타일이 뜨거나 높은 지면이 관통할 수 있다. `MI_TerTransitionTile`의 `FloorFogStart`·`FloorFogDistance`·`FloorFogColor`로 먼 바닥을 공백에 섞고 `FloorGlow`·`FloorGlowStart`로 먼 타일 밝기를 조정한다.

## 3D 격자와 OpenSpace

3D 격자는 WorldWave PP 안의 해석적 선이다. `Grid3DBrightness=0`이면 격자 계산을 건너뛴다. 색·두께·간격·범위는 `Grid3DColor`·`Grid3DWidth`·`Grid3DSpacing`·`Grid3DSpacingZ`·`Grid3DRange`, 밀도는 `Grid3DCount`·`Grid3DLevels`로 조정한다. `Grid3DFadeIn`·`Grid3DFadeOut`은 덮기 끝/공개 시작의 페이드 시간이다. 큰 `Grid3DRipple`에서는 한 선이 갈라져 보일 수 있어 PIE로 조정한다.

OpenSpace는 벽·천장을 끄고 `CeilingBlocks` ISM을 쓴다. 개수·간격·높이·크기는 `CeilingBlockGridN`·`CeilingBlockCell`·`CeilingBlockHeight`·`CeilingBlockSizeRange`·`CeilingBlockThicknessRange`, 배치는 `CeilingBlockSeed`로 조정한다. `MI_TerTransitionBlock`의 `WaveAmp`·`WaveSpeed` 등은 부유 움직임, Open WorldWave MI의 `VoidGradient`·`SkyHorizonColor`·`SkyZenithColor` 등은 공백 배경을 정한다.

## 검증 상태와 남은 확인

2026-11-11 Codex 인계 확인: 현재 C++의 반경 밖 모서리 이동 오브젝트 제외 조건과 바닥/블록 시간 계산을 확인했다. 지정 Editor 빌드 1회 성공(`Target is up to date`, 재컴파일 0건). Claude가 남긴 최종 테스트 로그는 19/19 Success와 종료 코드 0이다. Codex는 테스트·에디터 에셋 검사·PIE를 재실행하지 않았다. Claude 기록의 BP 15개 컴파일·에셋 67/67 검증은 별도 에디터 재검증 결과가 아니다.

사용자는 PIE에서 다음을 확인한다.

- 세 패턴의 덮기·격리·공개·중단과, 종료 뒤 화면 효과/조명/재질 복원.
- PhysicalTiles 바닥 이음새·먼 타일 밝기·지형 관통, 공중 시작과 움직이는 발판 위 시작.
- HoloCage 격자의 플레이어 관통·벽 깜박임·유휴 상태 잔상, OpenSpace 블록과 수평선.
- 실제 레벨 스포너의 보류/해제와 등장 디더, 맵 반경 밖 모서리 오브젝트의 갑작스러운 등장 여부.

성능은 미측정이다. 0.5초 재탐색, 확장 ISM과 픽셀별 격자 루프를 실제 맵에서 측정해야 한다. spawn hold는 단독 소유여서 전환 중 Loading/Respawn의 hold 요청과 충돌할 수 있다. 다른 시스템의 stencil 변경은 시작 때 저장한 값으로 복원되며, 지면 하나에 벽까지 합친 메시와 숨긴 적의 지속 AI도 남은 제약이다.
