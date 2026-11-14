## 2026-11-13 · Head–Arm / Torso–Leg 직접 전환

기준: develop / d1ec829fa + 미커밋 변경.

검증 완료: TerGameEditor 빌드 성공, 카탈로그 VALID/오류0/경고0. PIE에서 Head→Arm 정방향, Arm→Head 역방향, Torso→Leg 정방향, Leg→Torso 역방향의 해당 시퀀스 재생 및 도착 후 HeadToLeg 정지 유지가 모두 기록됐다. 대조군 Head→Torso도 기존 경로로 재생/정지했다. 근거는 Saved/Backups/InventoryDirectPairs-20261113/runtime.json이며 에디터 Python에서 최신 결과 5개 모두 played/settled=true를 조회했다. 재생 도중 방향 반전 분기는 정적 검토했으며 별도 실행 표본은 없다. 테스트 PIE 종료, 에디터 유지.

승인 범위는 두 개 사용자 시퀀스와 인벤 소켓 경로 연결이다. ChangeProfile에서 같은 ProfilePath 내부의 정확한 태그 쌍 Transition을 PlayProfilePath보다 우선한다. 재생 중 같은 전환의 역방향 요청은 현재 시간에서 방향만 바꾸고 PathEntryProfileTag를 갱신한다. 종료 후 StartIdle은 도착 소켓의 기존 HeadToLeg 마커에서 유지한다. 다른 쌍은 기존 경로를 사용한다. 카탈로그 태그는 Elly↔Equipment.Arm1, Equipment.Torso1↔Equipment.Leg1이며 별도 하드코딩이나 로딩/Tick 추가는 없다. 카메라 재바인딩용 TerSequenceCamera 태그가 두 원본에 존재함을 확인했다. 백업 및 연결 전후 목록: Saved/Backups/InventoryDirectPairs-20261113.

# 인벤토리 시퀀스 끝점 AI 인수인계

기준: `develop` / `6722f3dfa` + 기존 미커밋 변경 포함. 갱신: 2026-11-12 KST.

## 최신 작업 · Overview와 소켓의 양방향 Enter

기준 `develop` / `6722f3dfa`와 미커밋 변경, 2026-11-12 KST. 승인 범위는 엘리의 전신샷·소켓 사이 직접 카메라 경로 및 호버 클릭 라우팅이다.

- `UTerInventoryPlayerWidget::SelectModuleSocket`에서 전신 미리보기의 선택 슬롯 태그를 `TGuardValue`로 `SelectModulePhase` 호출 동안 전달한다. `OnModulePhaseChanged_Implementation`이 첫 카메라 요청에서 이 프로필을 사용한다. 상세 슬롯 선택도 같은 `ResolveCharacterSocketCameraProfile`을 사용한다. WBP와 ViewModel 연결은 기존 경로를 쓴다.
- `UTerCameraMode_Sequence::ChangeProfile`은 경로 진입·이탈에서 정확한 태그 쌍의 전환이 해당 소켓의 EntrySequence를 사용하면 먼저 실행한다. 이 조건으로 공통 Head 앵커 복귀와 일반 모듈 전환의 범위를 구분한다. 같은 Enter가 아직 재생 중이면 현재 위치에서 방향을 전환한다.
- `PathEntryProfileTag`는 재생 중인 Enter가 도착할 부위를 기억한다. `StartIdle`에서 그 마커로 경로를 시작하고 최신 요청이 다른 부위면 그곳부터 이동한다. 종료·교체 시 StopPlayback이 상태를 비운다. 부위별 Enter 끝과 마커의 자세 차이는 기존 FallbackBlendTime을 적용한다.
- `DA_UISequenceCamera`의 Torso1/Arm1/Leg1 EntrySequence와 Overview 양방향 전환 6개를 지정했다. Elly의 기존 양방향 전환까지 합쳐 4부위에 적용되며 카탈로그에는 총 18개 전환이 있다. `HeadToLeg`와 Enter 촬영 키는 편집하지 않았다.
- 전환 시점에만 기존 카탈로그 조회와 마커 해석을 수행한다. 새 Tick·타이머·동기 로딩은 없다. 카탈로그 검증 VALID, 오류·경고 0. 백업 및 결과는 `Saved/Backups/InventorySocketEnter-20261112`에 있다. C++ 빌드와 PIE는 미실행이다.

## 현재 연결: 사용자 작성 HeadToLeg

기준 `develop` / `6722f3dfa` + 미커밋 변경, 갱신 2026-11-12 KST. 승인된 범위는 새 HeadToLeg의 마커를 기존 소켓 경로 시스템에 연결하는 것이다. C++·WBP·태그 등록·전환 배열은 수정하지 않았다.

`SC_UI_Inventory_HeadToLeg`의 기존 마커 이름 Head/Torso/Arm/Leg/HeadReturn을 각각 `Ter.Camera.Profile.UI.Inventory.` + Elly/Equipment.Torso1/Equipment.Arm1/Equipment.Leg1/Elly로 변경했다. 마커 시각과 색을 보존하고 같은 Elly 태그로 경로를 닫았다. 재생, 카메라 컷, 카메라 트랜스폼 및 초점 거리 섹션의 배타적 끝을 84에서 85로 확장했다. Torso 마커 21은 원래 위치이며, 근접한 촬영 키 22의 시간은 그대로다.

`DA_UISequenceCamera`의 해당 네 프로필에서 IdleSequence=HeadToLeg, bUseProfilePath=true다. 기존 ResolveProfilePath와 PlayProfilePath가 마커 순서를 해석한다. Head↔Arm은 기존 동률 규칙에 따라 Torso 경유 정·역방향을 사용한다. 기존 TerSequenceCamera 태그가 카메라 재바인딩을 담당한다. 별도 전환 시퀀스, 런타임 검색, 로딩, 평가 로직은 추가하지 않았다.

두 에셋 검증 결과 VALID, 오류·경고 0. 키 시각은 변경 전후 일치한다. 백업과 검사 결과는 `Saved/Backups/InventoryHeadToLeg-20261112`에 있다. 기존 디스크 파일이 있는 경우에만 백업했으며, 사용자의 저장 전 촬영 키는 이번 저장본에 포함된다. PIE는 미실행이다.

이하 내용은 이전 구현 기록이다.

## 현재 구현: 레일 경로와 화면 구도 추적

기준 develop / 6722f3dfa + 미커밋 변경, 갱신 2026-11-12 KST. 승인 범위는 새 레일 시퀀스/SchoolGirl 대상 Offset/Influence/왼쪽 1/3 구도와 기존 부위 순환 유지다. 빌드·재시작·PIE는 사용자 명시 승인 범위다. 다른 팀 작업·기존 UI·원본 Enter 시퀀스는 이번 변경 대상이 아니다.

- `Camera/Sequence/TerSequenceCameraRail.{h,cpp}`: ACameraRig_Rail 파생 클래스. Interp/BP 편집 가능한 TargetOffset(cm, 대상 로컬), TargetScreenPosition(0~1, 기본 1/3·1/2), Influence(0~1, 기본1). 별도 타깃 에셋·액터를 보유하지 않고 CalculateFramedRotation에 요청 대상을 주입한다. 화면 좌표에 대응하는 로컬 광선과 타깃 방향으로 목표 회전을 구하고 authored 회전과 quaternion Slerp한다. 자체 Tick/타이머/세계 검색은 추가하지 않았다. 엔진 레일의 기존 Tick은 상속한다.
- `TerCameraMode_Sequence`: `TerSequenceFramingRail` 바인딩 태그가 있는 시퀀스만 구도 보정을 켠다. GetBoundObjects로 해당 시퀀스 레일을 찾고 weak 캐시에 저장한다. 스폰 전에는 다음 평가에서 재시도하며 StopPlayback에서 캐시와 태그 플래그를 비운다. 기존 최종 위치(CineCamera 위치+플레이어 이동량)를 사용하고 회전만 바꾼다. 제어 회전·카메라 스택 종료/복구 정책은 유지한다. 다른 시퀀스에는 새 구도가 적용되지 않는다.
- 새 `SC_UI_Inventory_EllyRail`: 레일/카메라 spawnable, 카메라 컴포넌트 자식 바인딩. 카메라 태그 TerSequenceCamera는 기존 런타임 카메라로 오버라이드된다. 엔진 MovieScene3DPathTrack이 레일의 스플라인 위치를 직접 평가하며 TransformMask=56(회전만)으로 위치 충돌을 피한다. 레일 루트 Transform(0/0/1)은 기존 TransformOrigin을 받아 플레이어 기준에 배치된다. 카메라 40mm/조리개2.8은 트랙에서 재적용한다.
- 경로: 작업 당시 EllyOrbit의 채널을 엔진 평가해 3프레임마다 37개 위치를 추출했다. 스플라인의 누적 거리 비율을 Path Timing에 키로 넣어 기존 부위 도착 위치를 유지한다. 진행도는 Linear 키이며 사용자가 Curve Editor에서 바꿀 수 있다. 마커0/18/36/54/108을 유지한다. TargetOffset Z는 각 원본 시점의 수직 초점으로부터 저작했다.
- 카탈로그 기존 Elly/Torso1/Arm1/Leg1만 IdleSequence=EllyRail, bUseProfilePath=true. 기존 참조 형태는 변경하지 않았고 새 경로 문자열/동기 로딩을 런타임 코드에 추가하지 않았다. 시퀀스/액터 수명은 기존 플레이어 스폰 레지스터가 담당한다. 레일 포인터는 소유권을 연장하지 않는다.

정지 보정도 반영/빌드됨: PlayTo 포함 끝점이 목표보다 1tick 뒤에 일시정지하는 엔진 동작을 관측했다. SegmentEnd에 정확히 고정하고 유지 중 재생 재개를 막는다. 프로필 경로 해석 실패는 전체 Idle 무한 루프로 대체하지 않고 현재 구도를 유지하며 오류를 기록한다. 이전 문서의 마커만으로 자동 판정한다는 설명은 최신이 아니며 bUseProfilePath 명시 플래그가 필수다.

저작 주의: 이 엔진의 Actor 템플릿 UFUNCTION getter 호출은 None을 반환할 수 있지만 프로퍼티/서브오브젝트는 존재한다. get_editor_property로 접근한다. LevelSequenceEditorSubsystem.AddSpawnableFromClass는 해당 시퀀서가 열려 있어야 한다. 열린 프리뷰가 저장·닫힐 때 편집 전 스플라인을 템플릿에 덮을 수 있어, 최종 저작은 시퀀서 닫기→템플릿 스플라인 재설정→bSplineHasBeenEdited=true→저장 순서로 수행했다. 바인딩 태그의 실패 시도 GUID도 제거해 각 태그1개로 정리했다. 맵 미저장 변경은 없다.

증거/백업: Saved/Backups/InventoryEllyRail-20261112. DA before uasset, asset_report.json, 저작 스크립트, PIE 정지/구도 검사 JSON. 저작 스크립트는 완료 보고서가 있으면 중단하며 재실행해 사용자 편집을 덮지 않는다. 검사 스크립트는 임시 테스트 전용이며 게임 코드가 아니다. PIE 위젯은 현재 owning player로 걸러 이전 세션의 잔존 위젯을 제외한다.

범위/한계: 구도 추적은 최종 Ter 카메라 View에 적용되므로 시퀀서만 재생하면 프리뷰 카메라 자체 회전에는 적용되지 않는다. 실제 인벤토리에서 확인한다. UI ViewModel/Binding 변경 없음. 실행 시 추가 월드 검색/동기 로딩/일회성 MID 생성 없음. 구도 계산은 활성 레일 카메라 평가마다 고정 벡터·삼각함수·quaternion 연산이며 성능 수치는 측정하지 않았다. 이하 이전 구현 기록의 미빌드/미검증 상태는 03 최신 검증 결과로 대체한다.

## 이전 구현: 프로필 마커 기반 순환 구간

승인 범위는 사용자 작성 목적지를 사용한 엘리 부위 카메라, 인벤토리 소켓 연결과 필요한 Sequence 카메라 확장이다. 공유 카메라 코드의 기존 비순환 프로필·다른 모드와 원본 시퀀스는 보존했다.

`UTerSequenceCameraData::ResolveProfilePath`는 기존 IdleSequence의 첫/끝 마커가 같은 프로필 태그인 경우 순환 경로를 해석한다. 각 마커 태그가 카탈로그의 같은 IdleSequence를 참조하고, 프레임이 재생 범위 안에서 증가하며, 끝점을 제외하고 중복되지 않는지 검사한다. 일반 Idle Sequence는 기존 반복 동작이다. 새 에셋 경로/대상 객체를 코드에 고정하거나 로딩 경로를 추가하지 않았다. 기존 카탈로그가 유지하는 로드된 참조를 빌려 사용하고 활성 경로는 약한 참조로 보관한다. 기존 카탈로그/프로필의 hard reference 선언은 변경하지 않았다.

`TerCameraMode_SequencePath.cpp`에 구간 동작을 분리했다. 같은 경로 내 선택은 플레이어·카메라를 유지하고 현재 프레임에서 PlayTo(bExclusive=false)로 목표 마커에 일시정지한다. 시간 길이가 아닌 마커 순서로 최단 구간 수를 비교한다. 반 바퀴 동률은 원래 인덱스 차이의 부호를 유지해 Head→Arm은 +2, Arm→Head는 -2다. 닫힌 끝 프레임을 Head 시작 프레임으로 정규화한 뒤 판단해 경계에서의 재선택도 같은 규칙을 쓴다. Head↔Leg는 마지막 구간 정/역방향이다. 랩 경계의 동일 구도에서만 반대쪽 프레임으로 점프하며 중간 Torso/Arm에서는 정지하지 않는다.

Entry/Transition 중 같은 순환 경로의 다른 부위를 요청하면 진입을 재시작하지 않고 ActiveProfileTag만 최신으로 둔다. 진입 완료 후 해당 부위로 이동한다. 경로를 벗어나는 요청은 Head 앵커로 돌아온 후 최신 RequestContext.ProfileTag에 대한 기존 전환을 실행한다. 이동 중 재선택은 기존 보류 요청을 취소/대체한다. StopPlayback/Destroy/Deactivation에서 활성 경로와 보류 상태를 정리한다. 인벤토리 전체 닫기는 기존 카메라 스택 종료 정책을 유지한다. 대상 이동 오프셋·원점은 기존 구현을 그대로 쓴다.

소켓 변경은 성공한 SelectSlot 이후 `SelectModuleSocket`에서 MenuOwner의 기존 SetInventoryCameraProfile을 호출한다. `SocketCameraProfiles`는 BP 편집 Map이고 새 native 기본값 3개는 장비 부위 태그 → 기존 native 카메라 Torso1/Arm1/Leg1 태그다. 미지정/Head는 기존 EllyCameraProfile. 카탈로그에는 Elly와 이 3개 프로필의 IdleSequence=EllyOrbit, EntrySequence=기존 EnterElly를 저장했다. 기존 모듈 전환은 경로 앵커 태그를 통해 재사용한다. ViewModel·View Binding과 WBP 그래프는 수정하지 않았다.

### 저작과 정적 확인

새 SC_UI_Inventory_EllyOrbit은 EnterElly를 복제해 카메라/렌즈 트랙만 유지하고 캐릭터 트랙을 제거했다. 카메라 컷 범위도 새 길이까지 늘렸다. 원본 최종 촬영 값은 Head (170,55,100)/Pitch -12/Yaw205, Torso (170,55,64)/-12/205, Arm (52,140,25)/-10/246, Leg (-25,200,-15)/-13/277이다. CameraComponent 상대 변환 트랙은 없고 CineCameraActor CDO 컴포넌트 상대 변환 0을 확인했다. 렌즈는 기존 Head의 40mm 설정을 유지한다.

원형 위치는 반경/각도/높이를 단조 Hermite로 저작하고 3프레임 간격의 Cubic User 키로 저장했다. 마커는 0/18/36/54/108, 30fps, 마지막 Yaw565. 엔진 채널의 탄젠트는 tick 단위임을 실제 평가로 확인해 24000 tick/s를 반영했다. Quaternion Interpolation=false. 109개 평가 샘플의 각도 단조 증가, 목적지 값, 위치·회전 루프 일치, 원본 키 보존을 확인했다.

추가 Tick/타이머/동기 로딩/카메라 객체 생성은 없다. 마커 해석·배열/집합 작업은 요청 변경과 진입 완료 시에만 수행한다. 기존 카메라 업데이트에서는 종료·랩 보류 상태만 검사한다. 런타임 속도감·급전환은 측정/실행하지 않았다. 증거·백업: Saved/Backups/InventoryEllyOrbit-20261112의 DA 백업, source_keys_before.json, orbit_plan.json, asset_verification.json 및 저작 스크립트. 재실행은 새 시퀀스의 후속 사용자 편집을 덮어쓰므로 임의 재실행하지 않는다.

빌드/UHT/자동 테스트/PIE/실제 시퀀스 재생은 미실행. 새 C++ 속성은 빌드 후 에디터에서 확인해야 한다. 현재 BP Follow Target Location=true는 직접 확인했으며 아래 과거의 미설정 상태는 최신 사실이 아니다.

이하 2026-11-11은 이전 구현 기록이다.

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
