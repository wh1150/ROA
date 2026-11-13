# 인벤토리 입장: 월드 탈색·십자 그리드

## 최신: 유리 왜곡에 색수차 추가

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 사용자 요청으로 기존 유리 효과에 약한 가장자리 색수차를 추가했다.

MI_PP_InventoryEntry → Inventory Entry Glass → **ChromaticAberrationPixels=1.0**이 실제 적용·저장된 값이다. 화면 가장자리의 최대 채널 분리 거리(px)이며 0이면 색수차를 끈다. GlassDistortionFalloff로 가장자리 집중도를 공유한다. 유리 왜곡 강도 0에서도 색수차를 독립적으로 켤 수 있다.

탈색된 배경에서도 효과가 남도록 빨강·파랑의 샘플 위치를 반대로 이동하고 각 위치에 기존 탈색을 적용해 채널을 합성한다. 밝기 감소·진입/종료 마스크·제외 대상은 유지한다. 그리드/스캔라인과 UMG는 기존 합성 순서를 유지한다. 추가 BP/VM/View Binding 설정은 없다. 머티리얼과 MI를 저장했다.

PIE는 미실행이다. 인벤토리의 가장자리 고대비 배경에서 약한 RGB 번짐이 나타나는지, 캐릭터/스겟 경계에 색 복제가 없는지, 닫기·재진입에서 복원되는지 확인한다. 강하면 0.5, 더 강조하려면 1.5~2 정도로 조절한다. 이전 항목의 '색수차 미포함'은 이 추가 이전 상태다.

## 현재 최신: 유리 어항 배경 왜곡

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 사용자 요청에 따라 기존 채도·밝기 감소 포스트 프로세스에 약한 방사형 유리 왜곡을 추가했다.

`/Game/Ter/UI/Style/Materials/Instances/Inventory/MI_PP_InventoryEntry` → **Inventory Entry Glass**에서 조절한다.

- GlassDistortionStrength=0.025: 왜곡 강도(0~0.15). 0이면 해제. 기본은 약한 효과다.
- GlassDistortionFalloff=2: 가장자리 집중도(0.1~8). 높이면 중앙은 덜 휘고 가장자리에서 효과가 나타난다.

현재 MI에 두 값의 오버라이드를 실제 반영했다. 기존 밝기·탈색·스캔라인 오버라이드는 유지했다. 별도 BP/WBP/시퀀스 참조 할당이나 C++ 빌드는 필요 없다. M_PP_InventoryEntry와 MI를 저장했다. 저작용 USH와 초기 생성 스크립트도 같은 파라미터를 사용하도록 맞췄으며, 완성 머티리얼에 생성 스크립트를 다시 실행할 필요는 없다.

화면 중앙을 기준으로 배경 SceneColor를 안쪽에서 샘플링하여 가장자리가 완만히 휘는 효과다. 흔들림·색수차는 넣지 않았다. 기존 탈색 영역과 진입·종료 타임라인을 공유한다. 플레이어·무기·스겟은 기존 깊이 검사 마스크로 제외하며, 왜곡 샘플 위치가 제외 대상이면 원래 배경을 유지해 캐릭터 복제를 피한다. 십자 그리드의 월드 투영과 화면 스캔라인 좌표는 기존 계산을 유지한다.

PIE·빌드·자동 테스트는 미실행이다. 사용자가 인벤토리 진입 → 화면 가장자리 왜곡 확인 → 닫기 복원 → 빠른 재진입 순서로 확인한다. 캐릭터/스겟 윤곽 근처 배경의 이음과 카메라 화면 비율별 가독성도 확인한다. 왜곡은 화면 배경 색 재샘플링이므로 캐릭터 뒤의 가려진 배경을 새로 만들어 내지는 않는다.

## 최신: 귀·꼬리와 머리카락 아웃라인의 미세 경계 제거

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 사용자 요청 범위는 인벤토리 아웃라인에서 작은 픽셀·틈을 무시하고 스겟 귀·꼬리와 플레이어 머리카락의 촘촘한 선을 줄이는 것이다.

귀·꼬리 M_Suget_Ear/M_Suget_Tail의 Opacity Mask Clip Value를 0.3333에서 0으로 내려 반투명 CustomDepth가 메시 전체 실루엣을 쓰도록 했다. 홀로그램 색·스캔라인·화면 투명도 그래프는 유지했다. 이전 문서의 clip=0.3333 유지 상태는 이번 변경으로 대체된다.

현재 Player Refac이 참조하는 `/Game/Ter/UI/Style/Materials/M_Inventory_BodyLeaders`의 아웃라인 검출에 주변 픽셀 지지도 필터를 추가했다. 머리카락 원본 머티리얼은 변경하지 않았다. 작은 픽셀을 제거하고 작은 틈을 메운 마스크로만 아웃라인을 판정하며, 원래 리드라인 마스킹과 배경 제외 마스크는 유지한다.

추가 BP 설정과 C++ 빌드는 필요 없다. 머티리얼 세 개를 수정·재컴파일 호출·저장했다. 현재 머티리얼 Scalar Parameter 기본값에서 조정할 항목은 다음과 같다. 인스턴스를 사용하는 경우 같은 이름을 오버라이드할 수 있지만 현재 연결을 새 MI로 바꾸지는 않았다.

- OutlineDetailRadiusPixels=1.5: 미세 경계 판정 반경(px). 0이면 기존 필터 없는 아웃라인. 값을 올리면 더 거친 윤곽이 된다.
- OutlineDetailCoverage=0.7: 주변 지지도 판정(0.2~1). 기본값은 5개 샘플 중 4개 이상이 같은 실루엣이어야 유지한다. 너무 높이면 얇은 윤곽도 빠질 수 있다.

이전 사용자 허용에 따라 저장을 막던 PIE만 종료했다. 수정 후 PIE는 실행하지 않았다. 사용자가 다시 인벤토리를 열고 귀 내부의 줄마다 청색 선이 생기지 않는지, 머리카락 주변의 작은 픽셀·갈라진 선이 줄었는지 확인한다. 가까이/멀리 보기와 전신샷·모듈 전환 후에도 큰 외곽선은 남고, 종료·재진입에서 원래 캐릭터 외형이 유지되는지 확인한다. 화면 품질은 미검증이며 필요하면 위 두 값을 조정한다.

## 최신 추가: 스겟 귀·꼬리 제외 마스크

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST.

스겟 귀·꼬리도 인벤토리 배경 탈색·감광/그리드 제외 마스크를 기록하도록 수정했다. 현재 BP_SugetBot_Renew의 SugetMesh가 직접 사용하는 `/Game/Ter/Suget/SkeletonRenew/Materials/M_Suget_Ear`, `M_Suget_Tail` 두 머티리얼의 Allow Translucent Custom Depth Writes를 true로 바꾸고 재컴파일·저장했다. 별도 MI 또는 BP 할당은 필요 없다. 기존 홀로그램 색·투명도·스캔라인 및 UI 데이터 연결은 변경하지 않았다.

PIE는 실행하지 않았다. 인벤토리 진입 후 배경이 어두워져도 귀·꼬리에 기존 홀로그램이 유지되는지, 닫기·재진입 시 마스크가 복구되는지 확인한다. 반투명 깊이 마스크는 기존 Opacity Mask Clip Value=0.3333을 사용하므로 그보다 낮은 투명 픽셀까지 완전한 실루엣 마스크를 보장한 것은 아니다. 스캔라인 화면 합성은 기존과 같이 적용된다.

진입 순간 조종 캐릭터(Pawn)의 월드 중심 위치에서 구형 파동이 퍼지고, 닿은 벽·바닥이 탈색된 뒤 십자 그리드가 나타난다.
십자는 월드 좌표에 고정되어 원근과 카메라 이동을 따른다. 기본 간격은 100cm(1m)다.
조종 중인 캐릭터·부착된 무기·활성 스겟은 효과에서 제외하고, 완료 후 Refac 내용을 표시한다.

## BP 설정

WBP_InventoryScreen_Refac Class Defaults → Inventory / Entry:

- Material / Entry Background Material: MI_PP_InventoryEntry.
- Timing / Desaturation Duration: 탈색 확산, 기본 0.45초.
- Timing / Grid Reveal Delay: 탈색 시작 후 그리드 시작까지, 기본 0.12초.
- Timing / Grid Reveal Duration: 그리드 확산, 기본 0.45초.
- Timing / Content Reveal Delay: 완료 후 추가 대기, 기본 0초.
- Wave / Entry Wave Radius World: 구형 파동의 최종 반경(cm), 기본 10000(100m).
  그리드는 반경 안에 표시한다. 탈색 마지막 구간에 하늘·화면 가장자리부터 부드럽게 전체 탈색된다.
  중심은 진입 순간 캐릭터 위치에 고정되며 이후 캐릭터·카메라 이동을 따라다니지 않는다.

UI/Style/Materials/Instances/Inventory/MI_PP_InventoryEntry:

- GridSpacingWorld: 십자 간격(cm), 기본 100.
- CrossArmLengthWorld: 중심부터 각 팔 끝까지(cm), 기본 6.
- CrossLineWidthWorld: 십자 선 전체 두께(cm), 기본 0.8.
- GridColor / GridOpacity: 십자 색과 불투명도.
- WorldBrightness: 효과 뒤 월드 밝기 배율, 기본 0.6. 1이면 밝기를 유지한다.
- DesaturationStrength: 탈색 강도.
- WaveSoftnessWorld / GridScatter: 탈색 경계 폭(cm)과 그리드 등장 시차.
- SkyFadeDuration: 하늘·원거리 탈색이 번지는 시간(초), 기본 0.25. 기존 탈색의 마지막 구간에 적용한다.
- SkyFadeSoftness: 가장자리→중앙으로 물드는 경계의 부드러움, 기본 0.6. 전체 진입 시간은 늘어나지 않는다.

같은 MI의 Inventory Entry Scanlines에서 화면 전체 가로줄을 조절한다.
가로줄은 캐릭터를 포함한 월드 화면에 합성되며, 그 위에 그리는 UMG 위젯에는 적용되지 않는다.

- ScanlineColor: 가로줄 색상, 기본 어두운 청회색.
- ScanlineSpacingPixels: 반복 간격(px), 기본 4. 작을수록 촘촘하며 최소 2.
- ScanlineThicknessPixels: 굵기(px), 기본 1. 0이면 숨기며 간격 이하로 제한된다.
- ScanlineOpacity: 강도(0~1), 기본 0.15. 0이면 끈다.

가로줄은 탈색 진행도에 맞춰 나타나며 닫을 때 함께 역재생한다.

BP의 OnInventoryEntryStarted / Finished가 InventoryPanels 알파와 입력을 제어한다.
위젯 트리·크기·배치는 유지한다. Material을 비우면 기존 즉시 진입을 사용한다.
HUDTest의 인벤토리 확장은 Refac에 연결했다. 닫으면 위젯과 카메라는 기존 종료 동작을 사용하고,
배경은 진입 타임라인을 역재생한다. 하늘/원거리 탈색, 그리드, 월드 탈색이 역순으로 걷힌다.
종료 시간은 기존 탈색·그리드 시간 중 긴 쪽이며 ContentRevealDelay는 제외한다.
진입 중 닫으면 현재 진행 지점부터 되감는다. 역재생 완료 후 효과와 임시 스텐실을 정리한다.
반투명 헤어 등 CustomDepth를 쓰지 않는 머테리얼은 경계 검증이 추가로 필요하다.
무기는 Pawn에 부착된 PresentationActor 계층을, 스겟은 컨트롤러의 GetActiveSuget 경로를 사용한다.
메뉴가 열린 도중 새로 생성된 무기/스겟은 다음 진입부터 마스크에 포함된다.

## 2026-11-11 — 밝기 감소 영역 통일

기준: develop / 649007e8a, 미커밋 변경 포함. 사용자 승인 범위는 인벤토리 진입 시 기존 탈색과 함께 배경 밝기도 감소시키는 것이다.
M_PP_InventoryEntry의 기존 WorldBrightness=0.6을 탈색 영역 전체에 적용했다. 지형 그리드 등장 여부에만 의존하던 밝기 마스크를 탈색 마스크와 동일하게 변경해 하늘·원거리에도 적용한다. 캐릭터·무기·스겟 제외 마스크와 닫기 역재생은 유지한다. 저스트 회피 원본은 비교만 했으며 수정하지 않았다.

조절 위치: /Game/Ter/UI/Style/Materials/Instances/Inventory/MI_PP_InventoryEntry → WorldBrightness. 1은 원래 밝기, 0.6은 현재 설정이며 작을수록 어두워진다. 추가 BP 연결은 없다.

머티리얼 재컴파일과 패키지 저장을 확인했다. C++ 빌드·PIE 실행 검증은 이번 변경에서 수행하지 않았다. 사용자 확인: 인벤토리를 열어 지형·하늘이 함께 어두워지는지, 캐릭터 외형과 UI 색이 유지되는지, 중간에 닫기·재진입 후 원래 월드 밝기가 복원되는지 확인한다.
