# Rifle Walker 본 기준 조준과 Aim Offset 보정

## 현재 동작

Control Rig 없이 C++ 조준점과 AO Yaw/Pitch 보정을 사용한다.

1. 플레이어 기본 Mesh의 특정 본/소켓 월드 위치에서 높이 상수를 빼 실제 목표점을 구한다.
2. Walker → 목표점의 수평 각도를 `AimTurnSpeedDeg` 속도로 따라간다.
3. 이 느린 Yaw와 현재 플레이어 수평 거리로 논리 조준점을 만들고, Z는 본 기준 목표 높이로 유지한다.
4. 공격 시작 시 고정한 사격 기준점 → 논리 조준점 방향으로 AO Yaw/Pitch를 보정한다.
5. 레이저와 총알은 `Muzzle` 소켓의 실제 월드 +X 방향으로 `FireRange`까지 진행한다. 논리 조준점을 향해 발사 방향을 다시 계산하지 않는다.

```text
PlayerAimLocation = PlayerMesh.GetSocketLocation(TargetAimBone) - WorldUp * TargetAimHeightOffset
CurrentAimWorldYaw = FixedTurn(CurrentAimWorldYaw, TargetYaw, AimTurnSpeedDeg * DeltaTime)
ShotDirection = MuzzleSocketWorldTransform.GetUnitAxis(X)
PoseDirection = Normalize(AimTargetWorldLocation - AimReferenceLocation)
AOYawWorld = PoseDirection.Rotation.Yaw + AimYawCorrection
AOPitchWorld = PoseDirection.Rotation.Pitch + AimPitchCorrection
```

`CurrentAimWorldYaw`는 논리 호밍 상태이며 GA 내부에서만 관리한다. `AimWorldRotation`은 보정된 애니메이션용 방향이다. AO 결과를 호밍 상태나 목표점에 다시 넣지 않는다. 몸이 플레이어를 향해 회전하면 `ContinuousAimYaw`만 몸 기준으로 보정하고 월드 조준 방향은 변경하지 않는다.

실제 총구 소켓의 위치와 회전으로 탄도를 결정한다. 논리 조준점은 AO가 총을 돌리기 위한 입력일 뿐 레이저/탄도의 목적지로 사용하지 않는다. 총열이 플레이어를 향하지 않으면 플레이어 방향으로 판정을 보정하지 않으며, 실제 총열 축의 Trace가 플레이어 충돌체에 닿아야 타격된다.

현재 총기 에셋의 Muzzle=(77, 0, 10), BarrelRear=(25, 0, 10), Muzzle 회전=(0, 0, 0)을 에디터에서 확인했다. 총열 축은 로컬 +X이며 Muzzle 소켓의 +X와 일치한다. 레이저, 격발, 아군 회피 검사는 같은 `GetMuzzleRay` 결과를 사용한다. 아군 회피 방향의 좌우 판단도 실제 총열의 회전 방향을 사용한다.

AO 기준점은 경고 시작 시 총구를 Actor 로컬 좌표로 변환해 높이·좌우 오프셋을 한 번 저장한 값이다. 이후 논리 조준 Yaw의 좌표계로 이 고정값을 적용한다. 전방 오프셋 X는 0으로 둔다. 목표가 총기 길이보다 가까워져도 AO 기준점의 앞뒤를 오가며 180도 반전되지 않도록 하기 위함이다. 실제 총구 위치는 레이저·총알의 시작점 계산에 계속 사용한다.

매 업데이트마다 애니메이션 결과인 총구 위치를 AO 기준으로 다시 넣으면 `AO → 총구 이동 → AO 재계산` 피드백이 생긴다. 가까운 목표에서는 두 각도를 번갈아 선택할 수 있으므로 보간 속도를 줄이는 대신 이 연결을 제거했다. Light 피격 후 재개할 때도 최초 기준을 유지한다.

## BP Class Defaults

대상: `/Game/Ter/Enemy/RifleWalker/Blueprint/BP_TerRifleWalker`

`Combat | Aim`에서 다음 값을 설정한다.

| 항목 | 기본값 | 의미 |
| --- | --- | --- |
| Target Aim Bone | spine_05 | 플레이어 기본 Mesh에서 읽을 본 또는 소켓 |
| Target Aim Height Offset | 5 cm | 본 월드 위치에서 아래로 뺄 높이. 양수를 키우면 실제 목표점이 낮아진다. |
| Aim Yaw Correction | 0 deg | 탄도를 유지한 채 AO 입력의 좌우 각도만 보정 |
| Aim Pitch Correction | 0 deg | 탄도를 유지한 채 AO 입력의 상하 각도만 보정 |

플레이어 `BP_PlayerCharacter`의 기본 Mesh는 `/Game/GASP/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin`이며 `spine_05`가 있는 것을 확인했다. SchoolGirl 파생 BP도 캐릭터의 기본 Mesh를 기준으로 조준한다. 외형 Mesh를 별도로 순회하지 않는다.

기본 Mesh 또는 본 이름을 변경하면 `Target Aim Bone`도 맞춘다. 지정한 본이 없으면 공격을 취소하며 캡슐 중심을 대신 사용하지 않는다.

이전 `AimOriginOffset` 설정은 제거했다. 사격 기준은 공격 시작 시 코드에서 고정하며 별도의 에디터 설정은 필요하지 않다.

## ABP 연결

대상: `/Game/Ter/Enemy/RifleWalker/Animation/ABP_RifleWalker`

기존 연결을 유지한다.

```text
AimYaw = RifleWalker.ContinuousAimYaw
AimPitch = Clamp(Delta(AimWorldRotation, ActorRotation).Pitch, -90, 90)
```

- Delta (Rotator)의 A: `AimWorldRotation`
- Delta (Rotator)의 B: Walker의 `ActorRotation`
- AO의 X: `AimYaw`
- AO의 Y: `AimPitch`
- 피격 시 기존 AimAlpha 유지 및 Slot/AO 합성도 그대로 사용한다.
- AO 보정 뒤 추가로 플레이어 각도를 더하거나 `CurrentAimWorldYaw`에 보정값을 넣지 않는다.
- 현재 구성에는 Control Rig 노드를 추가할 필요가 없다.

## 기본 포즈와 총기 정렬

대상 메시와 포즈:

- Skeleton Mesh: `/Game/Ter/Enemy/Walker/Mesh/SK_Walker_Base`
- Static Mesh: `/Game/Ter/Enemy/Walker/Mesh/SM_Walker_Rifle`
- 기본 사격 포즈: `/Game/Ter/Enemy/RifleWalker/Animation/Idle/MM_Rifle_Idle_Hipfire`

1. 레퍼런스 A 포즈가 아닌 기본 사격 포즈를 미리 본다.
2. `SM_Rifle`을 실제 부착 본/소켓에 연결한다. 현재 스켈레톤의 `weapon_r1`은 `hand_r`의 자식이다.
3. 오른손 손잡이와 왼손 그립이 맞는 기본 부착 위치를 확인한다.
4. Muzzle 소켓이 총구 중앙에 있고 소켓 +X가 총열 앞으로 향하는지 확인한다. C++는 이 소켓의 위치와 월드 +X를 사용한다. 현재 에셋은 이 축이 일치하며 추가 회전 설정이 필요하지 않다.
5. AO가 0/0일 때의 기본 총열 방향을 먼저 확인한다. 메시 자체가 뒤집힌 경우 부착 회전을 수정한다.

## 포즈 보정값 조절 순서

1. `Aim Yaw Correction`과 `Aim Pitch Correction`을 모두 0으로 시작한다.
2. 플레이어를 8m 정도 앞에 두고 움직임이 멈춘 상태에서 조준이 수렴할 때까지 기다린다.
3. 총열만 레이저보다 좌우로 일정하게 어긋나면 Yaw Correction을 1~2도씩 바꾸어 포즈를 맞춘다.
4. 총열만 레이저보다 위아래로 어긋나면 Pitch Correction을 1~2도씩 바꾼다.
5. 부호는 AO 포즈의 실제 반응을 보고 확인한다. 샘플 축이 반대라면 기본 AO 샘플/축 배치를 먼저 점검한다.
6. 목표가 명치보다 위/아래에 있는 경우에는 Correction 대신 Target Aim Height Offset으로 실제 목표 높이를 조절한다.
7. 4m와 2m에서도 확인한다. 총구의 좌우/높이 차이에 따른 거리별 보정은 C++가 계산하므로 거리에 따라 상수 보정값을 계속 바꾸지 않는다.

AO 포즈의 총열 회전이 입력 각도에 대체로 대응해야 이 보정이 맞는다. 특정 샘플 구간에서만 오차가 커지면 해당 AO 애니메이션/보간을 확인한다. 수치 보정과 실제 메시 정렬의 결과는 PIE에서 확인해야 한다.

## Niagara

1. Emitter Local Space를 끈다.
2. Position 타입 `User.BeamStart`, `User.BeamEnd`를 Beam 시작/끝에 연결한다. 둘 다 C++에서 전달한 월드 좌표다.
3. `BeamEnd`는 이미 FireRange까지 계산되어 있으므로 Niagara에서 길이를 재계산하거나 플레이어 위치로 덮어쓰지 않는다.
4. 직선 레이저라면 Beam Emitter Setup의 Use Beam Tangents를 끈다. Tangent/Noise 등으로 선을 휘게 만드는 보정을 사용하지 않는다.
5. `User.WarningProgress`는 Float이며 Particle Update에서 두께 Lerp의 Alpha로 사용한다. 경고 3초 동안 0→1, 사격 중 1이다.
6. 공격이 끝날 때 C++가 컴포넌트를 정리하므로 시스템이 경고 3초 직후 자체 종료되지 않도록 수명을 설정한다.

레이저 길이는 플레이어 거리와 무관하게 FireRange다. 총열 자체가 아래를 향하면 레이저도 아래로 진행한다. 레이저가 지면 뒤로 가려져 보이는 길이가 짧아지는 것과 C++에서 길이를 줄이는 동작을 구분한다.

## 검증

- 빌드와 자동화 테스트로 본 위치/높이 오프셋, 근접 조준점 높이, 고정 사격 기준에 따른 AO 방향, 보정값과 호밍 상태의 분리, 총기 길이보다 가까운 목표의 0/180도 반전 방지를 검증한다.
- 경고/사격 중 Strafe, Light 피격 후 재개, Medium 취소, 퍼펙트 가드 반격 무시도 기존 테스트로 검증한다.
- 실제 총기 에셋에서 소켓 +X와 총열 축이 일치하는지, 총열 앞의 표적은 충돌하고 총을 90도 돌리면 같은 표적에 충돌하지 않는지 검사한다. 플레이어 접근이 물리 총열 방향을 바꾸지 않는지도 검사한다.
- 에셋은 수정하지 않았다. 실제 총열의 시각적 정렬, 보정값 튜닝과 AO 샘플 사이 보간은 PIE 확인이 필요하다.
