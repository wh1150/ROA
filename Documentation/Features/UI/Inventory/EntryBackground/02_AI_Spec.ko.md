# 입장 배경 설계

## 최신: 유리 색수차 추가

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 승인 범위는 기존 인벤토리 유리 왜곡에 색수차 추가다.

M_PP_InventoryEntry Custom HLSL에 ChromaticAberrationPixels scalar(default=1, slider=0~8px)를 추가하고 Inventory Entry Glass 그룹으로 노출했다. 같은 MI에 1.0 override를 저장했다. GlassDistortionStrength/Falloff와 이전 MI 스칼라 override가 모두 그대로임을 비교 확인했다. Scripts/Editor/InventoryEntryBackground.ush 및 초기 생성 스크립트의 파라미터/group도 동기화했다. 생성 스크립트는 재실행하지 않았다.

좌표는 기존 glassUV를 기본으로 화면 중심에서 가장자리 방향으로 +/- pixel offset을 적용한다. edgeRadius와 GlassDistortionFalloff, desatMask/backgroundMask를 공유하여 중앙과 진입 전에는 효과가 없고 종료 때도 함께 역재생된다. G는 기본 샘플, R/B는 각각 오프셋된 샘플의 채널이다. 각 오프셋 색에 기존 탈색을 적용한 뒤 채널을 선택하여 완전 탈색에서도 색수차가 사라지지 않게 한다. 이후 밝기 감소와 그리드·스캔라인은 기존 순서로 합성한다.

오프셋 후보마다 CustomStencil을 조회하고 동일 제외 대상이면 CustomDepth/SceneDepth로 visible 여부를 확인한다. 제외 대상이 있는 채널은 기존 채널을 유지해 몸체 색이 배경으로 복제되지 않게 한다. 기존 유리 샘플이 제외 대상으로 차단된 경우 glassUV를 원래 UV로 되돌려 후속 색수차의 기본 좌표도 일치시킨다. ChromaticAberrationPixels=0이면 추가 샘플 루프를 건너뛴다. C++/WBP/시퀀스/새 MI 생성은 없다.

검증: 프로젝트/소스 HLSL 일치 확인, 새 파라미터 입력 연결·MI 값 1.0 조회, 이전 override 보존 비교, 두 에셋 save=true, 최종 HLSL 재조회·diff 검사 완료. 재컴파일 호출 후 셰이더 통계 반환 및 확인한 후속 로그 구간에 신규 Material/Shader 오류 없음. 전체 플랫폼 셰이더 성공이나 시각 검증을 의미하지 않는다. 빌드·자동 테스트·PIE 미실행.

비용: 활성 배경에서 R/B 색 조회 각 1회와 stencil 조회 각 1회 추가, 후보가 제외 대상이면 각각 깊이 조회 2회 추가. 새 PP 패스·RT·CPU Tick은 없다. 실제 GPU 시간은 미측정이다. 백업 Saved/Backups/InventoryGlassChromatic-20261111(두 uasset 및 CustomBefore.ush), 기록 Saved/InventoryGlassChromaticApplied.json.

## 현재 최신: 유리 어항 왜곡 추가

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 승인 범위는 기존 인벤토리 채도·밝기 PP에 약한 유리 어항 왜곡을 추가하는 것이다. 시퀀스·카메라 무빙·UI 배치는 변경하지 않는다.

변경: M_PP_InventoryEntry의 기존 Custom_0, MI_PP_InventoryEntry, Scripts/Editor/InventoryEntryBackground.ush, Scripts/Editor/CreateInventoryEntryBackground.py. 두 Scalar Parameters GlassDistortionStrength=0.025, GlassDistortionFalloff=2를 Custom 입력에 추가하고 Inventory Entry Glass 그룹으로 노출했다. MI에서 실제 두 override를 저장했다. 기존 ScanlineOpacity=0.25, Spacing=5, Thickness=1.5, RefractionDepthBias=0 override는 보존했다. 부모의 기존 밝기/채도 값은 건드리지 않았다.

로직: glassAmount = strength * desatMask * backgroundMask. 기존 aspect 보정 edgeRadius의 falloff 제곱값에 따라 viewport UV를 중앙으로 완만히 압축하여 PostProcessInput0을 재샘플링한다. ViewportUVToSceneTextureUV/ClampSceneTextureUV로 에디터 뷰포트의 버퍼 크기·화면 영역을 변환한다. 화면 중심/배율은 코드에서 새 에셋 경로나 객체 참조로 고정하지 않았으며 수치 조절은 MI 파라미터가 담당한다. Strength=0 또는 진입 전에는 원래 SceneColor를 사용한다. 종료는 기존 age 역재생으로 감쇠한다.

기존 current pixel의 깊이 검사 stencil 제외를 유지하고, 후보 sample 위치의 CustomStencil을 조회한다. 그 위치가 동일 대상이면 CustomDepth/SceneDepth 검사 후 visible actor 여부를 판단하며, 해당하면 원래 색을 써 실루엣 복제를 피한다. sample이 배경이면 color resample 후 기존 탈색·밝기 감소를 적용한다. 십자 그리드 투영·스캔라인은 기존 좌표를 유지하는 독립 합성층이다. 따라서 유리 재질 안의 배경 색과 그리드의 위치 관계는 실제 화면에서 사용자 확인이 필요하다.

검증: 현재 연결 에디터의 프로젝트 경로 확인, 기존 부모/MI 및 스칼라 override 조사, Custom 입력 두 개의 실제 연결·기본값 재조회, MI override 재조회, 두 에셋 저장 true 확인. 최종 재컴파일 후 MaterialStatistics에 유효한 셰이더 통계가 반환됐고 이후 확인한 로그 구간에 추가 Material/Shader 오류가 없었다. 초기 입력을 붙이기 전 일시적인 missing input 경고가 발생했으며 연결 완료 후 재컴파일·저장했다. setter 반환 bool은 False여도 실제 override가 반영돼 있어 결과 getter와 저장 상태로 검증했다. 전체 플랫폼 셰이더 검증·PIE·C++ 빌드·자동 테스트는 수행하지 않았다.

저작 USH는 현재 live HLSL을 기준으로 동기화했으며 과거 USH에 남아 있던 밝기 reveal mask도 이미 적용된 desatMask*backgroundMask와 일치시켰다. 초기 생성 스크립트에는 같은 두 parameter default/group만 추가했다. 기존 그래프 재작성 스크립트는 실행하지 않았다. 백업: Saved/Backups/InventoryGlassDistortion-20261111 (두 uasset, CustomBefore.ush). 적용 기록: Saved/InventoryGlassDistortionApplied.json.

비용: 기존 PP 패스 내 후보 stencil/배경색 조회 추가, 후보가 제외 대상일 때 깊이 조회 2개 추가. 새 PP 패스·RT·MID·CPU Tick은 추가하지 않는다. 미리 가려진 배경 복원이나 확장 배경 렌더링은 하지 않으며 경계 fallback의 시각 이음은 PIE 미검증이다. 실제 GPU 비용·화면 왜곡 품질은 측정/검증하지 않았다.

## 최신: 아웃라인의 소규모 픽셀 필터

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST. 사용자 요청은 귀의 촘촘한 아웃라인 제거 및 동일 증상인 플레이어 머리카락 포함이다.

현재 WBP_InventoryPlayerWidget_Refac CDO의 BodyLeaderMaterial이 /Game/Ter/UI/Style/Materials/M_Inventory_BodyLeaders임을 실제 조회했다. 기존 HLSL은 stencil 중앙/사방 차이를 모두 edge로 처리하므로 작은 투명 틈도 경계가 된다.

1. M_Suget_Ear/M_Suget_Tail의 opacity_mask_clip_value를 0으로 수정했다. Allow Translucent Custom Depth Writes=true는 유지했다. 로컬 엔진 Shaders/Private/DepthOnlyPixelShader.usf에서 Translucent의 clip(MaterialOpacity - GetMaterialOpacityMaskClipValue())를 확인했고, MaterialTemplate.ush의 GetMaterialOpacity는 saturate 결과다. 임계값 0은 opacity 0도 depth silhouette에 포함시킨다. 색·Opacity/Emissive 그래프·블렌드 모드는 변경하지 않았다. 이 설정은 귀·꼬리 깊이 마스크를 거친 전체 메시 윤곽으로 만드는 의도적인 변경이다. 공유 머리카락 머티리얼의 clip은 변경하지 않는다.
2. M_Inventory_BodyLeaders의 기존 Custom_0에 LeaderMath.StableBody를 추가했다. 중심과 사방 반경 1.5px의 stencil 5개를 읽어 coverage 0.7 이상(기본 4/5)으로 outline 전용 body를 판정한다. 중앙과 기존 사방 edge 위치에 같은 필터를 적용해 원래 edge 계산을 대체한다. 리드라인 내부 가림에 쓰는 raw body와 이후 합성 순서는 유지한다.
3. Scalar Parameter OutlineDetailRadiusPixels=1.5 / OutlineDetailCoverage=0.7, 그룹 Inventory Outline Detail을 만들고 Custom inputs DetailRadius/DetailCoverage에 연결했다. 반경 0이면 중심 픽셀만 사용하여 원래 검출 결과로 돌아간다. 런타임 C++·BP·VM/View Binding 수정 및 새 MID/MI 생성은 없다. 기존 실제 BodyLeaderMaterial 참조를 유지한다.

검증: 두 머티리얼 clip=0, depth writes=true 및 세 머티리얼 저장 결과 true 확인. Custom 입력 노드 2개의 실제 연결, 파라미터 기본값, 최종 HLSL 재조회 확인. MaterialEditingLibrary.recompile_material 호출 및 저장 로그 확인. 최종 실행 뒤 확인한 로그 구간에 머티리얼/셰이더 오류는 없었으나 전체 타깃 플랫폼 셰이더 컴파일 보장을 의미하지 않는다. PIE 재생/빌드/자동 테스트 미실행. 귀 첫 저장은 PIE 상태로 실패했고, 이전 허용 범위의 stop_play 후 두 에셋 모두 저장을 다시 완료했다. 에디터는 종료하지 않았다.

비용: 기존 스텐실 읽기 5회에서 필터 활성 시 outline용 약 25회+raw body 1회로 증가하는 정적 후보다. 같은 PP 패스에서 주변 텍스처를 읽으며 새 RT/패스·CPU Tick은 없다. 실제 GPU 시간은 미측정. 적용 범위는 기존 인벤토리 BodyLeaders 머티리얼이다. 실루엣이 가늘거나 근접한 부분은 필터로 더 거칠어질 수 있으므로 반경/coverage를 아티스트가 조절한다.

백업: Saved/Backups/InventorySugetOutlineSilhouette-20261111 및 InventoryOutlineDetailFilter-20261111(CustomBefore.hlsl 포함). 기록: Saved/InventorySugetOutlineSilhouetteBefore.json, InventorySugetOutlineSilhouetteApplied.json, InventoryOutlineDetailFilterApplied.json. 이전 마스킹 문서에서 clip=0.3333 유지 및 clip 미만 미기록에 대한 설명은 이번 변경 이전 이력이다.

## 최신 추가: 스겟 귀·꼬리 제외 마스크

기준 develop / 649007e8a + 미커밋 변경, 2026-11-11 KST.

사용자 승인 범위는 스겟 귀·꼬리의 인벤토리 배경 제외 마스킹이다. 현재 라이브 CDO에서 BP_SugetBot_Renew.SugetMesh의 슬롯 3/4가 M_Suget_Ear/M_Suget_Tail을 직접 사용함을 확인했다. 오래된 HoverHologram 문서의 MI 할당 기록과 현재 실제 연결이 다르므로 현재 CDO/참조 조회를 우선했다. 부모 머티리얼 참조자는 이 BP, SKM_Suget 및 각 MI이며, 같은 스겟 귀·꼬리 에셋 범위이다.

UTerCameraModifier_InventoryEntry는 활성 Suget의 UMeshComponent를 이미 마스크 대상에 포함한다. 누락 원인은 두 반투명 머티리얼의 allow_translucent_custom_depth_writes=false이다. 이 속성만 true로 변경하여 기존 메시 CustomDepth/Stencil 경로에 참여시켰다. C++·PP 마스크 HLSL·BP·ViewModel·View Binding 변경 없음. BlendMode Translucent, MTP_AFTER_DOF, opacity_mask_clip_value=0.3332999945 보존. 각 머티리얼 재컴파일 호출 및 save_loaded_asset=true, 속성 재조회 확인. PIE/빌드 미실행.

백업: Saved/Backups/InventorySugetEarTailMask-20261111. 기록: Saved/InventorySugetEarTailMaskApplied.json. 투명도가 clip 미만인 픽셀의 미기록은 기존 임계 정책이다. 시각 검사에서 더 넓은 제외가 필요하다면 별도 후속 요청 범위로 처리한다. 추가 CustomDepth 쓰기는 머티리얼별 depth pass 참여 비용이 생길 수 있으며 프레임 비용은 측정하지 않았다. 메뉴 종료의 컴포넌트 CustomDepth/Stencil 복원 로직은 기존 것을 그대로 사용한다.

## 확정 요구

카메라의 진입 순간 월드 위치에서 구형 탈색 확산 → 0.n초 뒤 월드 십자 그리드 확산 → Refac 내용 표시.
닷·사각 셀 채움은 사용하지 않는다. 월드 형태를 남기고 명암을 낮춰 배경으로 사용한다.
기본 간격은 100cm다. 조종 캐릭터는 원래 색과 선명도를 유지한다.
기존 UI 카메라 프로필/시퀀스, 위젯 구성·배치는 유지한다. 새 타이포그래피는 범위에 없다.

## 구조와 소유권

TerInventoryScreen의 EntryBackgroundMaterial은 선택적이며 None은 기존 즉시 진입을 보존한다.
카메라 요청과 Super 활성화 후 시작하고 PlayerPanel 초기화/링크 재생은 배경 완료 후 실행한다.
BP Started/Finished가 InventoryPanels 알파·입력을 제어한다. C++은 레이아웃을 생성하지 않는다.
완료 시점은 max(탈색 시간, 그리드 지연+시간)+내용 지연이며 월드 타이머를 사용한다.
PixelFillDelay/Duration 내부 이름은 저장 호환을 위해 유지하되 Details는 Grid Reveal로 표시한다.

TerCameraModifier_InventoryEntry는 소유 PCM의 AddCachedPPBlend에 MID를 제공한다.
CameraComponent에 고정하지 않아 시퀀스 카메라 교체도 따른다. 고정 PP 설정 배열은 초기화 때 만든다.
기존 PlayerPanel BodyStencil이 있으면 공유한다. 없다면 시작 시 1회 사용 번호를 수집하고,
소유 Pawn, Pawn에 재귀적으로 부착된 액터(무기 PresentationActor 포함), GetActiveSuget와
스겟의 부착 액터에서 표시 메시들을 수집한다. 액터 중복을 제거한 뒤 같은 스텐실을 지정한다.
공유 몸체 스텐실이 있는 경우에도 무기/스겟 수집을 생략하지 않는다.
이전 설정은 메시별로 보관하며 자기 번호인 메시만 복원한다.
최초 Refac의 BodyLeaderMaterial=None으로 공유 번호가 0이었던 원인을 해결한다.
매 프레임 메시 수집은 하지 않고 스텐실 번호 변경 시에만 MID setter를 호출한다.
Deactivated는 진입 완료 타이머를 취소하고 modifier에 종료 역재생을 위임한다.
위젯 참조를 끊어 NativeDestruct 이후에도 카메라 소유 modifier가 마무리한다.
modifier는 EntryStartTime부터 경과한 시간을 진입 타임라인 길이로 제한하고 ExitStartAge로 전달한다.
셰이더는 ExitStartAge-(Time-ExitStartTime)을 사용하여 동일 곡선을 역순으로 계산한다.
ExitTimer는 월드 시간 기준이며 완료 시 임시 스텐실 복원, modifier 제거, MID 참조 해제를 수행한다.
종료 중 재진입하면 이전 modifier의 타이머와 마스크를 먼저 정리한 뒤 새 진입을 시작한다.
역재생 중에는 닫힌 패널의 공유 스텐실 대신 자체 소유 스텐실을 유지한다.

## 머테리얼

Time(ignore_pause=false)와 시작 WorldTime으로 진행도를 계산한다. 시간 파라미터는 시작 시 1회 설정한다.
탈색·그리드 확산은 SurfacePosition과 진입 순간 조종 Pawn의 중심 위치 사이의 3D 거리로 계산하는 구형 웨이브다.
시작 시 OwningPlayer.GetPawn().GetActorLocation()을 WaveOriginWorld에 한 번 설정한다.
Pawn이 없으면 월드 확산 효과를 시작하지 않고 기존 즉시 UI 진입 경로를 사용한다. EntryWaveRadiusWorld 기본 반경은 10000cm이며
그리드는 반경 밖을 채우지 않는다. 탈색은 마지막 min(SkyFadeDuration, DesaturationDuration) 구간에
화면 가장자리부터 안쪽으로 비네팅형 마스크를 부드럽게 확장한다. UV는 이 마무리용 마스크에만 사용한다.
월드 구형 마스크와 max로 결합하며, 완료 프레임에 전체 마스크를 강제로 켜는 분기는 없다.
탈색 시간이 끝나면 하늘/원거리까지 자연스럽게 1에 도달한다. 전체 UI 진입 시간은 그대로다.
캐릭터/무기/스겟 제외 마스크는 최종 탈색 마스크 이후에도 적용한다.
WaveSoftnessWorld는 진행 중 구 경계 폭(cm)이다.
십자 위치는 AbsoluteWorldPosition을 지배적 표면 노멀의 평면으로 투영해 월드에 고정한다.
GridSpacingWorld=100, CrossArmLengthWorld=6, CrossLineWidthWorld=0.8 기본값이다.
십자 두 직사각형의 거리장과 fwidth로 가장자리를 처리한다. 하늘은 표면 패턴에서 제외한다.
Stencil 일치 + CustomDepth/SceneDepth 비교로 보이는 조종 캐릭터를 제외한다.
원래 씬 → 탈색 → 월드 밝기 배율 → 십자 색 합성 순서다. 단색 전체 배경으로 교체하지 않는다.
그 뒤 화면 좌표 기반의 가로 스캔라인을 합성한다. 스캔라인도 깊이 검사를 거친 기존 제외 마스크를 공유한다.
반복 사각파를 픽셀 footprint에 대해 적분하여 얇은 선의 계단 현상을 줄인다.
간격/두께는 렌더 해상도 기준 픽셀 단위이며 간격 최소 2px, 두께는 0~간격으로 제한한다.
별도 텍스처 샘플·PP 패스·CPU Tick 없이 같은 셰이더에서 계산한다.
색상·간격·두께·강도는 Inventory Entry Scanlines 그룹에 노출한다.
스캔라인 강도에 desat 진행도를 곱하므로 진입/종료 및 pause 동작도 기존 시간축을 따른다.
완료 후에도 인벤토리가 열려 있는 동안 배경 유지를 위한 PP 패스는 계속 필요하다.
노멀 경계에는 투영 축 이음새가 있을 수 있다. 열린 도중 Pawn/메시/무기/스겟 교체는 별도 미지원이다.

## 에셋

UI/Style/Materials/M_PP_InventoryEntry 및 Instances/Inventory/MI_PP_InventoryEntry.
DA_HUDTestExtensions의 Menu.Inventory 참조만 WBP_InventoryScreen_Refac으로 변경한다.
태그·다른 확장·우선순위는 유지한다. 런타임 에셋 경로 하드코딩은 없다.
편집 전 최신 Refac과 확장 에셋은 Saved/InventoryEntry_Backup에 보존했다.
Scripts/Editor/CreateInventoryEntryBackground.py는 초기 작성/초안 이식용이며 완성본 재실행은 거부한다.

## 2026-11-11 — 현재 밝기 마스크

기준: develop / 649007e8a, 미커밋 포함. 승인 범위는 인벤토리 배경 밝기 추가다. 변경 대상은 /Game/Ter/UI/Style/Materials/M_PP_InventoryEntry의 MaterialExpressionCustom_0 한 곳이다. AssetRegistry의 부모 참조자는 기존 MI_PP_InventoryEntry 하나로 확인했다.
기존 worldColor의 lerp alpha=reveal을 desatMask * backgroundMask로 교체했다. worldDesatMask와 skyMask의 합성 결과를 재사용하므로 밝기 감소는 탈색 확산 및 종료 역재생과 같은 시간축을 따른다. WorldBrightness는 기존 MI 값 0.6을 유지한다. 그리드·스캔라인은 기존 순서대로 후합성한다. 추가 PP 패스, 텍스처 샘플, MID 생성이나 CPU 프레임 갱신은 없다. 성능 수치는 측정하지 않았다.
저스트 회피는 별도 청색 tint 방식임을 확인했고 그 에셋은 변경하지 않았다. C++/WBP/ViewModel/View Binding 변경은 없다. 백업: Saved/Backups/InventoryEntryBrightness-20261111/M_PP_InventoryEntry.uasset.
검증: 수정 HLSL 재조회, 머티리얼 재컴파일, save_packages 반환 True 및 저장 로그 확인. 기존 사용자 PIE는 그대로 두었으며 시각적 런타임 검증은 미실행이다.
