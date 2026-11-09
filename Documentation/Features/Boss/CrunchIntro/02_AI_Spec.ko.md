# Crunch 인트로 설계

> R4(2026-11-09)에서 `UTerCinematicEffectsComponent`와 이벤트 호스트·시퀀스 저작으로 대체됨. 현재 안내는 `Documentation/Features/WorldEvent/README.md`의 "크런치 연출 이전" 절을 따른다. 아래 본문은 이전 구조의 기록이다.

- AI의 StartCombat 진입에서 Crunch의 TryStartCombatIntro를 먼저 호출한다. 로컬 플레이어에 대해 대상이 보류된 동안에는 StateTree와 전투 시작 처리를 실행하지 않는다. 기존 HUD 전투 시작 메시지는 실제 전투가 시작될 때 발행한다.
- 컴포넌트는 별도의 인트로 요청 메시지로 CinematicOnly 다이얼로그를 요청하고, 보스 인스턴스당 한 번만 실행한다. 동일 컴포넌트가 Action Receiver로 등록하며 SessionId와 RequestId로 비동기 자원 로드, 완료, 취소를 연결한다.
- 시퀀스와 몽타주를 함께 시작한다. Sequencer Fade 트랙으로 마지막 컷을 덮는다. Playback Range 완료 후 검정 상태에서 시퀀스와 포스트 프로세스를 정리하고 플레이어 시점에서 페이드 인한다. IntroDesaturation 바인딩은 보스 스텐실 MID를 가진 런타임 볼륨으로 교체한다. 이후 다이얼로그가 완료되면 보류한 전투를 재개한다.
- 런타임 볼륨은 인벤토리의 MI_PP_InventoryEntry를 공유한다. 시작 시 보스 위치, 월드 시간, 타이틀과 공유하는 BodyStencil 246을 MID에 설정한다. 셰이더가 탈색과 그리드 확산을 계산하며 기존 IntroDesaturation 바인딩이 Blend Weight를 제어한다. 종료 시 볼륨을 제거하고 보스 메시의 기존 스텐실을 복원한다.
- 전투가 명시적으로 종료되면 보류 대상을 해제한 뒤 세션을 취소한다. 준비 실패나 타임아웃에서는 연출 자원을 정리하고 유효한 보류 대상으로 전투를 재개한다. 전용 서버 또는 비로컬 플레이어는 인트로 없이 기존 전투 경로를 사용한다.
월드 타이틀은 BP_CrunchTitle Spawnable 바인딩을 사용한다. 특정 맵의 배치 액터에 의존하지 않고 시퀀스가 생성·해제한다. Sequencer가 DecodeProgress를 전달하면 공통 복호화 캐시를 평가하고, 같은 결과는 텍스트 렌더러에 다시 쓰지 않는다.

타이틀은 AText3DActor 기반으로 통일한다. 표준 Text3DComponent의 폰트·외형은 BP/Spawnable 템플릿에서 관리하며, 기존 TextRender·고정 메시 전환 경로와 CompletedMeshTag는 제거한다. 공용 복호화 결과 문자열이 바뀔 때만 SetText를 호출한다. 글자 geometry 재생성 완료 델리게이트에서 현재 생성된 Primitive에 스텐실 246을 적용한다. 별도 Actor Tick은 추가하지 않는다. 기존 카메라·Transform·DecodeProgress·Visibility 키는 보존한다.

시네마틱 FXAA는 CrunchIntroComponent가 소유한다. 시퀀스 재생 직전 r.AntiAliasingMethod를 저장하고 1(FXAA)을 적용한다. ClearScene 경로가 정상 종료·취소·EndPlay에서 복구하며, SetWithCurrentPriority로 기존 CVar 우선순위를 보존한다. 이 설정은 해당 로컬 렌더러 전체에 적용되며 타이틀 전용 머티리얼 AA가 아니다. 프로젝트 기본 AA와 HUD Surface 설정은 변경하지 않는다.

AA 복구 책임은 PreviousAntiAliasingMethod의 TOptional 값 존재 여부로 표현한다. 별도 소유 플래그를 두지 않으며 복구 후 Reset한다. Text3D의 초기화가 Construction/PostInitializeComponents에서 반복되어도 같은 액터의 생성 완료 델리게이트를 중복 등록하지 않는다. 생성 완료 시 스텐실 Clamp는 루프 바깥에서 한 번 수행한다.

드롭 섀도우는 별도 Text3D를 만들지 않는다. HandleTextGenerated에서 Text3D Renderer 아래의 등록된 글자 StaticMeshComponent를 수집하고, 같은 UStaticMesh를 공유하는 transient 그림자 컴포넌트에 원본의 Text3D 로컬 Transform과 ShadowOffset을 적용한다. 그림자는 액터 소유/원본 Text3D 자식으로 수명을 따르며, 소스 glyph 풀과 자체 그림자는 수집에서 제외한다. 줄어든 글자 수와 비활성 상태에서는 기존 컴포넌트를 숨기고 재사용한다. MID는 재질이 바뀔 때만 생성하고 ShadowColor RGBA를 전달한다. BP의 재질 하드 참조로 시퀀스 preload에 포함되며 런타임 동기 로드는 없다. 원본보다 한 단계 낮은 투명 정렬 우선순위를 사용하고, 스텐실은 타이틀과 동일하게 유지한다. 별도 Tick은 없다.
