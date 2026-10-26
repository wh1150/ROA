# 무기 축 정리 작업

기준 메시: `/Game/Ter/Item/Definition/PresenterActor/Mesh/Katana/SM_Katana01`.

## 준비한 수정본

- `WeaponAxisNormalized.blend`: 원본과 수정본을 각각 별도 Collection에 보관한다.
- `WeaponAxisReview.png`: 기준 카타나와 수정본의 형태 비교 이미지.
- `OriginalExports`: Unreal 원본 메시의 FBX. 카타나는 비교용이며 수정하지 않는다.
- `NormalizedExports`: 수정된 메시를 LOD별로 분리한 FBX.
- `normalize_blender.py`: `WeaponAxis_Originals` Collection에서 수정본을 생성하고 내보내는 Blender 스크립트. 이미 수정본 Collection이 있으면 중복 실행을 막는다.
- `OriginalMeshes.json`: 원본 재질, LOD 수, 참조 에셋 정보.
- `BackupManifest.json`: 실제 에셋 적용 전 원본 파일의 백업 경로와 해시.
- `apply_unreal.py`: 수정 FBX를 적용하고 판정 소켓과 PresenterActor 보정을 정리한 Unreal 에디터 Python 스크립트. 중복 적용을 막는다.
- `BeforeApplyState.json`, `AppliedState.json`: 적용 전후 메시·소켓·Blueprint 설정.
- `AppliedLODVerification.json`: 적용 에셋을 다시 내보내 확인한 LOD별 방향.

칼끝 방향은 Unreal +Y, 칼날 평면은 YZ 기준이다. 기존 PresenterActor의 보정을 메시 데이터에 반영한다.

| 메시 | 반영한 변환 |
|---|---|
| `SM_Sword` | 기존 180도 방향 보정, Y -4cm, 칼날 평면을 맞추기 위한 길이 축 주위 회전 |
| `SM_Void_Sword_Sword` | 기존 0.8배 크기 및 Y +39cm |
| `SM_Two_Colors_Epee_Sword` | 기존 180도 방향 보정 및 Y +54cm |
| `SM_Two_Colors_Epee_Sheath` | Epee와 동일한 기준 변환 |

원본에 자동 생성된 LOD가 있으므로, 적용 시 기존 LOD 수와 생성 설정을 확인해야 한다. 재질 슬롯 이름도 원본과 일치시켰다.

## 2026-10-26 진행 상태

Blender 수정본 생성·저장과 FBX 내보내기는 완료했다. 검증용 복제 대검에 첫 LOD를 임포트해 크기와 방향을 확인했다. 이후 UV 검증에서 원본에 없는 채널을 조회하여 에디터가 종료되었다. 해당 채널 조회를 재사용하지 않는다.

에디터 재실행 후 복원 창은 사용자가 처리했다. 이후 복제 메시에서 유효한 기본 UV 채널만 비교했고, 재질 슬롯·정점·삼각형·LOD 개수 보존을 확인했다. 기본 UV 차이는 렌더 데이터 FBX 내보내기 정밀도 범위(최대 0.001 미만)였다.

**실제 Static Mesh 4개와 PresenterActor Blueprint 3개에 적용·저장 완료했다.**

- 대상 메시: `SM_Sword`, `SM_Void_Sword_Sword`, `SM_Two_Colors_Epee_Sword`, `SM_Two_Colors_Epee_Sheath`.
- 대상 Blueprint: `BP_Weapon_GreatSword`, `BP_Weapon_Katana1`, `BP_Weapon_GreatSword1`.
- 세 Blueprint의 MeshComponent 위치·회전은 0, 스케일은 1로 초기화했다. 기존 재질 Override는 유지했다.
- `Blade_Base`, `Blade_Tip` 위치에 메시 변환을 반영하고 회전 0·스케일 1로 통일했다. 메시 밖에 있던 Void Sword의 `Blade_Tip`은 실제 칼끝 안쪽 0.5cm로 옮겼다.
- 기준 `SM_Katana01`, `BP_Weapon_Katana`, `BP_SmearPresentationActor`는 변경하지 않았다.
- 저장 패키지를 다시 불러와 소켓과 Blueprint 기본 Transform을 재확인했다. 적용 메시를 다시 FBX로 내보내 총 13개 LOD의 +Y 방향도 확인했다.
- 검증용 복제 메시·Blueprint 5개는 참조 범위를 확인한 뒤 삭제했다.
- C++ 빌드 및 PIE 전투 테스트는 실행하지 않았다. 장착·공격 모션에서 최종 외형과 판정은 플레이 확인이 필요하다.
