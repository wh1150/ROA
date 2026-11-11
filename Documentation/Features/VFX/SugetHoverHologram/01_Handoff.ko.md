# 수겟 홀로그램·부유 추진광 인수인계

기준: `develop` / `2a037b911`의 미커밋 작업 트리, 2026-11-09 (KST).

`BP_SugetBot_Renew`를 사용하는 레벨에서 Play를 시작하면 `SugetMesh`의 다섯 소켓에 Niagara가 붙는다. 귀와 꼬리 표면에는 청록 스캔라인 머티리얼 인스턴스를 적용했다.

| 소켓 | Niagara 시스템 |
| --- | --- |
| `Ear_1_L_Socket`, `Ear_1_R_Socket`, `Tail_01_Socket` | `NS_SugetHoloSocket` |
| `FX_Boost_L_Socket`, `FX_Boost_R_Socket` | `NS_SugetHoverBoost` |

시스템과 머티리얼은 콘텐츠 브라우저의 `/Game/Ter/Suget/Effects/HoverHologram`에 있다. 연결은 BP의 Event Graph에서 BeginPlay에 연결된 `SpawnSystemAttached` 노드에서 확인한다. 효과 위치와 회전은 스켈레탈 메시 소켓에서 조정한다. 귀·꼬리의 색과 줄무늬는 각 인스턴스의 `HoloColor`, `Brightness`, `ScanDensity`에서 조정한다. 추진광은 `MI_SugetHoverJet`의 `JetTint`, `Brightness`, `OpacityStrength`, `FlowSpeed`, `Distortion`을 사용한다.

추진광을 구동하는 본은 `_EmoRig/SKM_Suget`의 `Body` 아래에 있는 `plug_bot_L`, `plug_bot_R`이다. 각 `FX_Boost_*_Socket`은 발광부에서 보정한 위치와 회전을 유지한다. 플레이에서 수겟을 기울이거나 움직여 양쪽 추진광이 발광부를 따라오는지 확인한다. 재임포트 원본은 프로젝트의 `SourceArt/SugetBoostRig/SKM_Suget_BoostParented.fbx`이며 같은 폴더에 Blender 사본이 있다.

추진광 길이를 바꿀 때는 Mesh Renderer의 Y 배율과 로컬 Pivot Offset을 함께 조정한다. 현재 두 Plane은 길이 19cm, 로컬 Z 피벗 `+10.6cm`다. 밝은 쪽 가장자리는 소켓에서 분사 방향으로 1.1cm 떨어져 몸체 표면에 여유를 둔다.
