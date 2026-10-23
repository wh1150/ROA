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

## 2026-10-22 — 뎁스 복귀 표시 복원과 확대 배율

- 사용자 확인: 카메라가 아니라 나머지 아이콘/리드라인의 재등장이 늦다.
- 원인: 복귀 보간 후 SetDecorationsVisible(true)가 ReplayReveal을 다시 시작했다.
- 수정: 가시성 복원에서 Replay 호출 제거. 기존 진행도를 유지하므로 시작 대기/생성 연출을 반복하지 않는다.
- BP DockedIconScale 1.2 → 1.6. C++ 기본값과 레이아웃 구조는 변경하지 않았다.
- Live Coding Success/patch 적용 성공 확인. BP 값 1.6 저장 및 새 런타임 인스턴스 확인.
- PIE 회귀 11항목 통과: 세 페이즈의 1.6배 도착, 선택 인디케이터 이동/단일 표시,
  Back 연타 방어, 원위치/1배 복원, 중복 선택 방어 포함.
- 복귀 완료 직후 프레임들의 세 PhaseIcon 불투명도가 모두 1임을 확인했다.
  시작 대기 재진입으로 알파가 0으로 내려가는 경로가 제거됐다.
- 결과/프레임 기록: Saved/TEST_InventoryDockRestore_results.json (success=true).
  추가 Tick·타이머·수집·캐시 없이 기존 가시성 전환의 재시작 호출만 제거했다.

## 2026-10-22 — 사용자 저작 소켓 목록 Open/Close 연결

- WBP_InventoryPlayerWidget의 기존 WGA_ModuleSocket_Open/Close를 BP 이벤트 그래프에 연결했다.
  각 약 0.5초의 트랙/키와 위젯 계층은 변경하지 않았다.
- 도킹 완료 시 Open, 뒤로가기 시 Close. Close 완료 후 목록을 Collapsed로 전환한다.
- 반복 DockUpdated에 의한 재시작을 방지하고 Open 중 Back은 Open을 중단한 뒤 Close를 실행한다.
  재진입한 목록은 이전 Close 완료 이벤트가 숨기지 않도록 현재 요청 상태를 검사한다.
- 목록 데이터를 Open 전환에서 갱신하여 Returning 종료 시 닫힘 연출이 잘리지 않도록 했다.
- BP 컴파일 UpToDate/오류 0 및 저장 확인. PIE 실시간 프레임 검증 8항목 성공:
  무기 4행 Open, 중복 갱신 방어, Open 중 Back, Return 이후 Close 중 데이터 유지,
  Close 완료 Collapsed, 엘리 5행 재진입, Open 정상 완료, 두 번째 Close 완료.
- 결과: Saved/TEST_SocketListAnimations_results.json (success=true).
  추가 Tick/타이머 없이 이벤트 전환만 사용한다. 패키징 검증과 성능 시간 측정은 하지 않았다.

## 2026-10-22 — 복귀 시 리드라인·코너 재생성과 대기

- 요청: 아이콘 복귀 지연 없이 타겟부터 리드라인을 다시 연결하고 코너스캔도 재생한다.
- 아이콘 RevealElapsed와 별도인 DecorationElapsed로 선·코너 진행을 분리했다.
  false→true 표시 전환에서만 재시작하며 반복 true는 재시작하지 않는다.
- BP `Module Link / Animation / Timing / Decoration Replay Delay` 추가, 기본 0.15초.
  기존 Leader/Corner 시간·커브를 사용한다. ReplayReveal은 초기 진입의 전체 연출을 유지한다.
- 숨김 중 장식 진행을 중단하고 완료 후 시간은 고정한다. 새 타이머·배열·레이아웃 변경은 없다.
- Live Coding 패치 적용 성공 로그 이후 에디터가 종료되어 실제 화면 검증은 미완료다.
  로그에는 이전 PIE 행 위젯의 PersistentFrame 무효 객체 참조 ensure가 기록되어 있다.
  에디터 종료 원인을 이번 변경으로 확정하지 않는다. 패키징 검증은 수행하지 않았다.
- 일반 TerGameEditor Win64 Development 빌드 성공(39.79초), diff 공백 검사 통과.
  빌드 로그: Saved/Logs/InventoryDecorationReplay-build.log. 새 속성의 Details/PIE 확인은 남아 있다.

## 2026-10-22 — Module Link 아이콘 X/Y 배율 (연결 검증 미완료)

- WBP_InventoryModuleLink에 편집 가능한 Vector2D IconScale(1,1) 및 PhaseIcon SetRenderScale 추가.
  카테고리 Module Link|Appearance|Icon 설정, BP 컴파일 오류 0/저장 확인.
- 실제 적용 검증에서 Scale이 0,0으로 확인됐다. IconScale→InScale 데이터 연결 누락을 발견했다.
  따라서 기능 완료가 아니며 다음 작업에서 이 연결을 보완하고 Designer/PIE 적용을 검증해야 한다.
- PIE 종료 과정에서 GameInstance GC 참조 오류로 에디터가 종료됐다. 재시작 후 Restore Packages
  모달이 도구 연결을 차단하고 있다. 자동 승인 검토가 Skip을 미저장 변경 손실 위험으로 거부했다.
  사용자가 복구 항목을 직접 확인/처리할 때까지 추가 에셋 수정을 중단한다.
- C++/위젯 계층 변경 없음. IconScale 툴팁 메타데이터 저장은 아직 확인하지 못했다.

### 후속 수정 — 아이콘이 사라지는 문제

- SetRenderScale의 실제 입력 이름은 Scale인데 저작 스크립트에서 InScale로 가정해 연결이 누락됐다.
  연결되지 않은 Vector2D 입력의 0,0이 아이콘에 적용된 것이 원인이다.
- 실제 Scale 핀 GUID를 확인하여 IconScale→Scale 연결을 보완했다.
  연결 존재 검사, 기본값 1,1, BP 컴파일 오류 0 및 저장을 확인했다.
- HUDTest PIE에서 3개 아이콘 모두 실제 RenderScale=1,1 확인.
  한 아이콘을 IconScale=1.25,0.75로 변경 후 PreConstruct를 실행해 두 축 적용을 확인하고
  테스트 인스턴스를 1,1로 복원했다. 이전 연결 검증 미완료 상태는 해결됐다.

## 2026-10-22 — 리스트 생성 시 Abstract Ensure 해결

- 현재 checkout feat/Inventory-ui의 GetModuleSocketItems와 UE 5.8 엔진 검사를 확인했다.
  경고의 Outer가 TerInventoryModuleSocketItem이고 클래스 이름이 Object인 점과 일치한다.
- 원인: AdditionalSlots의 빈칸 데이터를 NewObject<UObject>(Item)로 생성했다.
  UObject는 Abstract이므로 추가칸마다 StaticAllocateObjectErrorTests에서 Ensure가 발생했다.
- 수정: concrete UTerInventoryAdditionalModuleSlotItem 선언 및 생성 타입 교체.
  부모 Item Outer/UPROPERTY 소유권, 배열 UObject 타입, BP 위젯 구조/개수/생성 시점은 유지한다.
- 일반 TerGameEditor Win64 Development 빌드 성공(50.12초), diff 검사 통과.
- 에디터 Python commandlet에서 실제 호스트 BP 클래스의 GetModuleSocketItems를
  세 페이즈×3회 호출했다. 엘리 5행/추가칸 5개, 무기 4행/추가칸 4개,
  스겟 4행/추가칸 0개 및 항목 클래스/Outer 검사 9회 모두 통과했다.
  같은 로그에서 Abstract 경고 및 Ensure 없음. 테스트는 렌더 없는 데이터 생성 검증이며
  PIE 화면/패키징 실행은 이번 수정에서 확인하지 않았다.
- 검증: Saved/TEST_InventoryAdditionalSlot_results.json (success=true),
  Saved/Logs/TEST_InventoryAdditionalSlot.log. 기존 플러그인 등 경고 6건은 남아 있다.
- 비용 검토: 생성 수·호출 빈도·추가 참조·Tick은 늘리지 않았다. 측정 기반 성능 주장은 없다.

## 2026-10-22 — 목록 가시성 복원 및 하단 모듈 전환

- 확인한 원인: Open/Close 표시 대상이 안쪽 SocketListOverlay만 가리켜
  ModuleSocketListBounds가 Collapsed로 남았다. 부모도 표시/숨김 대상으로 연결했다.
- 최초/리드라인 진입은 기존 SelectModulePhase 도킹을 보존했다. 하단 세 버튼만
  NavigateModulePhase로 연결하고 좌우 순환도 같은 경로를 사용한다.
- Switching/SwitchEntering 상태를 추가했다. 기존 도킹 좌표를 유지하면서 C++이
  DockFrame.Opacity로 퇴장/등장 블링크를 생성한다. 기본 각각 0.3초/3회.
- BP는 기존 Close를 실행하고 실제 완료 이벤트에서 CompleteModulePhaseSwitch를 호출한다.
  퇴장 블링크와 Close가 모두 끝나야 다음 모듈을 도킹 위치에 표시하고 Open을 실행한다.
  사용자 Open/Close 트랙·키·길이는 유지했으며 새 블링크 애니메이션 에셋을 만들지 않았다.
- 빠른 하단 선택은 마지막 목적지만 유지한다. 중복 선택은 무시하고 Back은 기존 Returning으로
  취소한다. 취소 뒤 Close 완료 콜백이 와도 다음 모듈이 열리지 않는다.
- 검증 중 BP 노드 이름 중복으로 Phase 기본값 설정이 다른 함수 노드에 적용됨을 발견했다.
  NavigateCharacterPhase/WeaponPhase/SugetPhase로 노드 이름을 구분하고 실제 각 Phase 값을 재검증했다.
- 일반 TerGameEditor Win64 Development 빌드 성공(38.03초), 호스트 BP 컴파일 오류 0/저장 확인.
- 실제 PIE 버튼/리드라인 델리게이트로 7항목 통과: 처음 목록 가시성, Close 중 위치 고정,
  완료 후 새 모듈/목록 표시, 연속 선택의 마지막 목적지, Back 취소, 리드라인 이동 연출 보존,
  중복 선택 방어. 프레임 샘플에서 퇴장 1→0→1→0→1→0과 등장 0→1→0→1→0→1 확인.
- 결과: Saved/TEST_ModuleSwitch_results.json (success=true). 검증 중 에디터 백그라운드 절전은
  일시 해제 후 원래 True로 복원했다. 패키징 및 성능 시간 측정은 하지 않았다.
- 비용 검토: 새 Tick/타이머/레이아웃 컨테이너는 없다. 블링크 불투명도가 바뀔 때만 BP 갱신하며,
  대기 중 목록을 반복 생성하지 않고 등장 완료 후 기존 Focused 경로로 종료한다.

## 2026-10-22 — UI SequenceCamera 프로필/태그 연결

- DA_UISequenceCamera의 프로필 키 및 기존 전환 From/To가 빈 태그인 것을 확인했다.
- DefaultGameplayTags.ini에 Ter.Camera.Profile.UI.Inventory.Elly/Weapon/Suget을 등록하고
  DA Profiles 3개, 기존 시퀀스 왕복 전환 6개를 연결했다. Elly Entry는 Inventory0_Enter다.
- WBP_InventoryScreen 기본 카메라 프로필을 Elly로 설정했다. 화면 OnActivated에서 패널 BP의
  InventoryCameraScreen을 전달한 뒤 기존 초기화를 실행한다. 패널의 확정된 Phase 이벤트에서
  Elly/Weapon/Suget Camera Profile을 기존 SetInventoryCameraProfile에 전달한다.
- UI/카메라 C++ 수정 없음. 새 Push/Controller 입력 연결, Tick, 런타임 검색은 추가하지 않았다.
  기존 시퀀스의 트랙/바인딩/키와 기존 숫자 태그는 변경하지 않았다.
- 두 BP 컴파일 오류 0 및 저장 확인. 실제 PIE 하단 버튼과 리드라인 이벤트로 10항목 검증:
  Entry 및 화면 참조, 같은 Elly 프로필에서 Entry 재시작 없음, 왕복 6시퀀스 각각 재생 상태와
  게임 카메라 위치 변화, Overview 복귀, 종료 후 화면 요청 무효/시퀀스 Actor 정리 확인.
- 검증 파일: Saved/TEST_InventoryCamera_results.json (success=true).
  종료 후 1초에 Actor 제거를 요구한 최초 검사만 성급했다. 이후 실제 제거와 요청 해제를
  확인했으며 원래 검사 오류를 initial_cleanup_check_error로 결과에 보존했다.
- 스겟 관련 네 시퀀스는 Transform 키가 서로 동일하다. 각각 재생과 중간 뷰 변화는 있지만
  방향별 경로 차별화는 사용자 시퀀스 저작이 남아 있다. 임의 키 수정은 하지 않았다.
- 마지막 PIE 도중 BP 재컴파일 후 종료에서 TransBuffer가 이전 PIE 위젯을 참조하여
  PlayLevel.cpp:553 GameInstance GC 오류로 에디터가 종료됐다. 기능 검증 통과와 구분한다.
  후속 검증에서는 PIE 종료 전 BP를 컴파일하지 않는다. 복구 데이터는 임의 처리하지 않는다.
- 백그라운드 절전은 원래 True로 복원했다. 패키징/성능 시간 측정은 수행하지 않았다.
- 에디터 종료 후 별도 Python commandlet에서 저장 파일을 다시 로드했다.
  세 프로필/여섯 전환/유효 태그/카메라 바인딩과 화면 기본 프로필을 검증했다.
  패널 CDO의 InventoryCameraScreen=None으로 런타임 화면 참조가 기본값에 저장되지 않았음도 확인했다.
  Saved/TEST_InventoryCameraAssets_results.json (success=true).

## 2026-10-22 — 카메라 저작 및 인벤토리 코드 정리

- 카메라 Overview 구도를 Elly 상세와 분리하고 새 7개 시퀀스, 4프로필, 왕복 12전환을 연결했다.
  역방향은 Transition.PlayReverse와 마지막 유효 프레임에서 시작하는 C++ 경로를 사용한다.
- 사용자가 이후 직접 구도를 수정했다. 해당 최신 2~4키 배치를 기준으로 끝 접선 0/중간 Smart Auto를
  적용한다. 매 프레임 키는 추가하지 않는다. 상수 채널은 default, 중복 렌즈 트랙은 정리했다.
- Enter 자동 저장에는 X 위치 키가 없었다. 다른 세 Enter의 공통 전신 시작 구도로 도착점을 맞췄다.
  초기 초안과 값이 다른 것을 오류로 판단해 되돌리는 검증을 중단했다.
- UpdateModuleDock의 전환/이동 분리, 공통 블링크 계산, 변경 시 BP 알림으로 정리했다.
  BP 공개 API/속성/위젯 레이아웃과 사용자 연출 에셋은 변경하지 않았다.
- ModuleInfo는 복호화+완료 블링크까지 끝난 행과 생성 블링크가 끝난 Visual의 반복 갱신을 중단한다.
  진행 중 재생을 복원하는 기존 경로는 유지한다. 소켓 추가칸 배열은 생성 시 용량을 예약한다.
- InventoryViewModel은 세 구독 핸들을 확인하고, 동일 설정/동일 목록의 재구성 알림을 줄인다.
  기존 Entry 개별 데이터 갱신과 캐시 소유/해제 계약은 유지한다.
- TerGameEditor Development 빌드 통과: Saved/Logs/InventoryCleanup-build.log (64.85초).
- PIE 탐색 7항목 통과: Saved/TEST_InventoryCleanupNavigation.json.
  최초 목록/이동, 하단 Close와 좌표 유지, 새 목록 블링크, 마지막 탐색 반영, 취소 후 stale 완료 무시,
  리드라인 재진입 이동, 같은 모듈 중복 선택을 검증했다.
- PIE ViewModel 검사 통과: Saved/TEST_InventoryCleanupData.json.
  Entry identity 유지, 같은 목록 알림 생략, StopListening 비우기/1회 알림을 확인했다.
- 7개 시퀀스 키 수/Cubic 보간/유한값 평가 확인: Saved/TEST_InventoryUserCurves.json.
- ModuleInfo 정보창의 중도 재시작/완료 후 재생은 이번 PIE에서 별도 직접 검증하지 못했다.
  해당 경로는 코드 검토와 빌드 확인까지 완료했다. 패키징 및 CPU/GPU 시간 측정은 수행하지 않았다.

- 최종 커브 PIE 전환 12항목 통과: Saved/TEST_AuthoredInventorySequences.json.
  UI 선택→왕복 시퀀스 선택, 카메라 위치 변화, 상세→Overview 복귀를 확인했다.
  테스트의 Back 호출은 Python native 직접 호출 대신 call_method로 BP override를 실행했다.
- 최종 화면 캡처에서 HUDTest의 Suget 상세 구도에 피사체가 잡히지 않았다.
  사용자 수정 위치를 유지했으므로 이를 구도 검증 통과로 보고하지 않는다. 별도 위치 조정이 필요하다.
- ViewModel 테스트는 실제 표시 항목 1개 상태에서 수행했다.
  PIE 종료 후 백그라운드 CPU 절전 설정을 원래 True로 복원했다.

## 2026-10-23 아이콘 등장 시점

- 아이콘 블링크를 코너스캔 생성 연출 종료 후로 이동. 기존 BP 속성 IconDelay를 유지하고 의미만 "코너스캔 종료 후 대기"로 변경
  (Details 표시명 Icon Delay After Corner Scan). 클릭 허용 시점, Reveal 총 시간도 같이 갱신.
- 검증: 빌드 성공. PIE에서 아이콘 불투명도 로그 — 현재 BP 값(RevealStartDelay 1.3, Leader 0.8, 코너 1.945, IconDelay 0.8)
  기준 약 4.85초에 블링크 시작, 5.0초 전후 1 확인.
- (후속) 사용자 요청으로 IconDelay 기준을 "코너스캔 종료 후"에서 "연출 시작(리드라인 시작)"으로 변경. 표시명 원복(Icon Delay).
  RevealDuration = RevealStartDelay + IconDelay + IconBlinkDuration. 검증: 빌드 성공, PIE에서 IconDelay 0일 때
  인벤토리 열림 후 약 1.3초(RevealStartDelay)에 아이콘 블링크 시작 확인.

## 2026-10-23 모듈 소켓 목록 숨김 복구

- 증상: 인벤토리 최상위에서 모듈 소켓 목록(SocketListOverlay)이 사라지지 않음.
- 원인: WBP_InventoryPlayerWidget의 WGA_ModuleSocket_Open/Close 애니메이션이 없어짐. 5b9c73bc에는 있고 b5e62b25에는 없다.
  로그상 10-22 16:02:57 UTC 에디터 UI에서 일괄 삭제 트랜잭션 후 저장(MCP 호출 없음). 이후 깨진 Get 노드 2개도 제거됨.
- 복구: 5b9c73bc 버전과 같은 키로 두 애니메이션 재생성(20fps, Open 재생 범위 -2~7, Close 0~7, SocketListOverlay
  Translation.X/Scale.X). Get 노드 2개를 추가하고 Play/Stop/Bind/Unbind Animation Finished 6개 연결 복원. 컴파일·저장 경고 없음.
- 미검증: PIE 동작 확인(임시 TEST 사본 삭제 실패로 PIE 시작 시 컴파일 오류 대화상자가 뜸).
  에디터 재시작 후 `Content/Ter/TEST_Restore/` 폴더 삭제 필요.

## 2026-10-23 소켓 Open/Close 왼쪽 기준 통일

- WBP_InventoryModuleSocketEntry.MainSocketEmpty_1의 피벗이 중앙이었고, Open의 X 이동과 X 스케일이
  다른 커브로 재생되어 생성 중 왼쪽 끝이 움직였다.
- 사용자 추가 요청대로 Open/Close 모두 Designer 피벗 (0,0.5), Translation.X default=0으로 통일했다.
  스케일 키/시간/커브와 추가 소켓 AdditionalSlotsList의 블링크 키 및 행별 지연은 그대로 유지한다.
  피벗 애니메이션 트랙은 필요 없어 제거했다. C++ 수정/빌드 없음.
- BP 컴파일 오류 0, 저장 완료. 기존 스케일/추가 블링크 키 동일성 확인.
- PIE 결과 Saved/TEST_SocketPivot.json success=true: 생성 중 Scale.X 중간값에서 피벗/이동 0 및
  왼쪽 화면 좌표 고정, 추가 슬롯 알파 0/1, 닫기에도 같은 왼쪽 피벗 적용을 확인했다.
- 최초 테스트는 Python API 이름 차이, 이후 하나는 ListView의 미표시 풀 엔트리를 읽어 실패했다.
  실제 표시 엔트리를 대상으로 최종 검증했다. 종료 후 백그라운드 CPU 절전 True 복원.

## 2026-10-23 부모 Open 위치 및 전신샷 복귀 순서 후속 수정

- 자식 수정만으로 해결되지 않았다. 부모 SocketListOverlay의 중앙 피벗 및 Open -130→0,
  Close 0→-170 X 이동을 확인했다. 부모도 왼쪽 피벗/X 이동 0으로 통일하고 기존 Scale 키를 유지했다.
- 전신샷 복귀 시 ReturnClosing으로 도킹 위치를 유지하고 기존 BP Close 완료 콜백 이후 이동한다.
  최초 진입 및 하단 모듈 전환의 블링크/목록 교체 구조는 유지했다.
- TerGameEditor Development 빌드 성공: Saved/Logs/InventorySocketReturn-build.log.
- 앞선 TEST_SocketPivot의 화면 좌표 고정 판정은 유효한 검증으로 볼 수 없다.
  후속 검사에서 캐시 Geometry의 크기와 좌표가 0인 상태를 확인했다. 0을 제외하는
  TEST_SocketActualGeometry는 유효 샘플 부족으로 실패했다. 화면상 튐 해소 여부는 별도 확인이 필요하다.

- 후속 사용자 확인: 수정 후 정상 동작함을 확인받았다. 자동 화면 좌표 검증과는 구분한다.
- 코드 정리: BeginModuleReturn/UpdateModuleSocketClose로 역할을 분리하고 소켓 표시 조건을 재사용했다.
  BP 공개 API·레이아웃·연출 설정은 유지했다. 추가 캐시나 타이머는 도입하지 않았다.
- Close 복귀 자동 검사는 활성 화면을 찾지 못해 실패했으며 통과로 기록하지 않는다.
- 정리 후 TerGameEditor Development 빌드 성공 및 diff --check 통과.
  로그: Saved/Logs/InventorySocketCleanup-build.log. 정리 후 PIE 재검증은 수행하지 않았다.
