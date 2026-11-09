# Ribbon 무기 트레일 제작·점검 가이드

기준일: 2026-11-09. Ter의 무기 트레일 코드와 SilverArc 제작 기록을 대조하고, Tunable 및 SilverArc Strong의 현재 에셋 설정을 조회했다. 11-05에 기록한 빗살 현상은 이번에 플레이로 재검증하지 않았다. 아래 원인 후보를 확정된 해결법으로 취급하지 않는다.

## 1. 형태부터 만든 뒤 연출을 더한다

처음에는 단색 리본 하나로 경로와 연결 상태를 확인한다. 경로가 안정된 뒤 면, 외곽선, 끝단 마스크, 감쇠를 순서대로 추가한다. 여러 효과를 동시에 켜면 기하 문제와 밝기 문제를 구분하기 어렵다.

- **면**: 검이 지나간 영역을 옅게 채운다.
- **외곽선**: 진행 방향과 호의 윤곽을 읽게 한다.
- **감쇠**: 남아 있는 입자의 밝기·투명도를 줄인다.
- **끝단 마스크**: 리본의 시작과 끝을 부드럽게 닫는다.

머티리얼이 보이는 폭을 바꾸는 것과 실제 리본 폭을 바꾸는 것은 다르다. 머티리얼로 영역을 숨겨도 리본의 삼각형과 연결 구조는 그대로 남는다.

## 2. Ter의 샘플 전달 구조

`UTerAnimNotifyState_WeaponTrail`의 `OverrideSystem`을 지정하면 해당 Niagara를 사용한다. 비워 두면 무기 `UTerWeaponTrailComponent.TrailSystem`을 사용한다.

컴포넌트는 Notify별 Niagara 인스턴스를 만들고, 이전 업데이트 이후의 검 경로를 오래된 샘플부터 전달한다.

| 파라미터 | 타입 | 의미 |
|---|---|---|
| `User.BladeBaseSamples` | Position 배열 | 샘플별 검 시작 위치 |
| `User.BladeTipSamples` | Position 배열 | 샘플별 검 끝 위치 |
| `User.BladeSampleAges` | Float 배열 | 현재 프레임 안에서 각 샘플이 이미 지나온 시간(초) |
| `User.BladeSideSamples` | Vector 배열, 선택 사항 | 샘플별 정규화된 `Tip - Base` 방향 |

네 배열은 같은 인덱스가 같은 시점의 검을 가리켜야 한다. 위치는 월드 공간이며, Position 배열과 Vector 배열을 혼동하지 않는다.

기존 변환 도구의 구성은 다음과 같다.

1. `SpawnPerUnit`을 비활성화한다.
2. `SpawnPerFrame`으로 Tip 배열 길이만큼 생성한다.
3. 배열을 `Direct Set` 방식으로 ExecIndex에 맞춰 읽는다.
4. Initialize 이후 Position과 Age를 샘플 값으로 설정한다.
5. 샘플별 방향을 RibbonFacing에 기록하고 렌더러는 `CustomSideVector`를 사용한다.
6. 샘플이 이미 위치와 Age를 가지므로 `NoInterpolation`을 사용한다.

이는 **Ter의 샘플 배열 방식에 대한 설정**이다. 다른 리본에서 SpawnPerUnit이나 엔진 보간이 항상 잘못된 것은 아니다.

배열은 다음 프레임 시작에 비워 중복 생성을 막는다. Notify가 끝나면 Deactivate하고 기존 입자는 수명에 따라 끝나게 한다. 유한 수명과 종료 시 기존 입자를 살려 두는 Niagara 설정이 필요하다.

## 3. 호 형태에서 특히 주의할 부분

### 경로 샘플과 렌더링 분할은 역할이 다르다

컴포넌트 기본값은 `SampleRate = 240 Hz`, `MinSampleSpacing = 2 cm`다. 이는 현재 코드의 기본값이지 모든 공격에 적합한 권장값은 아니다.

- 경로 샘플: 실제 검 위치와 방향을 얼마나 자주 얻는가.
- 길이 방향 Tessellation: 샘플 사이 리본을 얼마나 세분화하는가.
- `Width Segmentation Count`: 리본 폭 방향을 얼마나 나누는가.

분할을 늘려도 잘못된 샘플 순서나 급격한 방향 변화는 고쳐지지 않는다. 먼저 저속·고속 공격, 역방향 회전, 낮은 FPS에서 경로와 방향을 확인한다.

폭을 크게 늘리면 굽은 경로 안쪽의 삼각형이 압축되거나 겹칠 수 있다. 강 버전은 직선에서 보기 좋은 폭만으로 결정하지 말고 가장 작은 회전 반경에서도 확인한다.

### 방향은 샘플별로 전달한다

한 프레임의 소켓 방향을 그 프레임의 모든 샘플에 재사용하면 호 구간의 방향이 계단처럼 바뀔 수 있다. Ter는 샘플별 `Tip - Base`를 사용한다. 소켓 위치, 방향 반전, 길이가 거의 0인 샘플도 함께 확인한다.

### 검 끝 경계를 고정하고 손잡이 방향으로 폭을 늘린다

참고 에셋은 `/Game/Ter/Player/VFX/Attack/Trail/NS_WeaponTrail_Test_Tunable`이다. 평면 리본은 입자 위치를 중심으로 양쪽에 폭의 절반씩 펼쳐진다. 입자 중심을 검 끝에 두면 폭을 키울 때 검 끝 바깥으로도 리본이 늘어난다. 중심을 손잡이 쪽으로 폭의 절반만큼 옮기면 바깥쪽 경계가 검 끝에 맞는다.

1. Niagara의 **User Parameters**에 Float 타입의 `Thickness`를 추가한다. 그래프에서는 `User.Thickness`로 연결한다. 단위는 월드 공간 기준 cm이며, 입력값은 0 이상을 사용한다.
2. 각 리본의 **Particle Spawn → Initialize Particle**에서 `Particles.RibbonWidth`를 설정한다. 참고 에셋의 `Trail_Main_Line`은 `User.Thickness`를 그대로 쓰고, `Trail_Dark`는 그 값의 2/3를 쓴다.
3. Tip 위치와 Facing을 기록한 뒤 **Particle Spawn** 끝에 `Set (Particles) Position`을 추가한다. 같은 ExecIndex의 Base 위치를 읽고 아래 계산을 적용한다. 위치 덧셈에는 `Add Vector to Position`을 사용한다.

   ```text
   HandleDirection = SafeNormalize(BladeBaseSample - BladeTipSample)
   CenterOffset = HandleDirection * (Particles.RibbonWidth * 0.5)
   Particles.Position = AddVectorToPosition(Particles.Position, CenterOffset)
   ```

4. Ribbon Renderer는 **Shape = Plane**, **Facing Mode = CustomSideVector**로 설정하고 `Particles.RibbonFacing`에 샘플별 `Tip - Base` 방향을 사용한다. 중심 보정에는 레이어마다 실제 `Particles.RibbonWidth`를 사용해야 폭이 다른 리본도 같은 검 끝을 공유한다.

에셋 기본 폭은 Niagara의 User Parameters에서 조절한다. 공격마다 다른 값을 쓰려면 생성된 Niagara 컴포넌트에 `Set Niagara Variable (Float)`로 `User.Thickness`를 첫 샘플 생성 전에 설정한다. 이 구성은 생성 시점에 폭과 중심을 함께 계산하므로 이후 값을 바꾸면 새 샘플부터 적용된다. 수명에 따라 폭을 바꾸는 모듈을 추가할 경우에는 새 폭에 맞춰 원래 Tip 위치를 기준으로 중심도 다시 계산해야 한다.

참고 에셋에서 별도로 노출된 `User.Lifetime`(Float, 초), `User.TrailColor`(Linear Color), `User.ParticleColor`(Linear Color)는 각각 수명, 리본 색상, 스파크 색상 조절에 사용한다. 새 에셋에서 색상을 노출할 때는 리본과 스파크가 실제로 사용하는 렌더러 또는 머티리얼 입력까지 연결하고, 각 색을 따로 바꿔 확인한다.

2026-11-09 조회에서 위 네 제어 파라미터의 노출과 리본의 CustomSideVector/NoInterpolation 설정을 확인했다. `User.TrailWidth`도 추가로 노출돼 있었지만, 이번 조회에서는 그 용도와 입력 연결을 재검증하지 않았으므로 `User.Thickness`와 동일한 제어라고 가정하지 않는다. 폭·경계 확인 수치는 아래의 기존 제작 검증 기록이며 이번에 다시 측정한 결과는 아니다.

참고 에셋은 `Thickness` 90과 150에서 Niagara Sim Cache로 확인했다. 메인 폭은 90에서 150으로, 보조 폭은 60에서 100으로 바뀌었고 두 레이어의 검 끝 경계는 같은 위치에 유지됐다. 새 에셋은 실제 공격의 작은 호와 큰 호에서도 검 끝 정렬과 손잡이 쪽 리본 겹침을 확인한다.

### 연결 순서는 별도로 확인한다

생성 순서, 배열 순서, 시간 순서는 서로 같은지 확인해야 한다. SilverArc Strong은 현재 조회에서도 `Particles.Age`를 연결 순서로 사용한다. **기존 제작 기록에서는 이 변경만으로 빗살 현상이 해결되지 않았다.**

Age도 입력이 불연속이거나 중복되면 안전한 순서를 보장하지 못한다. 연결 순서 변경을 만능 해결법으로 사용하지 않는다.

## 4. UV와 머티리얼

### 길이 U와 폭 V의 역할을 분리한다

SilverArc의 기존 머티리얼 제작 기록에서는 UV0의 U를 전체 길이, V를 폭 방향 프로필로 사용하고 V=0.5를 윤곽 기준으로 면을 펼쳤다. 이번 조회에서는 머티리얼 그래프 전체를 재검증하지 않았다. 렌더러의 실제 폭 경계와 마스크상의 윤곽이 같다고 가정하면 안 된다.

| UV 모드 | 특징 |
|---|---|
| `ScaledUniformly` | 구간 개수 기준으로 전체 길이에 펼친다. 구간 길이가 다르면 밀도가 달라질 수 있다. |
| `ScaledUsingRibbonSegmentLength` | 실제 구간 길이를 반영해 전체 리본에 한 번 펼친다. |
| `TiledOverRibbonLength` | TilingLength에 따라 반복한다. |

2026-11-09 조회한 SilverArc Strong의 두 리본은 UV0가 `ScaledUsingRibbonSegmentLength`이며 Offset=(0,0), Scale=(1,1), 양 끝은 Locked다. **이 모드에서 TilingLength를 조절하는 것은 반복 띠의 해결책이 아니다.** Tunable의 메인 리본은 TiledOverRibbonLength이므로 서로 같은 UV 설정이라고 가정하지 않는다.

면과 외곽선은 UV 좌표계와 기준 위치를 맞춘다. 머티리얼에 반복 연산이 없더라도 잘못 연결된 기하나 입력 데이터 때문에 반복 무늬처럼 보일 수 있다.

### Age는 우선 감쇠에만 사용한다

형태를 안정시키는 단계에서는 Age로 폭·위치·왜곡을 동시에 움직이지 않는다. 기존 SilverArc 머티리얼 제작에서는 Age를 투명도 감쇠에 사용했다. 이것이 Niagara 전체에서 폭 변화가 없다는 증거는 아니다. 현재 그래프의 Age 사용처와 Initialize/Particle Update의 폭 관련 모듈을 별도로 확인한다.

샘플 Age는 초 단위이고, 머티리얼의 ParticleRelativeTime은 정규화된 수명이다. 프레임 경계에서 Age가 이어지는지, NormalizedAge가 생성 직후 어떻게 초기화되는지, 이후 업데이트가 값을 다시 덮어쓰는지 확인한다.

### 색상과 밝기의 관리 위치

SilverArc 약·중·강의 기존 구성은 `User.Color`(Linear Color)를 리본 렌더러의 Material Parameter Binding으로 머티리얼 `Tint`에 전달하고, 단계별 Intensity는 전용 MI에서 관리하는 방식이다. 2026-11-09에는 Strong의 두 리본에서 이 바인딩과 Body/Edge MI 연결을 확인했다. 약·중의 전체 그래프는 이번에 재조회하지 않았다.

- Niagara User Parameters: 시스템 기본 색상.
- 생성된 Niagara 컴포넌트의 `Set Niagara Variable (Linear Color)`: 해당 인스턴스의 색상 변경.
- 단계별 MI: 면의 Opacity, Intensity, 외곽선의 EdgeBand 등.

현재 공격 Notify에 별도의 색상 입력 필드를 추가한 것은 아니다. 기존 제작 당시 `User.Color`의 Alpha는 머티리얼 Opacity에 연결하지 않았으므로 RGB 조절용으로 사용했다. 현재 머티리얼 그래프를 확인하지 않고 Alpha가 투명도를 제어한다고 가정하지 않는다.

가산 합성은 겹치는 부분이 더 밝아진다. 따라서 기하 겹침을 감추기보다 강조할 수 있다. 노출 보정도 밝기 대응이며, 리본이 갈라지는 문제의 해결책은 아니다. 노출 보정은 기존 EyeAdaptationInverse 연결을 확인해 중복 적용하지 않는다.

## 5. 빗살 현상 점검 순서

한 번에 한 조건만 바꾸고 같은 공격·카메라·속도로 비교한다.

1. **면과 외곽선을 따로 표시한다.** 문제가 어느 렌더러에서 나오는지 찾는다.
2. **단색·고정 불투명도 마스크로 비교한다.** 프로필, Age 감쇠, 노이즈를 제외해도 갈라지면 기하 쪽을 우선 확인한다.
3. **Age 감쇠만 비교한다.** 차이가 크면 샘플 Age와 NormalizedAge의 프레임 경계를 기록한다.
4. **Position·Facing·Width·Age를 함께 확인한다.** 특히 한 프레임의 마지막 샘플과 다음 프레임의 첫 샘플을 비교한다.
5. **폭을 줄여 비교한다.** 폭을 줄일 때만 개선되면 곡률에 따른 압축·겹침과 방향 보간을 확인한다.
6. **마지막으로 Tessellation을 비교한다.** 분할 수 증가만으로 원인을 확정하지 않는다.

`ter.WeaponTrail.DebugSamples 1`은 현재 코드의 경로 디버그 표시다. 확인 후 0으로 되돌린다. 샘플 선이 정상이어도 렌더링된 리본이 정상이라는 뜻은 아니다.

### 기존 미해결 기록과 현재 조회

- Strong에서 호를 따라 밝은 빗살 패턴이 관찰됐다.
- 연결 순서를 Age로 바꾼 뒤에도 사용자가 같은 현상을 확인했다.
- 당시 머티리얼 점검에서는 반복 텍스처가 없고, U의 sin 마스크는 전체 길이에 한 번 적용하는 끝단 형태였다. 현재 그래프의 동일성은 이번에 재검증하지 않았다.
- 폭·방향 보간/삼각형 겹침, 프레임별 Age 단차는 **원인 후보**다. 아직 재현 데이터로 확정하지 않았다.
- Strong의 폭 방향 분할은 2026-11-09 조회에서도 Body=10, Edge=1이었다. 두 리본의 연결 순서는 `Particles.Age`, Facing은 CustomSideVector, 생성 보간은 NoInterpolation이었다. 이 설정만으로 빗살 현상의 원인이나 해결 여부를 확정하지 않는다.
- 구조 검사 통과나 파라미터 저장 성공은 화면상의 빗살 해소를 입증하지 않는다. 자동 캡처에서는 유효한 렌더 비교를 확보하지 못했다.

비교용 에셋:

`/Game/Ter/Player/VFX/Attack/Trail/SilverArc/Diagnostics/NS_WeaponTrail_SilverArc_Strong_NoAgeFade`

기존 제작 기록에서 Strong을 복제하고 전용 Body/Edge MI의 FadePower를 0.01로 낮춘 진단용이다. **감쇠를 완전히 제거한 에셋은 아니다.** 수명 끝의 제거, 다른 모듈, 형상 프로필은 남아 있으므로 이 비교 하나로 원인을 확정하지 않는다. 이번에는 진단 에셋의 존재만 확인했으며 현재 MI 수치와 플레이 비교 결과는 재검증하지 않았다.

## 6. 관리와 검증

에셋은 `/Game/Ter/Player/VFX/Attack/Trail/SilverArc/`에서 관리한다. 이전 `/Attack/SilverArc/` 경로와 구분한다.

| 단계 | 시스템 |
|---|---|
| 약 | `NS_WeaponTrail_SilverArc` |
| 중 | `NS_WeaponTrail_SilverArc_Medium` |
| 강 | `NS_WeaponTrail_SilverArc_Strong` |

공통 형태 계산은 `M_WeaponTrail_SilverArc`, 단계별 면·외곽선 값은 전용 MI에서 관리한다. 공통 머티리얼 변경은 세 단계와 Diagnostics에도 영향을 준다. 비교 실험에서 공통 머티리얼을 바꾸면 대조군도 달라진다는 점에 주의한다.

품질 확인은 직선/작은 호/큰 호/역방향, 30·60·120 FPS, 이동 중 공격, 연속 공격, 종료 후 감쇠를 포함한다. 비용은 활성 인스턴스 수, 입자 수, 길이·폭 분할, 화면 점유 면적, 반투명 중첩을 함께 본다. 수치 측정 없이 특정 설정을 성능 병목으로 단정하지 않는다.

관련 구현:

- [트레일 컴포넌트](../../../../Source/TerGame/TransformMotion/TerWeaponTrailComponent.h)
- [트레일 실행·샘플 전달](../../../../Source/TerGame/TransformMotion/TerWeaponTrailComponent.cpp)
- [공격 Notify](../../../../Source/TerGame/TransformMotion/TerAnimNotifyState_WeaponTrail.h)
- [Niagara 샘플 변환 도구](../../../../Source/TerEditor/VFX/TerWeaponTrailVFXEditorLibrary.cpp)

이번 갱신에서는 코드·에셋을 변경하거나 빌드하지 않았다. 현재 에셋 설정 확인은 Tunable과 SilverArc Strong을 대상으로 했으며, 다른 단계의 그래프 동일성이나 실제 공격에서의 빗살·색상·폭은 새로 검증하지 않았다.
