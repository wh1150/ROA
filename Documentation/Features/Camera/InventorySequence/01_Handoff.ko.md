## 2026-11-13 · Head–Arm / Torso–Leg 직접 전환

기준: develop / d1ec829fa + 미커밋 변경.

검증 완료: TerGameEditor 빌드 성공, 카탈로그 VALID/오류0/경고0. PIE에서 Head→Arm 정방향, Arm→Head 역방향, Torso→Leg 정방향, Leg→Torso 역방향의 해당 시퀀스 재생 및 도착 후 HeadToLeg 정지 유지가 모두 기록됐다. 대조군 Head→Torso도 기존 경로로 재생/정지했다. 근거는 Saved/Backups/InventoryDirectPairs-20261113/runtime.json이며 에디터 Python에서 최신 결과 5개 모두 played/settled=true를 조회했다. 재생 도중 방향 반전 분기는 정적 검토했으며 별도 실행 표본은 없다. 테스트 PIE 종료, 에디터 유지.

Head→Arm은 SC_UI_Inventory_HeadToArm 정방향, Arm→Head는 동일 시퀀스 역방향이다. Torso→Leg는 SC_UI_Inventory_TorsoToLeg 정방향, Leg→Torso는 역방향이다. 기존 소켓 선택 UI와 태그를 사용한다. DA_UISequenceCamera의 Transitions 4개를 추가했고 나머지 18개는 보존했다. 시퀀스 원본 키/커브/범위는 변경하지 않았다. 테스트: 머리↔팔, 가슴↔다리를 선택하여 해당 경로와 끝점 정지, 재생 도중 반대 소켓 선택을 확인한다.

# 인벤토리 시퀀스와 엘리 부위 카메라

기준: `develop` / `6722f3dfa` + 기존 미커밋 변경 포함. 갱신: 2026-11-12 KST.

## 최신 작업 · 전신샷과 부위 직접 전환

기준은 `develop` / `6722f3dfa`와 미커밋 변경이며, 2026-11-12 KST에 갱신했다. 사용자가 요청한 전신샷과 엘리 소켓 사이의 진입·복귀를 수정했다.

전신샷에서 엘리 모듈링크를 호버하고 가슴·팔·다리를 누르면 각각 EnterTorso·EnterArm·EnterLeg로 진입한다. 머리나 엘리 모듈링크 본체를 누르면 EnterElly로 진입한다. 상세 화면에서 Esc를 누르면 현재 부위의 Enter가 역재생된다. 상세 화면 안의 소켓 이동은 HeadToLeg의 부위 마커를 사용한다.

`/Game/Ter/Camera/UI/DA_UISequenceCamera`에 부위별 Entry Sequence와 Overview 양방향 전환을 저장했다. 진입 시퀀스의 끝과 HeadToLeg 마커 자세가 달라서 현재 카탈로그의 Fallback Blend Time으로 짧게 연결한다. 필수 BP·WBP 할당은 없다.

Rider에서 TerGameEditor를 빌드하고 재시작한 뒤 전신샷 → 가슴 → Esc, 전신샷 → 다리 → Esc를 확인한다. 이어서 다리로 들어간 뒤 팔로 바꾸고 Esc를 눌러 EnterArm이 역재생되는지 확인한다. 에셋 데이터 검증은 통과했다. 이번 변경의 빌드와 PIE는 미실행이다.

## 현재 연결: HeadToLeg 소켓 카메라

기준은 `develop` / `6722f3dfa`와 미커밋 변경이며, 2026-11-12 KST에 갱신했다. 사용자가 작성한 HeadToLeg를 기존 소켓 카메라에 연결하는 범위에서 시퀀스 마커와 카메라 카탈로그를 수정했다.

`/Game/Ter/Camera/UI/InventorySequence/SC_UI_Inventory_HeadToLeg`를 열면 Head 0, Torso 21, Arm 42, Leg 63, Head 복귀 84프레임이 기존 프로필 태그로 표시된다. `/Game/Ter/Camera/UI/DA_UISequenceCamera`의 Elly·Torso1·Arm1·Leg1에 같은 시퀀스를 Idle Sequence로 지정하고 Use Profile Path를 켰다. 별도 HeadToArm 없이 기존 경로 규칙대로 중간 마커를 통과한다.

인벤토리 → 엘리에서 네 소켓을 순서대로 누르고, Head → Arm과 Arm → Head를 직접 선택해 각각 42와 0프레임에서 멈추는지 확인한다. Leg → Head와 Head → Leg에서 84프레임과 0프레임의 연결도 확인한다. 사용자 작성 촬영 키는 유지했으며 84프레임을 포함하도록 재생 범위와 관련 섹션의 배타적 끝을 85로 지정했다. 추가 BP·WBP 할당은 필요 없다. 두 에셋의 에디터 데이터 검증은 통과했다. 이번 연결의 PIE는 미실행이다.

이하 내용은 이전 레일과 Orbit 작업 기록이다.

## 현재 작업: 엘리 레일과 왼쪽 1/3 추적

사용자 승인 범위: InventorySequence 폴더에 새 경로 시퀀스를 만들고 카메라를 경로에 연결한다. SchoolGirl + Offset을 화면 왼쪽 1/3에 두고 Influence로 추적 회전 강도를 조절한다. 기존 부위 정지/역방향 이동을 유지하며 필요한 빌드·재시작·PIE 검증도 승인받았다.

새 에셋은 `/Game/Ter/Camera/UI/InventorySequence/SC_UI_Inventory_EllyRail`이다. 레일 37개 제어점, 카메라 Path 트랙, 부위별 TargetOffset, TargetScreenPosition=(0.333333, 0.5), Influence=1 트랙을 저장했다. 기존 EllyOrbit 및 원본 Enter 시퀀스는 보존했다. `/Game/Ter/Camera/UI/DA_UISequenceCamera`의 Elly/Torso1/Arm1/Leg1 네 프로필은 Use Profile Path=true, Idle Sequence=EllyRail로 연결했다. 기존 Entry/Exit/다른 프로필/모듈 전환은 보존했다.

### 수정하는 곳

1. EllyRail을 열고 **Elly Rail - Path / Framing**을 선택한다. 부모 클래스는 `ATerSequenceCameraRail`이며, RailSplineComponent의 스플라인 제어점을 편집해 경로를 바꾼다. 카메라는 엔진의 Path 제약으로 스플라인에 연결된다. 런타임 레벨에 레일 액터를 수동 배치할 필요가 없다.
2. 카메라의 **Path** 트랙은 경로상의 진행도 0~1이다. 키 시간·커브로 이동 속도와 감속을 조절한다. 위치는 레일이 담당하고 카메라 Transform은 회전만 담당한다. 카메라 위치 키를 중복 추가하지 않는다.
3. 레일의 **TargetOffset**은 대상 로컬 공간 cm 단위다. Z 키는 기존 부위별 세로 초점을 바탕으로 Head 약62.31 / Torso26.31 / Arm-1.28 / Leg-61.53이다. 화면상 세로 초점이 다르면 이 값을 조절한다.
4. **TargetScreenPosition**은 정규화 화면 좌표다. 왼쪽 위(0,0), 오른쪽 아래(1,1). 가로 0.333333이 요청한 왼쪽 1/3이다.
5. **Influence** 0은 원래 시퀀스 회전, 1은 지정 화면 구도를 완전히 추적한다. 중간 값과 커브 키도 사용할 수 있다. 이 트랙에 키/기본값이 있으므로 재생 시 Details 값보다 트랙이 우선한다.
6. 부위 마커는 표시 프레임 0/18/36/54/108, 마지막은 Head 반복이다. 키 시간을 옮기면 해당 프로필 마커도 함께 옮긴다. 시작·끝 레일 위치와 Offset/화면 좌표/추적 강도는 같게 유지한다.

추적 대상은 인벤토리의 기존 카메라 요청이 전달하는 플레이어다. SchoolGirl 이름 검색이나 레벨 액터 경로 하드코딩이 없다. BP/WBP/ViewModel/View Binding 추가 설정은 필요 없다. 기존 BP_UISequenceCamera의 Follow Target Location=true를 사용한다.

구도 보정은 Ter 카메라 스택의 최종 촬영 결과에 적용한다. **시퀀서 단독 프리뷰는 레일/원래 회전을 보여주며, SchoolGirl 추적·Influence의 최종 화면은 인벤토리 PIE에서 확인한다.** 화면을 덮는 UI나 메시 포즈의 움직임까지 정규화 좌표로 보장한다는 의미는 아니다. TargetOffset 기준점이 해당 좌표에 오도록 회전한다.

새 클래스와 카메라 모드는 TerGameEditor 빌드에 성공했다. PIE에서 네 부위의 정확한 도착·정지 유지, Head↔Leg/Head↔Arm, 빠른 재선택 검사에 모두 통과했다. 엔진 월드 투영으로 추적 기준점의 가로 좌표 약0.33287을 확인했다. 상세 최신 검증 및 남은 한계는 03_Progress를 기준으로 한다.

사용자는 인벤토리→엘리→각 부위를 선택해 초점을 확인한 뒤, 레일/Path 커브/Offset/Influence를 조정하고 PIE에서 반복 확인하면 된다. 에디터는 새 코드를 로드한 상태다. 아래는 이전 Orbit 구현 당시 기록이며 당시의 미빌드·미검증 문장은 현재 상태가 아니다.

## 이전 작업: 엘리 부위 순환 카메라

사용자가 승인한 Head → Torso → Arm → Leg → Head 순환 경로와 역방향 재생을 구현했다. 원본 EnterElly/EnterTorso/EnterArm/EnterLeg의 키·커브는 변경하지 않고, 최종 카메라 위치·회전을 새 `/Game/Ter/Camera/UI/InventorySequence/SC_UI_Inventory_EllyOrbit`에 옮겼다. Head와 Torso의 원본 수평 위치가 같으므로 그 구간은 주로 하강한다. 나머지 구간은 시계방향이며, Leg → Head는 크게 회전하며 상승한다.

30fps 기준 마커는 Head 0, Torso 18, Arm 36, Leg 54, Head 반복 108이다. Head → Arm은 Torso를 통과하며 정방향, Arm → Head는 같은 구간 역방향이다. Head → Leg는 마지막 구간을 역재생한다. 중간 부위에서 멈추지 않으며 목표 부위에서만 일시정지한다. 선택을 빠르게 바꿔도 현재 재생 위치를 기준으로 경로 방향을 다시 정한다. 다른 모듈/전신샷으로 나가면 Head로 돌아온 후 기존 전환을 이어간다.

### 조정 위치

- 이동 경로·키·커브·구간 길이: 새 EllyOrbit 시퀀스. 마커는 카메라 프로필 태그 이름이며 키를 옮길 때 도착 마커도 함께 옮긴다. 첫/끝 구도는 물리적으로 같아야 하고 마지막 Yaw는 첫 Yaw + 360도다. Quaternion Interpolation은 끈다.
- 프로필 연결: `/Game/Ter/Camera/UI/DA_UISequenceCamera`. 기존 Elly와 Torso1/Arm1/Leg1 프로필의 Idle Sequence에 EllyOrbit을 저장했다. 동일 프로필 이름 마커로 닫힌 시퀀스는 반복 대신 구간 이동으로 사용한다.
- 소켓별 태그: `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryWidget` (부모 UTerInventoryPlayerWidget)의 Class Defaults → Inventory / Camera → Socket Camera Profiles. 새 C++ 기본값은 Torso/Arm/Leg 슬롯을 각 Torso1/Arm1/Leg1 태그에 연결한다. Head와 미지정 부위는 기존 Elly Camera Profile을 쓴다. 새 속성이므로 사용자 빌드 후 편집할 수 있으며 이번 에디터에서는 새 Map 값을 직접 읽거나 저장하지 않았다.
- 기존 BP_UISequenceCamera의 Follow Target Location=true를 현재 에디터에서 확인했다. 플레이어 위치 추적을 그대로 사용한다. 기존 ViewModel 생성/할당과 View Binding은 변경하지 않아 추가 연결이 없다.

### 사용자 확인 순서

1. Rider에서 TerGameEditor를 빌드하고 에디터를 재시작한다. 새 시퀀스와 카탈로그 연결은 저장했으므로 필수 수동 에셋 할당은 없다.
2. 인벤토리 → 엘리 → Head/Torso/Arm/Leg 순서와 역순으로 선택한다. 도착 구도, 회전 방향, 중간 정지 여부를 확인한다.
3. Head ↔ Arm, Head ↔ Leg 직접 선택과 이동 중 빠른 재선택을 확인한다. Head → Arm은 Torso 경유, Head → Leg는 반시계방향 하강이어야 한다.
4. Leg/Arm에서 무기·스겟·전신샷 복귀 및 인벤토리 닫기/재진입, 이동한 플레이어 위치에서도 중심과 입력 복구를 확인한다.

에셋 채널 평가로 109프레임의 시계방향 위치 변화, 네 도착 키, 루프 시작/끝 위치·방향을 확인했다. C++ 정적 검토와 공백 검사 완료. 빌드·자동 테스트·PIE·실제 카메라 재생은 미실행이므로 영상의 속도감과 런타임 전환은 사용자 확인이 필요하다.

이하 2026-11-11 내용은 이전 작업 기록이다. 당시의 BP 미설정·연결 차단 상태는 현재 상태가 아니며 최신 상태는 위 내용을 따른다.

## 2026-11-11 추가: 이동 중 진입 시 중심 위치 추적

기준: develop / 649007e8a + 미커밋 변경. 사용자 요청 범위는 인벤토리 진입·전환 시 엘리의 위치 변화에 따른 촬영 중심 추적이다.

기존 코드는 시퀀스 진입 시 대상 위치를 한 번 캡처했다. 이제 활성 세션에서 대상의 현재 월드 위치와 캡처 위치의 차이를 촬영 결과에 적용한다. 시퀀스 재생 완료 후 유지 화면과 모듈 간 내부 보간 출발점에도 같은 이동량을 반영한다. 회전 기준과 시퀀스 키·커브는 변경하지 않았다.

**현재는 C++ 구현만 반영했다. 빌드 및 인벤토리 BP 설정이 남아 있어 실행 중 수정이 적용된 상태가 아니다.** 공유 Sequence 모드의 다른 사용처를 보존하기 위해 새 Follow Target Location 기본값은 false다.

사용자가 할 작업:

1. 에디터를 종료한 상태에서 Rider의 TerGameEditor / Development Editor / Win64로 빌드하고 에디터를 다시 연다.
2. `/Game/Ter/Camera/UI/BP_UISequenceCamera` (부모: UTerCameraMode_Sequence) → Class Defaults → Sequence Camera → **Follow Target Location = true** 설정 후 컴파일·저장한다. 다른 카메라 BP는 변경할 필요가 없다.
3. 기존 `/Game/Ter/UI/FrontEnd/Inventory/WBP_InventoryScreen`의 Inventory Camera Mode는 BP_UISequenceCamera를 유지한다. Sequence Data / DA_UISequenceCamera, 프로필과 ViewModel·View Binding에는 추가 변경이 없다.
4. 정지·걷기·달리기 상태에서 인벤토리를 여러 번 열고, 서로 다른 월드 위치와 방향에서 반복한다. 엘리 이동 중에도 전신샷 및 엘리·무기·버스트·스겟 전환의 촬영 중심이 엘리를 따라가는지 확인한다. 재생 완료 후 유지 화면, 닫기·재진입에서도 이전 이동량이 누적되지 않아야 한다.

빌드·PIE·실행 테스트는 미실행이다. 현재 MCP 에디터 연결이 거부되어 BP 속성은 도구로 할당하지 않았다. 파일 diff 및 호출·수명 흐름의 정적 검토만 수행했다. 시각적인 메시/포즈 이동만 있고 액터 위치는 변하지 않는 경우는 이번 액터 위치 추적의 대상이 아니다.

사용자가 수정한 진입 시퀀스의 최종 화면을 유지하면서 전환 시퀀스의 시작·종료 촬영 자세를 맞췄다. 사용자가 승인한 기준은 카메라 액터 좌표 자체가 아니라 CameraComponent 오프셋을 포함한 실제 촬영 위치·방향이다.

## 반영 내용

대상 폴더: `/Game/Ter/Camera/UI/InventorySequence`.

- `SC_UI_Inventory_EnterWeapon`: 시작을 전신샷 최종 촬영 자세에 맞춤. 무기 최종 화면은 유지.
- `SC_UI_Inventory_EllyToSuget`: 엘리 최종 화면에서 시작하여 스겟 최종 화면에서 종료.
- `SC_UI_Inventory_EllyToWeapon`: 엘리 최종 화면에서 시작하여 무기 최종 화면에서 종료.
- `SC_UI_Inventory_SugetToWeapon`: 스겟 최종 화면에서 시작하여 무기 최종 화면에서 종료.

전신샷·엘리·스겟 진입 시퀀스는 수정하지 않았다. 중간 키, 키 시간 및 서브프레임, 보간 모드, 탄젠트·가중치, 렌즈 트랙, 컴포넌트 오프셋은 유지했다. 시작·끝 값이 바뀌므로 그에 연결되는 구간의 공간상 경로는 보정된 끝점을 따른다. 이동 경로나 커브를 새로 설계하지 않았다.

## 사용자 확인

추가 BP/WBP 참조 할당이나 View Binding 설정은 없다. 시퀀스 네 개를 저장했으며 C++ 변경은 없다. 빌드·PIE는 실행하지 않았다.

인벤토리 진입 → 엘리 → 스겟 → 무기 → 엘리 순서와 반대 방향을 확인한다. 각 화면에서 잠시 멈췄다가 전환해 출발 순간이나 도착 직후 화면이 점프하지 않는지, 전신샷으로 복귀할 때 동일한 화면으로 돌아오는지 확인한다. 버스트가 무기 카메라를 사용하는 기존 흐름도 함께 확인한다.

정적 데이터 검사에서 연결 9곳의 위치 오차는 0.001cm 미만, 방향 오차는 0.001도 미만이다. 이는 실제 플레이 확인 결과가 아니다. 수정 전 디스크 에셋 백업과 메모리의 키·기본값 기록은 `Saved/Backups/InventorySequenceEndpoints-20261111`, `Saved/InventorySequenceEndpointsBefore.json`, `Saved/InventorySequenceDefaultsBefore.json`에 있다.
