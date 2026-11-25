# 협공 비트 모델

기준일: 2026-10-22. Blender MCP로 제작한 테스트 모델이다.

## 에셋

- 원본 메시: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/SK_CoopBits`
- 새 메시: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/Model/SK_CoopBits_Blade`
- 한 비트 Static Mesh: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/Model/SM_CoopBit_Blade`
- 공유 스켈레톤: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/SKEL_CoopBits`
- 전방 부메랑 미리보기 복사본: `/Game/Ter/Player/Combat/CooperativeAttack/Rig/Model/A_Coop_ForwardFan_BladePreview`
- Blender 원본과 FBX: `SourceArt/CooperativeAttack/CoopBitsModel/CoopBits_Blade.blend`, `SK_CoopBits_Blade.fbx`

기존 메시·애니메이션을 교체하지 않고 별도 테스트 메시와 미리보기 애니메이션으로 저장했다. 미리보기 복사본은 기존 전방 부메랑에 새 메시를 지정한 것이다. 게임 내 표시 장치의 메시 교체나 칼날 켜기·끄기 이벤트 연결은 이번 모델 제작에 포함하지 않았다.

`SM_CoopBit_Blade`는 중앙 비트(`bit_b`)를 크기 변경 없이 분리한 Static Mesh다. 칼날 포함 크기는 약 54.98×12.09×4.80cm이며, 피벗은 해당 본의 기준 위치다. Body·Trim·Blade_B 세 재질 슬롯과 기존 칼날 표시 재질을 유지한다. 원본 Skeletal Mesh는 변경하지 않았다. FBX는 `SourceArt/CooperativeAttack/CoopBitsModel/SM_CoopBit_Blade.fbx`이며, Blender 파일에는 `CoopBit_Static` 컬렉션에 별도로 보관한다. 겹침 방지를 위해 해당 오브젝트는 뷰포트·렌더에서 숨겨두었다.

## 형태와 리깅

- 비트 세 개는 동일 디자인의 금속 몸체·상단 장갑·초록색 에너지 칼날로 구성한다.
- 원본처럼 X축을 따라 일자로 합쳐진 기준 자세를 유지한다.
- 본은 `root` 아래 `bit_a`, `bit_b`, `bit_c`이며 기준 위치는 X=-40, 0, +40cm다.
- 각 비트 정점은 해당 본에 100% 연결한다. 추가 본은 없다.
- 원본 전체 크기는 120×12×12cm다. 새 몸체만의 크기는 약 119.86×7.39×4.80cm다. 지지대 두께를 이전 11.80cm에서 4.80cm로 줄였다.
- 칼날은 사용자가 보라색으로 표시한 영역처럼 지지대 아래에서 이어져 앞쪽으로 둥글게 올라오는 윤곽이다. 색은 기존 초록색을 유지한다. 칼끝은 몸체보다 길이 방향으로 약 15cm 돌출된다.
- 칼날 포함 전체 크기는 약 134.98×12.09×4.80cm다. 합체 상태의 칼날 겹침은 허용한다.

## 재질

| 메시 슬롯 | 재질 인스턴스 | 역할 |
|---|---|---|
| Body | MI_CoopBitBody | 짙은 금속 몸체 |
| Trim | MI_CoopBitTrim | 밝은 금속 장갑 |
| Blade_A | MI_CoopBitBlade_A | bit_a 칼날·발광 연결부 |
| Blade_B | MI_CoopBitBlade_B | bit_b 칼날·발광 연결부 |
| Blade_C | MI_CoopBitBlade_C | bit_c 칼날·발광 연결부 |

재질은 모두 새 메시와 같은 `Rig/Model` 폴더에 있다. 칼날 마스터 `M_CoopBitBlade`는 Additive·Two Sided·Unlit 펄스 재질이다. `MI_CoopBitBlade_A/B/C`의 부모는 공용 인스턴스 `MI_CoopBitBlade_Base`이며, 세 칼날 공통 값은 Base에서 한 번에 조절한다. 비트별로 다르게 할 값만 자식 인스턴스에서 덮어쓴다.

- `BladeAmount=0`: 칼날과 발광 연결부를 완전히 숨긴다.
- `BladeAmount=1`: 칼날을 모두 표시한다.
- 0~1 중간값: 길이 방향 UV를 따라 칼날을 드러낸다. 실제 지오메트리가 늘어나는 방식은 아니다. 드러나는 앞머리는 `FrontWidth`·`FrontIntensity`만큼 밝게 표시한다.
- `BladeColor`, `EmissionStrength`: 칼날 색과 발광 강도.
- 버텍스 컬러 R(가장자리 0 → 능선 1)로 가장자리를 흐리게 한다(`EdgeFalloff`, `EdgeMin`). A=1은 칼날 본체, A=0은 외곽 광채, B=1은 하우징 발광 라인이다.
- 세 번째 UV `CenterUV`: X는 `Blade_Base`(0) → `Blade_Tip`(1), Y는 두 소켓을 잇는 선에서의 거리(10cm 단위)다. FBX→UE 변환에서 V가 `1-v`로 뒤집히므로 머티리얼에서 `1-Y`를 쓴다.
- 내부 무늬는 노이즈 텍스처 없이 사인파를 서로 비틀어 만든 물결무늬(caustic) 선이다(`CausticScale`, `CausticSpeed`, `CausticSharpness`, `CausticIntensity`). 바탕 밝기는 `BodyBrightness`다. 픽셀 텍스처 샘플은 0개다.
- 심지는 `CenterUV` 기준 물결선이다(`CoreWaveFrequency`, `CoreWaveSpeed`, `CoreWaveAmplitude`, `CoreWidth`, `CoreIntensity`). 뿌리와 칼끝에서는 진폭이 0이다. 위상이 다른 가는 필라멘트 두 줄이 함께 꼬인다(`FilamentWidth`, `FilamentIntensity`).
- 칼날 테두리는 버텍스 컬러 R이 작은 쪽을 밝힌다(`RimWidth`, `RimIntensity`). 날 쪽(중심선 아래)은 전부, 등 쪽은 `SpineRimAmount`(기본 0.25)만큼만 밝힌다. 외곽 광채는 심지 물결을 따라가는 부드러운 띠이고, 메시 가장자리에서 0이 된다(`HaloColor`, `HaloWidth` cm, `HaloFalloff`, `HaloOpacity`).
- 윤곽(정점)은 움직이지 않는다. 움직임은 내부 무늬·심지·필라멘트에만 있다. Translucent는 칼날과 외곽 광채 껍질의 그리기 순서가 꼬여 칼날이 가려지므로 Additive를 쓴다(`BodyOpacity`·`CausticOpacity`·`RimOpacity`는 Additive에서 쓰이지 않는다).
- `FlickerAmount`·`FlickerSpeed`로 전체 밝기를 흔든다. 모든 움직임은 머티리얼 시간으로 계산하며 코드에서 매 프레임 파라미터를 보내지 않는다.

비트별 외형 변형은 `SM_CoopBit_Blade_A/B/C`다. 같은 재질 슬롯·`Blade_Base`/`Blade_Tip` 소켓·피벗을 쓰며, 칼날은 실용 나이프형이다(A 드롭 포인트, B 업스웹, C 클립 포인트). 등은 곧고 배는 볼록하며, 능선을 날 쪽으로 더 넓게 잡아(`grind` 0.4, 등 쪽 0.55) 연마 경사면을 만든다, 그 바깥에 약 1.4배 넓은 외곽 광채 껍질이 있다. Nanite는 끈다(반투명 재질 미지원). Blender 원본은 `Saved/Modeling/SM_CoopBit_Blade.blend`의 `CoopBit_Variants` 컬렉션이다. `BP_CoopBit`의 Class Defaults → `Cooperative Attack | Bit` → `Bit Meshes`에 0=a, 1=b, 2=c 순서로 지정하면 `InitializeBit`가 `OnBitInitialized` 전에 해당 메시로 바꾼다. 비우면 Mesh 컴포넌트의 메시를 그대로 쓴다.

세 칼날 인스턴스를 분리했으므로 비트별로 설정할 수 있다. 런타임에는 `ATerCooperativeBitActor.InitializeBit`가 Blueprint의 비트별 재질 설정 이후 `Blade_B` 슬롯에 Dynamic Material Instance를 한 번 생성하고 `BladeAmount=0`으로 시작한다. 준비 시작과 공격 시작에는 목표값을 1로 바꿔 칼날이 나타나고, 합체 복귀가 끝나 완전 대기(`Idle`)가 되면 목표값을 0으로 바꿔 사라진다. 0↔1 전체 전환 시간은 `BP_CoopBit`의 Class Defaults → `Cooperative Attack | Blade` → `Blade Transition Duration`에서 초 단위로 조절한다(기본 0.15초, 0이면 다음 업데이트에서 즉시 전환). 전환 도중 방향이 바뀌면 현재 값에서 이어간다. 준비 완료·공격·복귀 중에는 켜 둔다. 기존 협공 액터의 `ApplyRig` 업데이트에서 전환 중에만 값을 갱신하고, 목표값에 도달하거나 DeltaSeconds가 0이면 파라미터를 재전송하지 않는다. 별도 비트 Tick은 추가하지 않는다. 머티리얼 에셋의 기본값은 1이다.

Blender에서도 각 `Blade_A/B/C` 재질의 Shader Editor에 있는 `BladeAmount` Value 노드로 표시를 조절할 수 있다. 저장된 기본 자세는 일자이며 칼날은 켜져 있다.

## 편집과 확인

- Blender에서 모델 수정 후 메시·Armature만 FBX로 내보낸다. 미리보기 카메라·조명·참고용 원본은 제외한다.
- `import_unreal.py`는 새 테스트 메시만 재임포트하고 기존 스켈레톤과 재질을 연결한다. 플레이 종료 상태에서 실행한다.
- 기존 스켈레톤의 기준 자세를 갱신하지 않고, 애니메이션·물리 에셋·FBX 재질을 새로 가져오지 않는다.
- `create_coop_bits.py`와 `setup_unreal_materials.py`는 최초 제작용 스크립트다. 기존 모델·재질이 있는 상태에서 그대로 재실행하지 않는다.

본 이름·계층·기준 Transform, 정점의 단일 본 웨이트, 재질 슬롯과 UV 표시 범위를 확인했다. 전방 부메랑·몸 주변 회전·중앙 연타는 각 0·0.3·0.6초에서 원본 메시와 새 메시의 평가된 본 자세가 일치했다. Blender의 칼날 켜짐·꺼짐 이미지를 확인했다. Unreal의 실제 플레이 중 외형·칼날 전환은 검증하지 않았다. 프로젝트 빌드는 실행하지 않았다.
