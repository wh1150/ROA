# 인벤토리 모듈 페이즈 — 진행도

작성: 2026-10-21

## P1 기획/기존 상태 확인 — 완료

- 사용자 확인: 두 위치 아이콘의 동일 페이즈 선택, 3개 화면 전환.
- 후속 사용자 수정: 전신샷 무선택, 활성 대상만 해칭, 리드라인 연결 수정.
- 기존 BP EventGraph가 비어 있고 하단 세 Image만 배치되어 있음을 라이브 에디터에서 확인.
- 기존 코너 HUD/InventoryPlayer/장비 표시/스겟 소유자 경로 확인.
- Git feat/Inventory-ui, 원격 추적 대비 ahead 1 / behind 11. fetch/merge/commit/push 없음.
- 기존 미커밋 BP, 맵, 카메라, 아이콘 MI/텍스처 보존. 변경 전 백업 생성.

## P2 C++ 기능 — 구현 완료, 최종 빌드 성공

- 별도 ModuleLink 위젯, BP 속성/클릭 델리게이트, 월드 대상 추적, 리드라인, 시계방향 코너 생성.
- PlayerWidget의 공통 선택 상태, 초기화/중복 선택 방어/순환 API.
- None 초기 상태와 OnSelectionChanged 이벤트.
- Tick/Paint 좌표 혼용을 제거한 좌표 변환.
- 반복 배열 할당 제거, 완료 시간 고정, 변경 때만 Paint 무효화.
- `Saved/Logs/InventoryPhases-build.log`: TerGameEditor Win64 Development Succeeded.
  기존 Narsha 플러그인 의존성 경고는 별도 문제로 이번 범위에서 변경하지 않았다.

## P3 BP 제작/연결 — 구현·컴파일 검증 완료

- 새 WBP_InventoryModuleLink 제작과 독립 인스턴스 3개 배치.
- 두 위치의 클릭 및 좌우 버튼을 공통 선택 API에 연결.
- 세 모듈 페이지는 기존 표시 템플릿을 재사용하고 별도 Overview 페이지 추가.
- 초기/선택 변경 때 MID Selected 적용, 메뉴 재진입/Back 연결 완료.
- 링크/플레이어/스크린 세 BP 모두 컴파일 UpToDate, 오류 0 및 강제 저장 완료.

## P4 검증/최종 디버깅 — 이번 UI 범위 검증 완료

- 초기 화면 캡처에서 선/코너가 창 원점만큼 밀리고 MI 기본 Selected=1이 남는 문제를 확인.
- 원인 추적 후 C++ 좌표/상태 수정 완료.
- 캐릭터 CharacterMesh0는 숨긴 애니메이션 드라이버였고 실제 표시는 PresentationMesh 태그의
  SchoolGirlBody였다. 기존 TerPresentationMesh::FindWithSocket 경로로 수정했다.
- 마지막 cpp 수정은 Live Coding Success 및 patch 적용 성공 로그로 확인했다.
- 새 PIE에서 전신샷 Current/Initial=None, 모든 상단·하단 MID Selected=0 확인.
- 실제 두 위치 Button.OnClicked 델리게이트를 통해 3개 페이즈 각각 선택 검증.
- 빠른 Character→Suget→Weapon 전환, 동일 대상 중복 클릭, 좌우 순환의 상태/활성 페이지/
  여섯 아이콘 MID 값을 assert로 확인. 선택 대상의 두 MID만 1, 나머지 0.
- BP 오버라이드를 포함하는 call_method(RequestInventoryBack)로 선택→None 복귀 확인.
  Python의 베이스 타입 request_inventory_back 직접 호출은 네이티브 기본 구현으로 진입하므로
  BP Back 테스트에는 사용하지 않는다. 앞선 테스트 실패는 이 호출 경로 차이였으며 BP 분기 오류가 아니다.
- 정상 닫기 뒤 다시 열었을 때 None/무해칭으로 초기화됨을 확인.
- SHOWUI ScreenShot00048: 창 원점 밀림 제거·무선택/흰 아이콘 확인.
- SHOWUI ScreenShot00050: 표시 메시 수정 후 캐릭터/실제 무기의 리드라인이 해당 아이콘에
  연결되고, Suget 선택 시 상단/하단 스겟 아이콘만 해칭되는 것을 시각 확인.
- 테스트용 Python은 Saved/TEST_InventoryPhases_verify.py에 보관한다.
- 사용자의 직접 조작 중인 PIE는 마지막 시각 확인 후 유지했다.
- HUDTest에는 ActiveSuget뿐 아니라 스겟 Actor 자체가 없음. 부재 시 선 숨김은 의도된 동작이다.
- 패키징 실행, 실제 스겟 인스턴스가 있는 맵, 분할화면은 아직 검증하지 않았다.
- 실제 모듈 장착/분류 데이터 공급은 이번 UI 연결에서 추가하지 않았다.
- 기존 메시지 라우터/GAS/장착 데이터는 변경하지 않았다. 관련 없는 texture streaming 경고는 수정하지 않았다.

## 2026-10-22 — 링크 애니메이션 설정 확장

- 요구: 전체 시작 대기, 아이콘 블링크 생성, 연출별 커브, BP 위치 보정.
- 구현 완료: RevealStartDelay, LeaderGrowthCurve, CornerGrowthCurve, IconDelay,
  IconBlinkDuration/Curve/Count, IconAndCornerOffset.
- 구현 완료: 아이콘 불투명도와 선택 해칭 분리, 연출별 종료 시간 독립, 완료값 정착,
  재생 초기화, 대기 중 투영 생략 및 변경된 불투명도만 적용.
- C++ 빌드 검증 완료: InventoryLinkAnimation-build.log, Win64 Development Succeeded.
- BP 연결 완료: 링크 BP RefreshLinkPlacement와 PreConstruct를 연결했다.
  링크/플레이어/스크린 모두 UpToDate, 오류 0, 저장 완료.
- 실제 Slate Tick 651개 샘플 검증 통과: 전체 대기 동안 알파 0, 기본 3회 점멸,
  완료 후 알파 1 유지, Replay 시 즉시 0, 별도 CurveFloat 지정 시 기본 점멸 대신 커브 적용.
- 리드라인/코너/아이콘 CurveFloat 슬롯 모두 런타임 대입을 확인했고, 알파 0 커브를 사용해
  블링크 중 0 출력과 종료 시 1 정착을 검증했다. 임시 CurveFloat는 런타임 소유 TEST 객체이며 에셋 저장 없음.
- 아이콘이 코너보다 늦게 끝나는 테스트에서 종료 시 부동소수점 뺄셈 오차로 알파 0에 머무는
  문제를 발견했다. 종료 경계 비교에 작은 허용 오차를 적용하고 재검증을 통과했다.
  최종 cpp 수정은 Live Coding Success 및 patch 적용 성공으로 검증했다.
- 기존 두 위치 클릭/상호배타 해칭/빠른 선택/좌우 순환/Back→None 회귀 검증 통과.
- IconAndCornerOffset=(120,0) → BP RefreshLinkPlacement 후 실제 RenderTranslation=(120,0) 확인.
  ScreenShot00051에서 캐릭터 아이콘/코너가 함께 오른쪽으로 이동하고 리드라인 끝점이 따라가며
  월드 시작점은 대상에 유지되는 것을 시각 확인했다. 검증용 변경은 원래 값으로 복원했다.
- 검증 스크립트: Saved/TEST_inventory_link_animation.py.
  결과: Saved/TEST_InventoryLinkAnimation_results.json.
- 완료 후 Tick에는 움직이는 대상의 현재 투영만 유지하며, 완료한 아이콘 setter는 반복하지 않는다.
  실제 CPU/GPU 시간 개선은 측정하지 않았다. 패키징은 이번 확장에서 검증하지 않았다.
- 사용자 편집 중이던 링크 BP를 먼저 저장하고 Saved/Backups/InventoryLinkAnimation-*에 백업했다.

## 2026-10-22 — 도킹/소켓 목록/공용 인디케이터

- 기획 확정: 선택 링크만 유지, 블링크 후 Overlay 원점으로 1.2배 이동, Back 보간 복귀.
- 배열 기본값: 엘리 5/무기 4/스겟 4, 추가칸은 1/1/0. 스겟도 같은 설정 구조다.
- C++ 상태/표시 데이터/중복 선택·복귀 중 요청 처리 구현 완료.
- BP 소켓 행/추가칸/세로 목록/도킹 Transform 및 가시성 연결 완료.
- 인디케이터를 호스트의 단일 위젯으로 변경하고 BP 보간 및 페이즈 변경 초기화 구현 완료.
- 위젯 BP 네 개 모두 컴파일 UpToDate, 오류 0 확인 및 저장.
- 초기 PIE에서 5/4/4 배열, 무기 4행과 추가칸 1개씩, 도킹 배율 1.2를 확인했다.
- 최종 C++ 빌드 성공: `Saved/Logs/InventoryModuleDock-build.log`, Win64 Development, 32.54초.
- 실제 Slate Tick과 BP 리스트 클릭 델리게이트를 사용하는 PIE 검증 10항목 통과.
  인디케이터는 Y=6에서 Y=234로 이동하며 중간 위치도 샘플로 검증했다.
  스겟→무기 전환 후 이전 표시 없음, 추가칸 0/1개, 행 4/4/5개, 단일 선택 초기화,
  중복 선택 시 데이터 유지, Back 연타 중 메뉴 유지, 원위치/1배 복원, 최종 Overview를 확인했다.
- 디버깅: UUserWidget 이벤트는 ReceiveTick이 아니라 Tick이다. 실제 엔진 호출 경로로 수정했다.
  이전 행 SelectionMark의 Hidden 변경은 JSON 문자열 전달과 강제 에셋 저장 후 새 PIE에서 확인했다.
- 검증 스크립트: `Saved/TEST_InventoryModuleDock.py`.
  결과/프레임 샘플: `Saved/TEST_InventoryModuleDock_results.json` (success=true).
- 갱신 비용 검토: 목록 데이터는 페이즈 변경 때만 생성, 행 위치 탐색은 선택 이벤트 때만 수행,
  인디케이터 이동은 완료 후 중단한다. 월드 시간 0에서는 보간 setter 경로도 생략한다.
  CPU/GPU 시간 비교 측정은 하지 않았다.
- 실제 장착 데이터 연결, 패키징 실행, 창/DPI 변경 중 도킹 위치 추종은 미검증이다.
- `Saved/Screenshots/WindowsEditor/ScreenShot00053.png`: 무기 III 선택 화면에서
  공용 인디케이터 하나, I~IV 목록 및 추가칸, 확대된 선택 아이콘, 리드라인/코너 숨김을 시각 확인했다.

## 2026-10-22 — 원격 인벤토리 통합과 develop 리베이스

- 사용자 승인: 원격 feat/Inventory-ui의 장비/아이템/ViewModel 변경도 포함하여 origin/develop 위로 리베이스.
- 기준 develop: `2fcb4156`. 17개 로컬/원격 기능 커밋 적용 완료.
- 전투 충돌: develop의 고정 약/강/버스트 프리셋, 카타나 가드, 차지/후속 공격을 유지.
  장비 슬롯 식별만 FTerEquipmentSlot/GameplayTag로 통합했다.
- 저장 시스템의 에셋 수집/상주 검증과 원격의 소모품 런타임 상태/마이그레이션을 모두 보존했다.
- M_TileBlock은 develop의 아머 게이지 버전을 보존했다. 이동된 스겟 바이저의 옛 경로는 복원하지 않았다.
- 사용자 승인: 두 무기 ItemDefinition과 HUDTest는 develop 에셋 유지 후 필요한 설정만 이식.
  두 무기의 Equippable.SlotType에 Katana/GreatSword 태그를 설정했고, PS_Character의
  DefaultRechargeableItemDefinition에 DA_Elixir만 이식했다. 기존 프레젠테이션 설정은 보존했다.
- HUDTest는 이미 B_HUDTestExperience, BP_MainGameMode_1, PC_Character를 사용하고 있었다.
  PauseMenu → Extension → InventoryScreen 진입이 정상이라 맵 변경 없이 develop 버전을 유지했다.
- 링크 WeaponSlot을 FTerEquipmentSlot으로 통합하고 이동된 Suget/TerSuget.h 경로를 사용한다.
- 통합 빌드 성공: Saved/Logs/InventoryRebase-build.log (Win64 Development, 29.81초).
- BP 다섯 개 컴파일 UpToDate/오류 0. PIE 인벤토리 회귀 검증 10항목 모두 재통과.
- AttackMotionPresetIsolation, BurstWeaponHitValues, ChargeSettingsIsolation 자동화 테스트 각각 성공.
- 실제 PIE에서 두 무기 슬롯의 ItemInstance 장착, DA_Elixir 1개 지급을 확인했다.
- 기존 InventoryScreen의 CommonUI action 미지정 로그는 남아 있다. 메뉴 진입/Back 검증은 통과했으며
  요청 범위 밖 입력 에셋 설정은 변경하지 않았다. 패키징 실행은 이번 통합에서 검증하지 않았다.
