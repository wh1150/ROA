# 수겟 홀로그램·부유 추진광 AI 인수인계

기준: `develop` / `2a037b911`의 미커밋 작업 트리, 2026-11-09 (KST).

- `/Game/Ter/Suget/SkeletonRenew/BP_SugetBot_Renew`의 `SugetMesh`는 `_EmoRig/SKM_Suget`을 사용한다. `Ear_Hologram` 및 `Tail_Hologram` 슬롯에 각각 `MI_SugetEar_Hologram`과 `MI_SugetTail_Hologram`을 할당했다. 기존 UV 기반 스캔라인과 백색 끝이 귀·꼬리의 메시 변형을 따른다.
- BeginPlay에서 `GetSugetMesh`를 부모로 사용하는 `SpawnSystemAttached` 다섯 개를 실행한다. `SnapToTarget`은 소켓 위치와 회전을 따르며 메시 배율을 상쇄한다. Niagara 컴포넌트는 부모 컴포넌트의 소유 액터에 생성된다. 소켓별 연결은 01 문서를 참조한다.
- 두 Niagara 시스템은 Local Space CPU 이미터와 이미터 기준 Mesh Renderer를 사용한다. `M_SugetHoloSocket`은 발광 링과 움직이는 눈금을, `MI_SugetHoverJet`은 흐르는 플룸과 IOR 굴절을 제공한다. 모션은 머티리얼 시간으로 계산한다. BP Tick, Niagara 파티클 스폰, 광원 액터가 없다. 비용을 검토할 때는 수겟당 다섯 시스템 인스턴스와 반투명 오버드로를 확인한다.
- `BP_SugetHoverJet`은 이전 방식의 독립 프로토타입이다. 현재 수겟 BP는 새 Niagara 시스템을 직접 참조한다.
- 기존 스켈레톤 `Boost_L_Socket`, `Boost_R_Socket`은 `Body` 상대 위치가 원점이었다. `_EmoRig/SKM_Suget`에서 `LED_Emissive` 하부 좌우 면의 표면을 샘플링하고, 레퍼런스 포즈의 `Body` 로컬 공간으로 변환했다. 해당 메시에 `FX_Boost_L_Socket`, `FX_Boost_R_Socket`을 추가했다. 상대 위치는 각각 `(5.541, -4.901, -7.774)`과 `(-5.541, -4.901, -7.774)`이며 기존 좌우 분사 회전을 복사했다. 추진 Niagara 두 노드는 새 메시 소켓을 사용한다.
- 이후 사용자가 보정한 메시 소켓의 최신 위치와 회전을 `Boost_L`, `Boost_R` 본으로 옮겼다. Blender 사본을 내보낼 때 UE와 Blender의 Y축 반전을 적용했다. Unreal `SkeletonModifier`로 기존 메시와 스켈레톤에 본만 추가했다. 원래 소켓 이름을 유지하면서 새 본의 원점에 재부착했으므로 BP의 Niagara 참조는 그대로 쓸 수 있다. 새 본에는 스킨 가중치를 추가하지 않았다.
- `NS_SugetHoverBoost`의 두 Plane은 Roll -90도에서 UV V=0 가장자리가 로컬 Z 음수 쪽이다. V=0 쪽이 추진광 시작점이므로, 피벗 `-9.5cm`는 시작점을 원점에서 `-19cm`로 밀었다. 로컬 Z 피벗을 `+9.5cm`로 저장해 시작점 0, 끝점 +19cm로 맞췄다. 부스트 본의 로컬 +Z가 몸체 기준 아래를 향한다.
- 후속 보정에서 하부 몸체와 LED 표면에 광선 교차를 계산했다. `L_HUDTest`의 메시 배율 1.38125에서 시작부 폭을 따라 샘플링한 최대 양의 교차 거리는 약 0.65cm였다. 두 렌더러의 로컬 Z 피벗을 `+10.6cm`로 조정해 시작점 +1.1cm, 끝점 +20.1cm로 맞췄다.
- 최신 Desktop Blender 원본의 `plug_bot_L/R`은 `Body` 자식이다. 두 본의 위치와 회전을 기존 호환 export rig의 단위로 옮겨 `SKM_Suget_BoostParented.blend`와 FBX를 생성했다. 임시 FBX 임포트에서 기존 26개 본의 부모와 로컬 기준 포즈, 다섯 슬롯의 삼각형 개수와 정점 위치를 비교한 뒤 기존 메시 경로에 실제 재임포트했다. `FX_Boost_*_Socket`의 메시 공간 변환을 새 부모의 로컬 공간으로 환산해 추진광 위치·회전을 보존했다. 기존 본과 스킨 가중치는 호환 export rig에서 가져왔다.
