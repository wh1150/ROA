# 인벤토리 시퀀스 끝점 AI 인수인계

기준: `develop` / `649007e8a` + 기존 미커밋 변경 포함. 갱신: 2026-11-11 KST.

## 2026-11-11 추가: 대상 위치 이동량 반영

기준: develop / 649007e8a + 미커밋. 사용자 요청으로 Sequence 모드의 인벤토리 중심 추적을 변경했다. 앞선 시퀀스 끝점 정리와 별개로 이번에는 시퀀스 uasset을 편집하지 않았다.

변경 파일: Source/TerGame/Camera/Mode/TerCameraMode_Sequence.{h,cpp}.

- bFollowTargetLocation: EditDefaultsOnly / Sequence Camera, 기본 false. 공유 모드의 기존 사용처 보존을 위해 인벤토리 BP에서만 켜야 한다. BP_UISequenceCamera의 기존 부모 클래스 문자열과 인벤토리 연결 문서를 로컬 파일로 확인했다. MCP 연결 실패로 실제 새 프로퍼티 저장은 미반영이다.
- TargetLocationOffset = 현재 대상 Actor 위치 - 진입 때 캡처한 TransformOrigin 위치. Native ReadSequenceCameraView 진입 시 갱신한다. SequenceInstanceData의 기준 변환은 고정하고, 최종 CameraComponent 위치에 offset을 합산하므로 엔진 Sequencer 평가와 카메라 모드 업데이트 순서에 의한 원점 1프레임 지연을 추가하지 않는다. 카메라의 실제 시퀀스 액터 자체를 매번 이동시키지는 않는다.
- 이전 offset과의 차이를 View.Location과 활성 InternalBlendFromView.Location에 적용한다. 재생 중에는 평가된 위치+전체 offset으로 출력하고, 완료 후 bUseSequenceCameraView=false인 유지 상태에서는 delta만 적용한다. 한 프레임 내 여러 Read 호출은 동일 offset으로 중복 누적되지 않는다. 정지 상태의 offset은 비교 후 조기 반환한다.
- PlaySequence는 시퀀스 카메라 액터를 View.Location - TargetLocationOffset에서 시작한다. 이미 출력에 반영한 이동량이 미키잉 채널/다음 재생에서 두 번 합산되는 것을 방지한다.
- CaptureTransformOrigin(세션 시작/요청·대상 교체)과 OnDeactivation에서 offset=0. explicit target이 파괴되면 기존 offset을 보존하고 다른 액터로 자동 전환하지 않는다. 원래 타겟 해석은 explicit weak TargetActor 또는 GetTargetActor를 사용한다. 회전은 진입 캡처 yaw를 유지한다.

추가 타이머·Tick·오브젝트 생성·동기 로딩·에셋 연결은 없다. 기존 카메라 평가에서 O(1) 위치 조회/벡터 연산만 추가한다. UI ViewModel/Binding 및 시퀀스 트랙/커브는 변경하지 않는다. 실제 성능 향상 수치는 측정하지 않았다.

정적 검토: 반복 Read, 시작/대상 교체/재진입 초기화, 내부 보간 중 이동, 유지 화면 이동, 타겟 소멸 시 보존을 확인했다. git diff --check 통과. 빌드/자동 테스트/PIE 미실행. BP Follow Target Location=true 설정은 사용자 빌드 후 필요하다. 이 값이 켜지기 전에는 기존 동작이 유지된다.

## 승인 범위와 기준

사용자는 InventorySequence 폴더의 시작·최종 위치 일관성을 요청했고 무빙·커브 변경을 제외했다. 후속 답변으로 실제 촬영 위치 기준의 끝점 보정을 승인했다. 적용은 CineCameraActor Transform의 기존 시작·종료 키 값 27개에 한정했다. 새 트랙/키 추가, 삭제, 리타이밍, 곡선·탄젠트 설정 변경, C++/WBP/카메라 데이터 에셋 수정은 없다.

정식 기준 화면은 SC_UI_Inventory_Enter의 끝(Overview), EnterElly의 끝(Elly), EnterSuget의 끝(Suget), EnterWeapon의 끝(Weapon)이다. 이 네 끝점은 그대로 두었다. EnterElly/EnterSuget 시작은 이미 Overview와 같으므로 변경하지 않았다.

## 촬영 위치 계산

기존 CameraComponent Transform의 정적 기본값 또는 단일 키 값을 유지한다. EnterWeapon은 컴포넌트 로컬 위치 (65.112151, -16.981344, 5.125592), 대부분 다른 시퀀스는 (22.261673, 3.706768, 0.621825)를 가진다. EllyToWeapon에는 컴포넌트 Transform 트랙이 없다. 현재 CineCameraActor CDO의 컴포넌트 상대 위치/회전은 0이며, UTerCameraMode_Sequence::EnsurePlaybackObjects는 ForceRestoreState, PlaySequence는 이전 플레이어 Stop 후 재연결한다. 따라서 EllyToWeapon은 별도 오프셋 0을 사용하여 정적으로 계산했다. 이 런타임 가정의 실제 PIE 확인은 남아 있다.

모든 대상 컴포넌트 상대 회전은 0, 액터 스케일은 1이다. 실제 촬영 위치 = 액터 위치 + 액터 회전으로 회전한 컴포넌트 로컬 위치. 목표 액터 위치 = 기준 촬영 위치 - 해당 전환의 회전된 컴포넌트 오프셋. 회전은 기존 키 값에 가장 가까운 동치각을 사용하여 360도 불필요한 회전을 피한다. Weapon yaw 351도와 SugetToWeapon 끝 -9도는 같은 방향이다.

SugetToWeapon Rotation.Z에는 마지막 표시 프레임 26 안에 26.0과 26.0187500119의 종료 키가 있다. 두 키의 시간과 개수를 보존하고 모두 -9도로 맞췄다. EnterWeapon Location.X의 시작 서브프레임 0.0724999905도 유지했다.

## 검증과 복구

NarshaMCP의 연결 에디터 프로젝트 경로를 확인했다. 상태 조회는 TerGame / UE 5.8.4 / PIE 비활성 상태였다. 프로젝트와 브랜치는 develop / 649007e8a이며 대상 7개 에셋은 작업 전부터 모두 수정 상태였다.

키 스냅샷 전후를 비교하여 값 변경 27개 외 키 개수·시간·서브프레임·보간·탄젠트 모드/수치/가중치가 동일함을 확인했다. 모든 채널의 기본값도 동일하다. 같은 위치·방향 기준 연결 9곳을 0.001cm/0.001도 허용 오차로 확인했다. 저장한 에셋은 EnterWeapon, EllyToSuget, EllyToWeapon, SugetToWeapon 네 개이며 save_loaded_asset은 모두 true였다. 다른 세 시퀀스는 저장하지 않았다.

증거: Saved/InventorySequenceEndpointPlan.json, InventorySequenceEndpointsBefore.json, InventorySequenceEndpointsAfter.json, InventorySequenceDefaultsBefore.json, InventorySequenceEndpointVerification.json. 디스크 백업은 Saved/Backups/InventorySequenceEndpoints-20261111. 백업 uasset은 작업 전 디스크 상태이며 미저장 편집까지 포함한다고 가정하면 안 된다. Before/Defaults JSON은 작업 직전 에디터 메모리에서 읽었다. 복구가 필요하면 이번 작업의 각 키 old 값만 되돌려 기존 사용자 편집을 보존한다.

빌드·자동 테스트·PIE·시퀀스 재생은 수행하지 않았다. 실제 영상에서의 연속성과 역재생은 사용자가 확인한다. 이번 에셋 수정으로 추가 런타임 연산·로딩·객체 생성은 발생하지 않는다.
