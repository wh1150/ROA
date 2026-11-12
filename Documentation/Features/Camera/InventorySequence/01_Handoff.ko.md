# 인벤토리 시퀀스 시작·끝 위치 정리

기준: `develop` / `649007e8a` + 기존 미커밋 변경 포함. 갱신: 2026-11-11 KST.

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
