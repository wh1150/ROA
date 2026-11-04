# 입장 배경 설계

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
