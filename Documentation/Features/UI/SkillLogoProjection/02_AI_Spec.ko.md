# AI 인수인계: 스킬 배경/원형 분리
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-18 KST. 사용자 변경 포함 미커밋 상태.

## 최신 상태 (이전 split_layers 구성보다 우선)
사용자가 WBP_HUDLoadingReference 레이아웃을 다시 구성한 상태를 직접 읽고 수정했다. 루트=ProjectedLayers Retainer > ProjectedArtwork Overlay. 배경 ScaleBox_174 > SizeBox_17(6000x6000) > Overlay_98에는 Overlay_0/8/9. 원형 SizeBox_16(300x300) > ScaleBox_171 > Overlay_97에는 Overlay_1..7/10.
새 RingProjection Retainer > RingArtwork Overlay를 ProjectedArtwork에 추가하고 SizeBox_16만 이동했다. SizeBox_16의 원래 center/center, padding0을 새 OverlaySlot에 보존. RingProjection 슬롯은 fill/fill. 루트/외부 LogoProjection retain false/effect None, 내부 RingProjection에 기존 MI_UI_SkillLogoProjection 할당(Texture, phase0/count1, 매 프레임 render_on_phase).
WBP_SkillScreen CDO LogoProjectionRetainerName=RingProjection. native 기본값 ProjectedLayers는 호환 보존하고 이 WBP만 참조 주입. BackgroundPanEye=(.5,.3)에서(-.5,-.3)으로 반전. C++ 수정 없이 기존 노출 속성 이용.

## 기존 C++/shader
TerSkillScreenWidget::UpdateLogoProjection은 외부 LogoProjection 콘텐츠 UserWidget에서 주입된 Retainer와 LogoReferenceRingName Image를 캐시 조회하고 실제 geometry+Radius/LayerSize에서 중심/반지름/viewport rect 계산. BackgroundMID와 같은 ray/lens를 사용하는 LogoProjection.hlsl로 선택 배경 링 평면에 투영한다. 기존 NativeTick/변경 값만 MID setter. ViewCenter 이동은 MovementScale 적용. BackgroundPanEye는 UpdateBackgroundParallax에서 GetViewShift와 결합, 양쪽 배경/로고에 같은 시점 공급.
배경은 유한한 Retainer 텍스처로 재투영하지 않는다. 원형만 Retainer 렌더이므로 배경 텍스처 경계를 확대해서 숨길 필요가 없다. 원래 배경 Warp/레이어 크기와 중앙 원300은 유지. 이미지 밀도/배치가 마음에 들지 않을 때 원 그룹 전체 확대를 피하고 배경 그룹만 조정한다.

## 도구/주의
split_layers.py는 과거 레이아웃의 일회성 authoring 스크립트다. 현재 레이아웃에 재실행 금지. build_projection.py는 최초 생성전용, update_projection.py는 기존 shader 수정용. 자산은 /Game/Ter/UI/FrontEnd/{Common/WBP_HUDLoadingReference,Skill/WBP_SkillScreen}. MI는 /Game/Ter/UI/Style/Materials/HUDPrimitives/Instances/MI_UI_SkillLogoProjection.
Narsha 요청이10초 timeout이어도 저장/컴파일 완료될 수 있어 로그/상태 확인 필요. 이번 변경도 상태 재조회 확인했다. 빌드/PIE 미실행. UI 효과 레이어 하나만 활성으로 유지, 새 MID/tick/로딩 코드 없음. 실제 성능/방향은 런타임 미측정/미검증.


## 2026-11-19 스킬 화면 단계 연출/습득 회전 (최신)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 기존 사용자 미커밋 변경 포함.
관련 변경: TerSkillScreenWidget h/cpp 및 새 TerSkillScreenBackdrop.cpp. WBP의 현재 이동/재구성은 사용자 작업이며 변경하지 않았다. InitializeBackdrop가 외부 LogoProjection 콘텐츠에서 이름 주입된 Background, 라인·닷 그룹, RingArtwork 자식들, Arc Image를 한 번 찾고 원래 opacity/각도를 weak 캐시에 보관한다. 동기 로딩/새 위젯 생성 없음.
ApplyTransition은 BaseEnd 이후 Line/Dot/Content 시작을 보정하고 ApplyBackdropEntrance를 호출. Background_Base fallback 유지, Background_Grid에 BaseAlpha/공통 blink를 공급. 모든 그룹 시작은 GetRingRevealStart + Delay이고 공통 기존 TickTransition 시간으로 독립 평가. opacity는 값이 바뀔 때만 setter. 새 Tick/Timer/async task를 그룹마다 추가하지 않음. 곡선 읽기는 기존 Base/Line/Dot를 보존.
습득 성공 직후 StartLearnSpin. 속도곡선을128 구간 사다리꼴 적분해서 CDF를 구성한 뒤 전체면적으로 정규화. TickLearnSpin에서 현재 CDF를 보간하여 Turns*360 각도에 사용. 머티리얼 Spin*RealTime의 기본 느린 회전분은 활성 구간의 delta*Spin만 추가 각도에서 상쇄(동일 clock 가정). 마지막 각도는 modulo360으로 유지하고 setter 중단, 기본 shader 회전만 남는다. 반복 성공 시 현재 SpinOffset에서 새 burst 시작. 부모 SpinArch 전체가 아니라 Arc Image만 회전하므로 원형/다른 레이어에 영향을 주지 않는다.
LearnSpinSpeedCurve는 EditDefaultsOnly BlueprintReadOnly softptr이며 NativeConstruct에서 callback 없는 async load, handle은 NativeDestruct에서 cancel/reset. 완료 전 실행하면 기본 speedprofile 사용. CDF 생성 시 curve를 평가해 저장하므로 로드 완료나 curve 교체가 현재 burst에 반영되지 않음. UObject 매프레임 검색/새 MID/매프레임 curve적분 없음. 데이터모델 추가 필요 없는 순수 연출 상태.
RestoreBackdrop는 재초기화/NativeOnDeactivated/Destruct에서 opacity/각도 복구 후 캐시·재생상태 정리. 캐시를 비운 뒤 중복 복구는 무해. 공유 master/MI 에셋 수정 없음. 새 cpp는 기존 TerGame 모듈 경로에 있어 UBT에서 컴파일되어야 함. 빌드/PIE 미실행, 실제 시간일치/프레임속도/리테이너 렌더링 비용은 미측정.


## 2026-11-19 헥사 Progress 연동/비순차 링 (이전 타이밍 설명 대체)
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 사용자 미커밋 변경 포함.
ApplyTransition의 HexProgress를 한 번 계산해 HexMID와 Background alpha에 공유. BackdropPhase(HexProgress, FadeStart,1-FadeStart)를 BaseCurve 또는 SmoothStep에 넣음. 시작/끝은0/1 강제, FadeStart=1은 즉시 전환 처리. 새 BackdropFadeStartProgress 기본0.85, 기존 C++/BP 속성명·값은 보존.
GetBackdropBaseEnd는 reference Background가 존재하면 HexDelay+HexDuration, 없으면 기존 BaseDelay+Duration을 더함. GetRingRevealStart=BaseEnd+RingRevealDelay. GetTransitionLength는 링이 빨라져도 라인·닷 블링크가 끝나기 전에 종료하지 않게 그 종료시간도 포함.
InitializeBackdrop에서 LogoProjectionRetainerName(RingProjection)의 원래opacity를 캐시. ApplyBackdropEntrance에서 링 시작 전 전체opacity0, 시작 이후 원래opacity로 열고 자식독립 progress를 적용. RestoreBackdrop에서 복구/weak캐시 해제.
RingArtwork 그룹별 시작 슬롯은 FRandomStream(FPlatformTime::Cycles)로 한 번 Fisher-Yates 셔플. 원래 순서가 우연히 그대로면 양끝 교환. WBP 자식 순서·전역 게임 난수 변경 없음. 기본delay=섞은slot*Stagger, 명시Override는 그대로 우선. 추가 Tick/Timer/async loading 없음. 빌드/PIE 미실행.


## 2026-11-19 코드 정리
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845, 미커밋 포함. 화면 전환 멤버는 TerSkillScreenTransition.cpp로 이동, 배경/링/아크는 TerSkillScreenBackdrop.cpp 유지. GetBackdropGridEnd/ContentStart 및 optionalCurve BackdropPhase로 중복식을 단일화. 공개 설정/연출 시간 의미 보존. 정리 후 빌드/PIE 미실행.

## Idle 전체 보기 범위

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

ComputeViewTarget이 정규화된 Fit 영역과 패딩으로 Idle 확대율을 제한한다. 캔버스 기준점과 화면 앵커로 위치를 구한 뒤 화면 안에 노드가 들어가는 범위로 보정한다. Focus 및 배경 투영은 기존 뷰 변환을 소비한다.

## 세 시작 노드의 원호 배치

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

Node_Dash1 (-196,-400), Node_Burst1 (56,-546), Node_Shield (308,-400). 세 슬롯의 기존 하단 중앙 앵커와 중앙 정렬을 보존했다. 하위 노드와 연결 관계를 그대로 사용한다.

## WBP Skill Tree 고정 배치 경계

기준 develop / c771e6e1b · 2026-12-09 KST · 미커밋 변경 포함

직접 자식인 SkillTreeLayoutBounds의 고정 앵커 Canvas Slot을 ComputeViewTarget의 기준 사각형으로 사용한다. 유효한 슬롯이 없으면 기존 노드 범위를 사용한다.

2026-12-10 KST · develop / 266a89c99 · 미커밋. SkillTreeLayoutBounds는 Canvas Slot의 고정·스트레치 앵커와 Size To Content를 해석한다. Size Box의 Width Override 및 Height Override는 Size To Content를 켜면 사용한다. WBP 에셋 복원 및 빌드·PIE는 미수행.
