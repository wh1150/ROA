# 상호작용 / Fluid 반복 작업 최적화

검토 기준: `C:/Users/samaj/RiderProjects/Ter`, `feat-VFX` 작업 트리.
제보의 원격 링크는 `feat/map-generate` 브랜치이므로 현재 소스와 대조했다.
원격 HTTP 접근이나 전체 프로젝트 성능 분석을 수행한 보고서는 아니다.
검토 범위는 상호작용 컴포넌트·기본 옵션 제공 액터, Fluid receiver와 관련
프로필/트레일/서브시스템, Ter 소스 마스크 머티리얼 두 개다.

## 1. 상호작용 검색 / 옵션 갱신

- 위치: `Player/Component/TerInteractionComponent.cpp`의 `RefreshOptions`,
  `UpdateSortedOptions`; `Interaction/TerInteractableActor.cpp`의
  `GetInteractionOptions_Implementation`.
- 실행 조건: 로컬 캐릭터의 0.1초 타이머.
- 현재 소스는 이미 `TerObjectType::Interactable` 전용 검색을 사용한다.
  WorldStatic/Dynamic/Pawn 전체 검색이라는 제보는 현재 브랜치에 해당하지 않는다.
- 남아 있던 비용: 매번 새 overlap/대상별 옵션 배열과 중복 제거 집합을 만들고,
  결과가 같아도 정렬하며, 기본 제공 액터는 매 옵션마다 StableId 문자열을 조합했다.
- 수정: 검색·옵션·중복 제거 버퍼 용량을 재사용한다. 우선순위·거리·StableId를
  비교해 변화가 있을 때만 정렬 순열을 재계산한다. 기본 액터의 StableId를 캐싱하고
  InteractionId 변경, 액션 이름 변경/제거, construction/BeginPlay에서 무효화한다.
- 보존: `CanInteract`, `CanExecute`, Blueprint 옵션 조회와 프롬프트 값은 계속
  평가한다. 대상이 그대로여도 게임 상태에 따라 옵션이 달라질 수 있기 때문이다.
  선택 유지와 기존 prompt 변경 감지도 유지했다.
- 검증: `Ter.Interaction.SortCache`에서 동일 키 재사용, 프롬프트 변경 반영,
  우선순위 변경, 후보 제거와 재등장을 확인한다.

## 2. Fluid 이름 / reflection / 비활성 슬롯

- 위치: `VFX/TerFluidInteractionReceiverComponent.cpp`의 `UpdateTrailMasks`,
  `UpdateHemisphereMasks`, `FluidProperty`, `ResolveSimulation`.
- 실행 조건: 활성 receiver Tick 및 트레일 입력 갱신.
- 비용: 슬롯별 FString 포맷과 FName 변환, 매번 빈 슬롯에 0 설정,
  프로퍼티 이름 검색 및 임시 hemisphere 배열 생성이 반복됐다.
- 수정: 고정 FName 배열, 클래스별 field-path 캐시, simulation 컴포넌트 참조
  재사용을 적용했다. 비활성 슬롯은 머티리얼 최초 선택/전환 또는 활성 슬롯 감소 때
  정리한다. 이전 머티리얼에도 잔여 마스크가 남지 않게 지운다.
- 보존: 움직이는 활성 마스크의 값과 사용자가 변경하는 Fluid 프로퍼티 값은
  계속 읽고 갱신한다. 캐싱하는 것은 프로퍼티 위치이며 값 자체가 아니다.
- 검증: `Ter.VFX.FluidInteraction.ReceiverCache`에서 필드 캐시와 클래스 변경,
  트레일/돔 머티리얼 해제 시 슬롯 정리, 빈 receiver의 Tick 비활성을 확인한다.

## 3. Fluid RT 패스 / CPU 샘플

- 위치: 같은 receiver의 `InitializeFluid`, `RenderSourceMask`, `WriteVelocity`,
  `WriteVelocityPoints`, 트레일 샘플 작성 경로.
- 실행 조건: 활성 일반 마스크마다 프레임당 1회 렌더, 확장/회복 중 조건을 만족하는
  효과마다 최대 100개 후보 샘플 평가. 실제 NDC 샘플 수는 shape 필터에 따라 줄어든다.
- 비용: 일반 마스크 최대 8개가 RT 읽기/쓰기와 드로우 제출을 각각 수행했다.
  속도 입력마다 두 임시 배열과 채널 변수 자료형 탐색도 반복했다.
- 수정: `M_TerFluidSourceMask`, `M_TerSlamDensityInput`은 최대 8개 억제 계수를
  하나의 셰이더에서 곱해 한 패스로 합성한다. 원·반원·메시 footprint의 기존 계산을
  유지했다. 원본 소스를 한 번 샘플링하며 RT도 기본 경로에서 2개 → 1개다.
  512² RGBA16f 픽셀 저장량은 약 4 MiB → 2 MiB이며 엔진 리소스 부대비용은 제외한다.
- 10×10 로컬 오프셋/거리는 미리 계산하고, 월드 위치·속도 배열은 용량을 재사용한다.
  NDC 자료형은 채널 객체/에디터 스키마 버전 변경 시 재검사한다. 버전 API는
  WITH_EDITORONLY_DATA로 보호해 런타임 빌드에서도 사용할 수 있게 했다.
- 보존: hemisphere의 2D 패스 생략, 종료 시 원본 입력 복원, idle Tick 비활성,
  공유 NDC 중복 쓰기 방지를 유지한다. 외부에서 제작한 기존 단일 마스크 머티리얼은
  기존 2-RT 순차 경로로 동작한다.
- 검증: `Tools/fluid_perf_validation.py`가 두 머티리얼에서 1/2/8개 효과를
  순차·합성 렌더링해 GPU 픽셀을 비교했다. 최대 red 오차는 0.00048828125이며,
  RGBA16f 중간 저장의 반올림 차이를 허용한 0.005 기준을 통과했다.
  이 readback은 에디터 테스트 전용이며 게임 실행 경로에는 없다.

## 검증 범위와 복구

- TerGameEditor Win64 Development 전체 빌드 성공.
- 기존 Fluid Recovery / RuntimeRegistry / AuthoredPath 테스트와 새 ReceiverCache,
  Interaction.SortCache 테스트를 실행했다. 초기 ReceiverCache 테스트 준비 코드에서
  추상 클래스를 생성하던 오류를 고친 뒤 해당 테스트도 통과했다.
- 주 소스 마스크 그래프 검증은 연결 문제 없이 통과했다. 보조 Slam 머티리얼의
  그래프 검증은 출력에 연결되지 않은 노드 3개를 보고한다. 이번 변경에서 해당
  노드는 수정/삭제하지 않았고, 최종 출력의 GPU 비교는 통과했다.
- 에셋 백업: `Saved/VFXBackups/FluidPerf_20261021/Ter/VFX/...`에 원본 두 파일 보존.
- 테스트 맵은 `Matrix_XI_Demo_P_Baked_VFXTest1`으로 다시 열었다.
- CPU 비용은 정적 검토로 확인한 후보이며 프레임 병목으로 계측한 결과가 아니다.
  RT 패스 수 감소와 출력 동등성은 확인했지만 실제 전투 FPS, GPU ms 및 CPU ms의
  개선 폭은 측정하지 않았다. CPU 구간은 Unreal Insights의
  `TerInteraction_RefreshOptions`, `TerFluid_RenderSourceMask`,
  `TerFluid_WriteVelocity`, `TerFluid_WriteVelocityPoints`로 구분할 수 있다.
