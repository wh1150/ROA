# 스게봇 SDF 표정 — AI 개발 공유 명세

기준일: 2026-10-05

> 2026-10-19: 아래 Python 스크립트 언급은 개발 당시 기록이다. 해당 도구는 제거했으며, 저장된 에셋은 에디터에서 관리한다.
상태: P2 연속 윤곽 옵션 및 정지 포즈 갤러리 구현. 형태 승인과 후속 연출은 별도로 관리한다.
이 문서의 API·파라미터·시간 규칙은 구현 계약 또는 제안이며 구현 완료를 의미하지 않는다.
감정 형태와 레퍼런스 포즈 표는 01_Requirements_Handoff.ko.md를 기준으로 한다.

## 1. 구성과 책임

| 구성 | 책임 |
|---|---|
| TerSugetFaceComponent | 요청·현재 상태·시간 평가·보간·MID 갱신·완료 알림 |
| BP | 감정과 시선 요청, 메시·머티리얼·형태·시간·커브 설정 |
| SDF 머티리얼 / 눈 함수 | 눈별 로컬 윤곽·눈꺼풀·AA·발광 계산 |
| TerSugetFaceBackupComponent | 기존 아틀라스 기능 보존 |

신규 컴포넌트는 백업을 상속하지 않으며 아틀라스 렌더 모드도 제공하지 않는다.
같은 바이저 슬롯의 MID를 백업과 신규 컴포넌트가 동시에 갱신하지 않는다.
기존 BP 참조 이전 기록은 진행도 문서에 보존한다. 추가 BP 전환은 통합 단계에서 진행한다.
별도 모듈·글로벌 셰이더 플러그인·범용 애니메이션 프레임워크는 만들지 않는다.

## 2. 구현 범위와 미정 사항

범위는 눈만으로 확정했다. 입은 구현하지 않는다. 아이콘은 후속이다.
음성·몸·네트워크는 이번 범위 밖이다.
AI 감정 판단은 외부에서 수행하며 컴포넌트는 전달받은 연출 요청만 처리한다.
사용자 답변이 필요한 항목은 사람용 문서의 미정 표에 모은다.
미정 동작 타이밍은 임의로 확정하지 않는다. 첫 요청·진행 중 깜빡임 처리는 P4 확정 계약을 따른다.
형태는 사용자가 이미 제공한 설구 캡처·재작성 도식이 기준이며 미제공으로 취급하지 않는다.

아틀라스 enum과 신규 감정 타입은 분리한다. 신규 enum에 셀 번호 의미를 부여하지 않는다.
정확한 함수·타입·파라미터 이름은 구현 시 세 문서와 실제 코드를 함께 갱신한다.
기존 CurrentExpression, SetEyeExpression, TransitionExpression을 구현된 SDF API로 서술하지 않는다.

## 3. 얼굴 연결과 생명주기

소스 대상: Source/TerGame/Suget/TerSugetFaceComponent.h / .cpp.
기존 참조 에셋:

- 바이저 메시: /Game/Ter/Suget/Skeleton/SugetBotVisor
- 기존 슬롯명: MI_EmoRobot_GlassVisor
- 기존 머티리얼: /Game/Ter/Suget/M_SugetBotVisor
- 기존 아틀라스: /Game/Ter/Suget/SugetBotGlassVisor

기존 경로는 비교 기준이며 신규 에셋으로 덮어쓰지 않는다.
신규 눈 함수와 머티리얼은 /Game/Ter/Suget/Face 폴더에 생성했다.
에셋 경로는 생성 전 확정하고 C++에 하드코딩하지 않는다.

BP에서 얼굴 메시·슬롯·머티리얼을 지정한다.
메시 자동 탐색을 제공할 경우 첫 몸 메시가 아니라 지정 슬롯을 가진 메시를 찾는다.
봇마다 별도 MID를 만들며 개별 표정을 Material Parameter Collection으로 제어하지 않는다.
초기화 실패는 원인 경고를 남기고 해당 업데이트를 중단한다.
기본 눈과 Default 시선을 초기 상태로 적용한다.
EndPlay에서 타이머·요청 평가를 종료하며 초기화/재등록으로 감정이 반복 초기화되지 않게 한다.

## 4. 눈 파라미터와 렌더링

눈별 공통 파라미터를 BP 편집 가능한 구조체로 구성한다.
초기에는 컴포넌트 설정 목록으로 감정 프리셋을 관리한다.
별도 데이터 에셋 도입은 실제 편집 필요가 확인될 때 결정한다.

| 파라미터 그룹 | 용도 |
|---|---|
| 중심·폭·높이·회전 | 기본 배치 및 독립 시선·형태 |
| 모서리·상하 폭 분포·곡률 | 둥근 사각형·봉우리·물방울·타원 윤곽 |
| 위/아래 눈꺼풀 높이·기울기·곡률 | 감정별 보이는 영역 |
| 곡선 두께·물방울 방향·기준점 | 닫힌 눈·웃음·슬픔 및 포즈 변형 |
| 색·발광 | 바이저의 눈 표시 |

얼굴 UV → 눈 중심 기준 이동 → 역회전 → 크기/종횡비 보정 → 윤곽 평가 순서로 시작한다.
좌우는 동일 함수를 사용하되 각 파라미터를 독립 전달한다.
바이저 기본 표면 위에 눈 마스크를 Emissive로 합성한다.
경계 거리값과 픽셀 미분에 따른 경계 폭을 사용해 AA를 적용한다.
반구형 UV의 비선형 왜곡은 단순 종횡비 보정만으로 해결됐다고 판단하지 않는다.
실제 메시와 카메라에서 눈 중앙·가장자리의 윤곽을 확인한다.

둥근 사각형, 곡선 띠, 물방울 등을 공통 파라미터로 연결한다.
눈꺼풀 곡선은 로컬 X의 2차 함수와 수직 거리 근사로 시작할 수 있다.
모든 표현이 정확한 수학적 SDF라고 보장하지 않으며 거리 근사의 AA·윤곽 품질을 검증한다.
정밀 거리 해법은 품질 문제가 있을 때만 도입한다.
물방울은 눈꺼풀로 잘라내거나 단순 타원을 축소하는 방식으로 대체하지 않는다.
형태 사이를 이미지 알파로 섞어 두 윤곽이 겹치는 전환은 기본 방식으로 쓰지 않는다.

## 5. 상태 평가와 요청

감정 프리셋은 기본 형태이며, 깜빡임·연기·시선·바운스는 일시적 평가 레이어다.
현재 감정, 요청 감정, 현재 화면에 적용된 파라미터를 구분한다.
새 감정 요청은 현재 평가 결과에서 시작하며 기본 눈으로 먼저 스냅하지 않는다.
같은 감정 반복 요청은 진행 중 전환을 재시작하지 않는다.
전환 중 다른 감정 요청은 최신 요청으로 이어서 처리한다.
최종 감정 적용 완료 시 알림을 한 번 전달한다. 깜빡임·시선만으로 감정 알림을 반복하지 않는다.

평가 흐름은 감정 형태 → 깜빡임/짧은 연기 → 시선 이동과 도착 변형 → MID 기록으로 둔다.
간격에 따른 감정 전환 정책은 아래 확정 규칙을 따른다.
깜빡임이나 바운스가 끝나면 저장된 초기 눈이 아니라 현재 감정 평가 결과로 복귀한다.

### 감정 전환의 깜빡임 간격 판정 — 확정

마지막 감정 전환용 깜빡임 완료 시각과 최소 깜빡임 간격을 관리한다.
가능 조건은 요청 시각 - 마지막 완료 시각 >= 최소 간격이다.
최소 간격은 BP에서 초 단위로 노출하며 깜빡임 재생 길이와 구분한다.
감정 요청만으로 마지막 완료 시각을 갱신하거나 쿨다운을 연장하지 않는다.

| 요청 시 간격 판정 | 감정 전환 동작 |
|---|---|
| 충족 | 깜빡임을 수행하고 완료 후 새 감정으로 보간 |
| 미충족 | 새 깜빡임 없이 현재 평가 형태에서 새 감정으로 즉시 보간 시작 |

미충족 요청을 큐에 쌓거나 가능 시각까지 지연한 후 깜빡임으로 처리하지 않는다.
직접 보간 중 재요청은 현재 평가 파라미터를 출발점으로 최신 요청에 이어진다.
표정 적용 완료 알림은 깜빡임 종료가 아니라 최종 감정 보간 완료 시 전달한다.
최소 간격 기본값은 0.5초이며 BP에서 조절한다. 첫 요청도 깜빡임을 허용한다.
진행 중 깜빡임은 유지하고 종료 후 최신 표정 하나로 보간한다.
감정 전환용 깜빡임만 종료 시각을 기록하며 수동 Blink는 간격을 갱신하지 않는다.

## 6. 깜빡임 시간과 레퍼런스

사람용 문서의 A~F, 8프레임 표를 재현 계약으로 사용한다.
화면 오른쪽이 선행하고 왼쪽이 한 기준 프레임 뒤따른다.
좌우 표를 함께 샘플링하므로 지연을 추가 적용해 시간차를 두 번 넣지 않는다.
좌우 매핑과 아래쪽 닫힘 기준점은 실제 바이저에서 확인한다.

2026-10-05: 전체 길이 D를 기준으로 확정했다. 기본 D=0.2초이며 BP에서 조절한다.

- 8포즈 전체 구간을 하나의 시간축으로 관리한다.
- 기준 FPS가 F이면 전체 구간은 8/F초, 마지막 포즈 시작은 7/F초다.
- 전체 길이 D를 BP에서 조절하면 유효 기준 프레임 길이는 D/8초다.
- FPS는 런타임 설정으로 노출하지 않는다. BlinkDuration만 전체 길이를 제어한다.
- 레퍼런스 시간차는 전체 8포즈 표에 이미 포함된다. 추가 시간차 편집은 후속 조절 기능으로 구분한다.

현재의 BlinkDuration + 좌우 지연 방식과 8프레임 전체 길이 방식을 동시에 기본 계약으로 쓰지 않는다.
원본 FPS를 모르는 상태에서 특정 재생 속도를 레퍼런스와 일치한다고 보고하지 않는다.

형태 6개를 먼저 정지 포즈로 맞추고, 높이·폭·상하 곡률·기준 위치를 함께 보간한다.
단일 개방량 커브만으로 레퍼런스 재현을 완료했다고 판단하지 않는다.
프레임별 stepped 출력은 검증용이며 실제 재생은 시간 기반으로 부드럽게 연결한다.
저프레임에서도 경과 시간으로 평가하고 마지막 상태를 정확히 적용한다.
큰 오버슈트보다 작은 덩어리·물방울·둥근 형태의 연결을 우선한다.
종료 후 현재 감정이 유지되어야 한다.

## 7. 감정 형태와 짧은 연기

사람용 문서의 슬픔 두 형태와 웃음 3장 설명을 각각 기준 포즈로 보존한다.
원본은 사용자가 이미 제공한 설구 캡처다. 파일 위치 또는 기존 첨부를 연결해 직접 비교한다.
현재 문서에 파일 경로가 없다는 이유로 레퍼런스가 미제공이거나 형태가 미확정이라고 기록하지 않는다.
슬픔은 안쪽 높음/바깥쪽 처짐을 좌우 반대 방향으로 적용하고 둥근 아랫윤곽·두께를 맞춘다.
웃음은 볼록한 윗곡선·오목한 아랫곡선·부드러운 양끝을 가진다.
물방울 방향, 좌우 전환 단계, 원근 기울기를 서로 구분한다.
오른쪽 눈을 포함해 제공된 형태를 재현한다.
캡처로 확인되지 않는 유지 시간·반복 여부를 다른 연출에서 가져와 확정하지 않는다.

으쓱함 연기는 간단한 포즈·커브·유지 구간으로 구현한다.
모든 감정에 Closed 전환을 강제하거나 아틀라스 Transition 셀을 SDF에 이식하지 않는다.

## 8. 시선과 도착 바운스

시선 모드 제안: Default / TrackTarget / Direct / Converge / Diverge / ClockDirection.
눈 선택 제안: Both / Left / Right. Left/Right는 화면 방향 기준으로 매핑한다.
눈별 시작 위치·현재 위치·목표·시간을 관리하여 독립 요청이 서로 덮어쓰지 않게 한다.
대상 방향은 바이저 로컬 축에서 UV 이동 방향으로 변환하고 최대 이동량을 제한한다.
Default는 목표 오프셋 0이며 현재 감정과 깜빡임을 유지한다.
대상이 소멸하면 기본 시선으로 부드럽게 복귀한다.

시계 방향은 0/12시=위, 3시=오른쪽, 6시=아래, 9시=왼쪽이다.
방향과 거리를 목표 위치로 변환하며 순환 궤도나 눈 회전 기능으로 구현하지 않는다.
모임/벌어짐은 각 눈의 기본 중심을 기준으로 안쪽/바깥쪽 오프셋을 계산한다.
유한 이동은 시작→도착 커브, 지속 추적은 프레임 독립 보간을 사용한다.
새 목표 요청은 현재 위치에서 시작하며 중심으로 먼저 스냅하지 않는다.

바운스는 이동 축 수축·직교 축 확장의 일시적 변형이다.
대각선 이동도 같은 원칙으로 눈 로컬 윤곽에 적용한다.
실제 충돌 판정은 없으며 유한 이동 도착 시 한 번만 평가한다.
지속 추적과 동일 목표 반복 요청으로 매 프레임 도착 연출을 만들지 않는다.
BP에서 강도·길이·커브를 조절하고 강도 0이면 비활성화한다.

## 9. BP 공개 계약 및 검증

메시·슬롯, 감정별 눈 설정, 색·발광, 전환 시간, 깜빡임 설정, 시선 범위와 바운스를 BP에 노출한다.
사용자가 조절하는 속성에는 단위·범위·의미를 설명하는 간결한 주석과 툴팁을 작성한다.
실행 중 BP 요청과 Details 변경의 지원 범위를 명시하고 동일 상태 평가 경로로 연결한다.
API 이름과 실제 사용 노드는 구현 후 사람용 문서에 기록한다.

검증 항목:

- 실제 바이저에서 좌우·상하·종횡비·UV 왜곡과 AA 확인.
- 각 감정 정지 포즈, A~F 윤곽, 8프레임 순서와 시간차 비교.
- 같은 감정 반복 요청, 전환 중 다른 요청, 완료 알림 횟수 확인.
- 깜빡임 완료 후 간격 미만/정확한 경계/초과 요청과 빠른 연속 감정 요청의 직접 보간 확인.
- 깜빡임·시선·바운스 종료 후 현재 감정 유지 확인.
- 좌우 독립 이동, 네 시계 방향, 대각선 바운스, 대상 소멸 확인.
- 두 봇의 독립 MID, 낮은 프레임 레이트, 다수 봇 비용 확인.
- 에셋 저장→Reload→PIE 및 근거리/원거리 가독성 확인.

움직임·전환·추적이 필요한 동안 시간 평가한다.
Tick 절감과 GPU 마스크 비용 절감을 같은 효과로 기록하지 않는다.
빌드 성공, API 동작, 실제 연출 승인을 별도로 기록한다.

## 10. 백업 및 이력

아틀라스의 EyeIndex/BlinkAmount/EyeAtlas/EyeColor/EyeEmission 계약은 백업 전용이다.
Tools/SugetFace/setup_eye_material.py도 기존 아틀라스 생성 이력이며 SDF 생성기로 사용하지 않는다.
기존 기본 표정 복귀 이슈는 백업의 미해결 이슈로 보존한다.
신규 구현에서 비슷한 증상이 발생하면 BP 호출·생명주기·요청 상태·MID 값을 추적한다.
단계별 구현 증거와 기존 백업의 검증 기록은 진행도 문서에서 관리한다.

## P0에서 확인한 좌표 및 테스트 계약 — 2026-10-05

현재 에디터 환경: UE 5.8.3. 프로젝트 설정의 EngineAssociation은 5.8이다.
바이저 메시 UV0의 실제 범위는 U 0.003062~0.999201, V 0.094749~0.854786이다.
LOD0의 vertex instance 570개를 읽고 정면 색상 캡처로 좌우·상하를 확인했다.

| 항목 | 확인 값 |
|---|---|
| 로컬 얼굴 정면 | +Y |
| 화면 오른쪽 / 위쪽 | +X / +Z |
| UV 방향 | U 증가: 오른쪽, V 증가: 아래 |
| LeftEyeCenter.xy | (0.28125, 0.5) |
| RightEyeCenter.xy | (0.71875, 0.5) |
| EyeHalfSize.xy | (0.09375, 0.125) |
| CornerRadius | 0.046875, UV 단위 |
| EyeColor | (0.1, 0.8, 1.0) |
| DebugUV | 0 기본 눈 / 1 좌표 검증 |

위 이름은 M_SugetFaceCalibration의 실제 파라미터다. 최종 SDF API 계약으로 자동 확정하지 않는다.
검증 머티리얼은 UV 공간의 둥근 사각형 SDF 두 개와 디버그 축으로 구성되며 텍스처를 참조하지 않는다.
fwidth 경계 폭을 0.00001~0.01로 제한한 후 관찰된 바이저 외곽 발광이 제거됨을 캡처로 확인했다.
원거리·극단적인 크기에서의 AA 품질 및 최종 종횡비 처리는 P1 검증 항목이다.

테스트 액터에는 얼굴 제어 컴포넌트가 없고 머티리얼 하나만 슬롯을 제어한다.
기존 BP의 SugetBotVisor 메시 슬롯과 TerSugetFaceBackupComponent 연결은 라이브 에디터에서 확인했다.
이 내용은 P0 검증 당시 상태다. P1에서는 신규 컴포넌트가 별도 테스트 BP에서 MID를 생성한다.

검증 머티리얼은 디스크 Reload 후 8개 노드·좌우 중심·파라미터 보존을 assert로 확인했다.
테스트 맵도 재로드 후 슬롯 머티리얼과 얼굴 제어 컴포넌트 부재를 assert로 확인했다.
Tools/SugetFace/setup_face_calibration.py의 Python 문법 검증을 수행했다.

## P1 실제 API 및 머티리얼 계약 — 2026-10-05

TerSugetFaceTypes.h에 ETerSugetFaceEye(Both/Left/Right)와 FTerSugetEyeSettings를 정의했다.
P1 당시 구조체는 Center, HalfSize, Rotation, CornerRadius, Color, Emission으로 구성했다.
감정·깜빡임용 파라미터는 P2 이후 필요할 때 추가하며 백업 enum은 사용하지 않는다.

InitializeFace는 FaceMaterial이 지정되어야 하며 FaceMesh의 MaterialSlot에 개별 MID를 생성한다.
FaceMesh 미지정 시 소유 액터의 메시에서 슬롯으로 찾는다. 실패는 경고와 false 반환이다.
이미 초기화한 컴포넌트의 재호출은 MID/표시 상태를 초기화하지 않고 true를 반환한다.
BeginPlay는 기본 설정을 적용하고 EndPlay는 평가 Tick을 정지한다.
SetEyeSettings(Eye, Settings, bInterpolate)는 눈별 현재값/시작값/목표값/경과시간을 관리한다.
두 속성의 BlueprintSetter도 같은 요청 함수를 사용한다. PIE 편집은 MemberProperty로 좌우를 구분한다.
PIE 눈 설정 및 Vector2D/LinearColor 세부값 편집에서는 재등록을 생략해 MID를 보존한다.
런타임 FaceMesh/FaceMaterial/MaterialSlot 교체는 지원하지 않는다.
각 요청은 당시 InterpolationDuration을 사용하며 진행 중 시간 속성 변경은 기존 요청을 다시 계산하지 않는다.
Smoothstep 시간 보간을 적용한다. 회전은 최단 각도 차이를 사용하고 완료 시 목표값을 정확히 기록한다.
동일 목표의 반복 요청은 시간을 재시작하지 않는다. 전환 중 다른 목표는 현재 평가값에서 이어진다.
양쪽 보간이 종료되면 Tick을 끈다. 감정 완료 델리게이트는 아직 제공하지 않는다.

P1 머티리얼 파라미터:

| 이름 | 타입 | 값 |
|---|---|---|
| LeftEyeCenter / RightEyeCenter | Vector | RG = UV 중심 |
| LeftEyeHalfSize / RightEyeHalfSize | Vector | RG = UV 반크기, 양수로 제한 |
| LeftEyeRotation / RightEyeRotation | Scalar | 시계 방향 도 단위 |
| LeftEyeCornerRadius / RightEyeCornerRadius | Scalar | V 거리 단위 반경, 함수에서 반크기 이내로 제한 |
| LeftEyeColor / RightEyeColor | Vector | RGB = 선형 색 |
| LeftEyeEmission / RightEyeEmission | Scalar | 음수가 아닌 발광 배수 |
| UVAspectRatio | Scalar | U 거리 배수, 양수로 제한 |

MF_SugetEyeShape: 중심 이동 → U 거리 보정 → 역회전 → 둥근 사각형 SDF → fwidth AA 마스크.
HalfSize에도 동일 U 거리 보정을 적용한다. 반경은 보정 좌표의 거리 단위다.
M_SugetFaceProcedural은 같은 함수를 좌우에서 호출하고 색·발광을 곱한 결과를 Emissive에 더한다.
Opaque/Default Lit의 검은 바이저 표면을 사용한다. 텍스처 샘플은 없다.
P0 검증 머티리얼과 기존 봇 BP는 수정하지 않는다. P1 BP는 StaticMeshActor 기반의 별도 테스트다.

검증: 최종 빌드, 디스크에서 재실행, 머티리얼 파라미터 보존, 실제 바이저 캡처,
시뮬레이션의 독립 MID·보간·재요청·반복 요청·Tick 정지 및 PIE 속성 변경을 확인했다.
곡면 UV 왜곡과 원거리/근거리 비교는 캡처로 확인하며 모든 각도/해상도의 품질 보장으로 확대하지 않는다.

## P2 실제 윤곽 계약 — 2026-10-05

FTerSugetEyeSettings에 9개 float를 추가했다. 기본값은 P1 기본 눈을 유지한다.
구조체·SetEyeSettings·BP Setter를 재사용하며 새 컴포넌트/감정 상태 머신은 만들지 않는다.
AreEyesEqual, BlendEye, WriteEyeParameters에 모든 새 필드를 반영한다.
동일 목표 요청은 새 필드만 달라지는 경우에도 구분하며 형태 보간도 Smoothstep을 사용한다.

| 접미사 | 기본값 | 함수 적용 범위 |
|---|---|---|
| OvalBlend | 0 | 0~1 |
| TopTaper / BottomTaper | 0 / 0 | 0~0.95 |
| CurveBlend | 0 | 0~1 |
| CurveBend | 0.6 | -1~1 |
| CurveThickness | 0.25 | 0.02~1 |
| UpperLidHeight | -1 | -1~1 |
| UpperLidTilt / UpperLidCurve | 0 / 0 | -1~1 |

MID scalar 이름은 위 접미사 앞에 LeftEye/RightEye를 붙인다.
P2 머티리얼은 M_SugetFaceShapes, 함수는 MF_SugetEyeShapeP2다.
P0/P1 머티리얼과 기존 테스트 BP는 보존한다. P2 맵은 기존 테스트 BP의 개별 인스턴스를 사용한다.
P2 에셋 경로는 Python 생성 스크립트에만 있고 C++에 하드코딩하지 않는다.

셰이더 평가:
1. UV 중심 이동·종횡비·역회전은 P1과 동일하다.
2. 로컬 Y 상하 절반에 Smoothstep 좁힘을 적용하고 X 거리를 해당 폭으로 나눈다.
3. 둥근 네모 거리와 타원 거리 근사를 OvalBlend로 보간한다.
4. 2차 곡선 중심선과 양끝이 얇아지는 두께로 곡선 띠를 평가한다.
5. CurveBlend로 기본 윤곽과 곡선의 거리값을 섞고 윗눈꺼풀 거리와 max로 교차한다.
6. 마지막 거리값에 fwidth AA를 한 번 적용한다. 두 이미지 마스크의 알파 페이드는 없다.

물방울은 눈꺼풀로 자르는 방식이 아니라 폭 분포를 변형한다.
타원·변형 윤곽·곡선 띠는 거리 근사이며 정확한 유클리드 SDF라고 주장하지 않는다.
곡선의 폭·두께·휘어짐과 눈꺼풀은 함께 윤곽을 결정한다. 극단값 조합에서 잘림은 가능하다.
픽셀 셰이더 명령 322, 버텍스 153을 컴파일 통계로 확인했다. GPU 시간 측정은 아니다.

L_SugetFaceP2의 11개 액터는 A~F·비대칭 웃음 3포즈·슬픔 2포즈다.
실제 보간 테스트는 Slate callback으로 현재 MID를 샘플링하고 Unreal Component Tick을 사용한다.
백그라운드 에디터 3Hz에서 중간값을 놓치지 않도록 검사 보간 길이만 1.5초로 둔다.
제품 기본 InterpolationDuration 0.12초는 바꾸지 않는다.
각 새 필드 단독 요청·반복 요청 완료·중간값·Tick 종료·다른 봇/오른쪽 눈 유지가 검사 대상이다.

## 이름 프리셋 API — 2026-10-05

FTerSugetFacePreset는 LeftEye/RightEye 설정 쌍이다. 기본 오른쪽 중심은 U=0.71875다.
컴포넌트의 ExpressionPresets는 TMap<FName, FTerSugetFacePreset>로 같은 이름 중복을 방지한다.
PresetName은 GetOptions=GetExpressionPresetNames 드롭다운과 BlueprintSetter=SetPresetName을 쓴다.
getter는 None 및 현재 유효 키를 정렬해 반환한다. 새 머티리얼 파라미터는 없다.
기존 컴포넌트 작성용 이름·저장 API·CallInEditor 버튼은 2026-10-06 제거했다.
ExpressionPresets는 비공개 직렬화 데이터로만 보존하며 신규 작성에는 사용하지 않는다.
전용 에디터의 가져오기는 GetLegacyExpressionPresets()로 이전 데이터를 읽는다.
SetExpressionByName(Name, bInterpolate)는 이름을 찾고 좌우 SetEyeSettings를 각각 호출한다.
이름 실패는 false와 상태 유지다. 적용 성공은 true다.
초기화 전 적용은 좌우 목표 설정을 바꾸어 BeginPlay 초기화에 사용하며 MID를 강제 생성하지 않는다.
같은 이름 반복 적용도 기존 동일 목표 검사로 시간을 재시작하지 않는다.
SetExpressionByName은 선택/ActivePresetName을 동기화하고 유효한 목표 변경 시
OnExpressionPresetChanged(FName)을 방송한다. ActivePresetName은 PIE Details의 선행 속성 대입과
실제 적용 이름을 구분한다. 동일 이름이라도 저장된 눈 설정이 달라졌으면 알린다.
SetPresetName의 None은 눈을 유지하고 선택만 해제한다. 없는 이름은 마지막 적용 이름을 복원한다.
PreEditChange/PostEditChangeProperty는 PIE 선택 변경 시 MID 재생성을 막고 Setter로 연결한다.
에디터 선택은 즉시 반영하고 BeginPlay는 저장된 선택을 MID 초기화 전에 적용한다.
프리셋 목록/선택 편집은 에디터에서도 컴포넌트 재생성을 건너뛰고 선택을 재평가한다.
배치 인스턴스는 InitializeFace로 미리보기를 생성하며 BP 템플릿은 설정만 갱신한다.

## P3 런타임 평가

FTerSugetBlinkPoses는 A~F 이름 연결이다. Blink는 6개 프리셋을 검증 후 복사한다.
진행 중 재호출은 false로 거부하며 재생 시간은 최초 요청에서 고정한다.
좌우 순서는 L=[A,A,B,C,D,E,F,A], R=[A,B,C,D,E,F,A,A]다.
Frame=min(Elapsed/Duration*8,7), 정수 프레임 사이 Smoothstep으로 모든 형태 값을 보간한다.
AppliedEyes는 현재 감정의 기본 평가값으로 유지한다. MID 기록 직전에 EvaluateBlinkEye를 적용한다.
A는 AppliedEyes다. 나머지는 기준 A 대비 위치/크기 비율, 회전 차이를 현재 눈에 적용한다.
색/발광은 현재 눈에서 유지한다. Duration 경계 이상이면 깜빡임을 종료하고 현재 감정을 기록한다.
표정 Setter는 깜빡임 진행 중 Tick을 끄지 않는다. 감정 보간과 깜빡임은 독립 진행한다.
자동 타이머/최소 간격/감정 전환 대기/완료 델리게이트는 이 단계에 추가하지 않는다.
테스트 BP의 F Pressed → SugetFace.Blink는 액터 입력 등록이 필요하다.
BP_SugetFaceTest AutoReceiveInput=Player0으로 테스트 입력을 활성화한다.

## 얼굴 편집 프레임워크

Runtime: TerSugetFaceLibrary.h/.cpp에 UTerSugetFaceLibrary와 UTerSugetFaceAnimation을 둔다.
PoseLibrary의 TMap은 기존 목록의 선택적 공유 원천이다. 라이브러리 우선, 기존 목록 후순위다.
FTerSugetFaceKey(Time, PoseName, Blend)는 LeftKeys/RightKeys에 저장한다.
Evaluate는 시각 기준 주변 키를 찾는다. 이름 누락/시간 범위 위반이면 전체 Base로 실패한다.
None 키는 Base, 빈 트랙도 Base다. 시간 중복은 배열의 마지막 키를 선택한다.
첫 키 전에는 t=0의 Base에서 보간하며 마지막 키 뒤에는 마지막 값을 유지한다.
Smooth=Smoothstep, Linear=선형, Hold=다음 키 전까지 유지다.
BlendEyes를 기존 컴포넌트 보간과 공유한다. Duration 에디터 변경은 키 시간을 비례 조절한다.
런타임 PlayFaceAnimation은 MID 기록에만 일시적인 평가 레이어를 추가한다. 감정 목표값을 보존한다.
같은 에셋 진행 중 재요청은 false다. 다른 애니메이션은 새 요청으로 교체한다.
완료 시 현재 표정을 기록하고 Tick은 다른 연출/보간이 없을 때 중단한다.

### 편집기 E1 구현 이력

Editor: 기존 TerEditor 모듈의 STerSugetFaceEditor 전용 탭과 STerSugetFacePreview를 사용한다.
창은 FGCObject로 선택 에셋 수명을 유지한다. 복제 메시와 MID는 FPreviewScene 월드에만 만든다.
라이브러리/애니메이션 Details, 포즈 선택·복제·가져오기, 키 추가, 깜빡임 생성, 재생·스크럽을 제공한다.
배치 액터는 읽기 원천이다. 가져오기는 같은 이름을 덮어쓰지 않는다. 에셋 생성 위치는 대화상자에서 선택한다.
에셋 편집은 Modify/ScopedTransaction과 기본 Details Undo를 사용한다. 저장은 선택한 두 에셋에 한정한다.
게임 모듈에는 편집기 의존성을 추가하지 않는다. 시퀀서 전용 트랙/AnimNotify 클래스는 추가하지 않는다.
STerSugetPoseTile은 포즈 이름을 FDecoratedDragDropOp로 전달한다.
현재 E2는 다음 절의 기본 Sequencer를 사용한다.
이전 STerSugetFaceTimeline은 시간 눈금, LeftKeys/RightKeys, 양쪽 배치 행을 그렸다.
드롭 위치를 Duration 범위의 초로 변환하고 양쪽 배치 시 독립 키 두 개를 생성한다.
키 드래그는 최초 실제 이동에서 ScopedTransaction을 시작하고 마우스 해제/캡처 상실 시 끝낸다.
우클릭 메뉴로 포즈/보간 변경·삭제, Delete로 선택 키 삭제를 지원한다.
편집/스크럽은 기존 EvaluatePreview를 호출하므로 런타임과 같은 평가 함수를 쓴다.
FEditorUndoClient로 Undo/Redo 후 목록·Details·미리보기를 갱신한다.
AssetRegistry에서 UTerSugetFaceAnimation 클래스의 모든 에셋을 조회한다. 라이브러리 필터는 없다.
목록 선택은 애니메이션과 연결 라이브러리를 불러온다. 외부 에셋 변경은 새로고침으로 반영한다.
키 드래그·포즈 배치는 기존 에셋 형식만 사용하며 런타임 코드/셰이더 변경은 없다.
눈 윤곽 드래그 및 개별 포즈 전용 Details는 후속 UX다.
상태 머신·깜빡임 간격·완료 이벤트는 도입하지 않으며 P4 감정 연출과 구분한다.
PIE 복사본의 프리셋을 에디터 원본/디스크에 자동 전송하지 않는다.

## 편집기 E2 — 기본 Sequencer 구현

요청: 커스텀 SLeafWidget 시간축을 언리얼 기본 Sequencer로 교체한다.
ISequencerModule::CreateSequencer로 독립 인스턴스를 만들고 GetSequencerWidget을 전용 탭에 넣는다.
편집기 의존성은 TerEditor에 한정한다. 기존 셰이더와 포즈 라이브러리 형태는 변경하지 않는다.

| 순서 | 작업 | 검증 기준 |
|---|---|---|
| E2.1 | 기본 Sequencer 삽입, 재생 커서와 얼굴 미리보기 연결 | 정지/재생/스크럽 시 같은 시각의 얼굴 표시 |
| E2.2 | 좌우 눈 전용 포즈 트랙과 포즈 드롭 연결 | 개별/양쪽 배치 및 독립 시간차 편집 |
| E2.3 | 저장 데이터 연결과 기본 편집 기능 검증 | 저장/재시작, 복사/삭제/Undo/Redo, 스냅/확대 |
| E2.4 | 기존 에셋과 런타임 비교, 커스텀 시간축 제거 | Blink/Sad/Smile 평가 유지 및 회귀 확인 |

기존 UTerSugetFaceAnimation Data Asset을 유지하는 편집 어댑터 방식을 우선 검토한다.
Sequencer의 편집 데이터와 기존 키 형식 간 변환은 None/포즈/시간/보간을 손실 없이 보존해야 한다.
UI만 교체해서 기본 기능이 자동으로 포즈 데이터까지 처리된다고 가정하지 않는다.
순수 MovieSceneSequence 저장 형식으로 옮길 필요가 생기면 기존 BP 재생 API와 에셋 참조에
영향이 있으므로 구현 전에 전환 범위와 이전 방식을 확인한다. 두 영구 저장 원천을 동시에 두지 않는다.
기존 커스텀 시간축은 기본 Sequencer와 저장/재생의 동등성이 확인된 후에 제거한다.
구현: STerSugetFaceSequencer에 독립 ISequencer를 삽입하고 transient ULevelSequence를 사용한다.
UTerSugetPoseTrack(Eye=0/1/2)과 UTerSugetPoseSection(PoseName/Blend/Source)을 편집기에만 둔다.
Eye=2는 양쪽 드롭을 전달하는 빈 트랙이며 0/1 트랙에 독립 구간을 만든다.
구간 시작 프레임을 기존 FTerSugetFaceKey.Time으로 읽으며 길이 리사이즈 UI는 비활성화한다.
구간 제목은 포즈 이름이고 Properties에서 라이브러리 드롭다운과 Blend를 편집한다.
MakeSequence/ReadSequence가 기존 키·None·빈 트랙을 왕복한다. TickResolution=24000, DisplayRate=60.
프레임 변환은 최대 1/48000초의 반올림 오차가 있다. 저장 원천은 기존 Data Asset 하나다.
OnGlobalTimeChanged는 기존 EvaluatePreview에 시각을 전달한다. 재생 Tick은 기본 Sequencer가 담당한다.
OnMovieSceneDataChanged는 키를 Data Asset으로 반영하고 Details·미리보기를 갱신한다.
OnObjectModified는 시퀀스 객체의 변경 전에 Data Asset을 같은 트랜잭션에 기록해 Undo/Redo를 보존한다.
로드·Undo 중에는 역방향 동기화를 막는다. Undo/Redo 후 원본 Data Asset에서 편집 화면을 재구성한다.
원래 STerSugetFaceTimeline은 제거하고 드래그 항목만 STerSugetPoseTile로 분리했다.
STerSugetFacePreview는 FGCObject로 복제 액터/컴포넌트를 참조해 GC 중에도 미리보기를 유지한다.
UE 5.8에서는 IMovieSceneTrackVirtualAPI의 AddSection/RemoveSection/RemoveSectionAt 구현이 필요하다.
UMovieSceneTrack의 파라미터 래퍼를 통해 호출하여 엔진의 OnAddedToTrack/OnRemovedFromTrack도 수행한다.

## P4 런타임 계약 — 2026-10-06

기존 SetExpressionByName을 확장하며 별도 상태 머신 클래스는 추가하지 않는다.
PresetName/ActivePresetName/LeftEye/RightEye는 최신 요청 목표, AppliedEyes는 현재 보간값이다.
bExpressionPending/bWaitingForBlink는 완료 예약과 깜빡임 대기 상태다.
첫 런타임 보간 요청은 깜빡임을 허용하고 진행 중 깜빡임에는 최신 목표만 교체한다.
bExpressionBlink로 감정 요청이 시작한 깜빡임만 종료 시각을 기록한다. 수동 Blink는 공유하지 않는다.
간격은 World 게임 시간으로 계산한다. 감정 블링크는 다시 뜨는 구간에서 목표를 보간하고 종료 시 확정한다.
SetExpressionByName의 bBlinkBeforeChange=false는 새 깜빡임을 생략하고 기존 깜빡임은 유지한다.
bInterpolate=false는 일시적 연출을 취소하고 즉시 목표를 표시한다. 에디터/BeginPlay도 즉시 적용한다.
포즈 누락으로 Blink가 실패하면 직접 보간한다. 없는 감정 이름은 상태를 변경하지 않고 false다.
동일 목표의 반복 보간 요청은 재시작/알림이 없다. 다른 요청은 GetDisplayedPose에서 이어진다.
연기 중 감정 요청은 연기를 중단한다. 깜빡임 중에는 기존 기준 눈을 유지한다.
직접 눈 Setter는 감정 예약을 취소하며 BeginExpressionInterpolation은 내부 호출 후 예약을 복원한다.
CompleteExpression은 예약을 먼저 해제하고 OnExpressionApplied를 방송한다.
완료 핸들러의 새 표정/연기 요청을 보존하도록 Tick 활성 여부는 방송 후 현재 상태에서 계산한다.
연기 에셋은 BP에서 PlayFaceAnimation으로 직접 재생한다. 자동 연결 목록/새 타이밍은 만들지 않는다.

## 컴포넌트 작성 UI 제거 — 2026-10-06

LeftEye/RightEye는 CPF_Edit 없이 BP Setter와 직렬화를 유지한다.
ExpressionPresets는 private UPROPERTY로 이전 저장값과 FindPose의 하위 호환만 유지한다.
SaveExpressionPreset / SaveCurrentExpressionPreset / NewPresetName은 제거한다.
에디터 가져오기는 const GetLegacyExpressionPresets로 읽으며 데이터 삭제·에셋 재저장은 없다.
PresetName·PoseLibrary 편집 미리보기와 P4 감정 전환, Blink·PlayFaceAnimation은 유지한다.
과거 P2 컴포넌트 생성 스크립트는 사용 중단 안내만 반환한다. 검사 스크립트는 라이브러리를 사용한다.

## 감정 블링크 복귀 수정 — 2026-10-06

감정 전환은 기존 표정 → 블링크 → 다음 표정으로 이어진다.
좌우 눈의 닫힘 프레임 이후 최신 목표로 Smoothstep 보간하며, 다시 뜬 포즈와 종료 시 목표가 일치한다.
블링크가 끝난 뒤 기존 표정으로 돌아가 별도 보간하는 단계는 제거했다.
수동 블링크만 현재 표정으로 복귀한다. 진행 중 새 요청은 블링크를 재시작하지 않고 목표만 갱신한다.
깜빡임 없는 전환은 기존 Interpolation Duration을 사용한다.

## 랜덤 자동 깜빡임 — 2026-10-06

Face > Blink > Auto의 Auto Blink Enabled는 기본 켜짐이다.
Auto Blink Min Interval / Max Interval은 기본 2~5초이며 매 예약마다 균등 무작위로 선택한다.
간격은 깜빡임을 마친 뒤부터 계산한다. 시작 시에도 무작위 시간을 기다린다.
최소 0.1초로 제한하고 역전된 범위는 정렬한다. 같은 값이면 고정 간격이 된다.
대기는 단발 월드 타이머로 처리하며 컴포넌트 Tick은 대기 때문에 켜지지 않는다.
표정 전환·좌우 눈 보간·얼굴 애니메이션 중에는 자동 깜빡임을 건너뛰고 다음 시점을 예약한다.
수동/감정 깜빡임이 시작하면 기존 자동 예약을 취소하고 종료 시 새 간격을 예약한다.
자동 깜빡임은 현재 표정으로 복귀하며 감정 전환의 Expression Blink Interval을 갱신하지 않는다.
BP의 Set Auto Blink Enabled로 런타임에 켜고 끈다. 끄더라도 진행 중 깜빡임은 마친다.
BP로 간격만 바꾸면 다음 예약부터 적용하며, 런타임 Details 편집은 즉시 새로 예약한다.
EndPlay에서 타이머를 해제한다. 정지 에디터에서는 자동 깜빡임을 실행하지 않는다.

구현: FTimerHandle AutoBlinkTimer, ScheduleAutoBlink / TryAutoBlink.
SetAutoBlinkEnabled는 BP Setter이며 Details 변경도 같은 예약 경로를 사용한다.
Blink 성공 시 대기 타이머 해제, Tick의 깜빡임 종료에서 재예약, EndPlay에서 해제한다.
자동 실행은 감정 전환의 완료 델리게이트를 발생시키지 않는다.

## 애니메이션 이후 동일 표정 요청 수정 — 2026-10-06

재현: 저장 표정 A_Basic → 얼굴 애니메이션 재생·교체 → A_Basic 보간 요청.
기존 코드는 저장된 이름과 목표 눈이 같으면 성공을 반환하며 재생 중 애니메이션을 유지했다.
실제 화면 CurveBlend=1인데 목표는 0이며, 요청 후 전환 상태도 false로 남는 것을 PIE에서 확인했다.
SetExpressionByName의 동일 목표 조기 종료는 PlayingAnimation이 없을 때만 적용하도록 수정한다.
재생 중 요청은 실제 표시 포즈를 시작값으로 복사하고 애니메이션을 중단해 요청 표정으로 전환한다.
SetPresetName도 같은 경로를 사용한다. 연기 중이 아닌 반복 요청의 재시작 방지는 유지한다.
동일 목표 복귀는 목표 변경 알림을 반복하지 않으며 실제 전환 완료 알림은 발생한다.

## Skeletal Mesh Details 변경 후 표정 복원 — 2026-10-06

사용자 오류는 얼굴 애니메이션이 아니라 PIE/Simulate 중 Skeletal Mesh의 Animation 값 변경이다.
실제 BP_SugetBot에서 AnimationData 변경으로 Face Component가 재생성되는 것을 확인했다.
Smile 이름은 유지됐지만 LeftEye 목표와 MID CurveBlend가 1에서 Basic의 0으로 초기화됐다.
엔진 경로: SkeletalMeshComponent::PostEditChangeProperty → ActorComponent의
ConsolidatedPostEditChange → RerunConstructionScripts → BeginPlay → 캐시 속성 복원.
PresetName은 나중에 복원되고 MID·비공개 보간값은 앞서 BP 기본값으로 초기화되어 서로 어긋났다.
PostApplyToComponent에서 복원된 PresetName으로 목표 눈과 표시값을 즉시 맞추고 자동 타이머를 재예약한다.
재생성 복원은 감정 변경/완료 알림을 발생시키지 않는다. 정지 에디터에는 실행하지 않는다.
스켈레탈 애니메이션·엔진 코드·BP 그래프는 수정하지 않는다.
이전 동일 이름/얼굴 애니메이션 수정은 별도 재현된 문제이며 이번 사용자 오류 원인과 구분한다.

추가 원인: FaceMaterial도 BeginPlay 뒤 인스턴스 값으로 복원된다.
실제 오류 상태에서 FaceMaterial=M_SugetFaceShapes인데 MID.Parent=M_SugetFaceProcedural이었다.
CurveBlend=1 기록만으로는 곡선 셰이더가 사용되는지 증명할 수 없어 이전 검증이 불충분했다.
InitializeFace는 MID 존재뿐 아니라 Parent가 현재 FaceMaterial과 일치하는지 확인한다.
다르면 MID를 다시 생성하고 복원된 눈 설정을 적용한다. 기존 머티리얼 에셋은 수정하지 않는다.
회귀 검증에는 MID.Parent 일치와 곡선 파라미터의 실제 존재 여부, 화면 검사를 추가한다.

## Lower Lid 추가 — 2026-10-06

좌우 Eye Settings의 Eye|Lid에 LowerLidHeight, LowerLidTilt, LowerLidCurve를 추가한다.
높이는 1에서 아랫끝으로 열리고 -1로 낮추면 아래에서 위로 가린다.
기울기는 양수일 때 오른쪽으로 내려가며 곡률은 양수일 때 중앙이 아래로 휜다.
기본값 1/0/0은 기존 포즈의 모양을 유지한다. Upper Lid와 독립적으로 함께 적용한다.
공통 BlendEyes·동일 목표 비교·MID 전달에 포함하여 표정 전환과 애니메이션에서 보간한다.
기존 표정 에디터의 구조체 Details에 자동 노출되어 라이브러리 포즈로 저장한다.
MF_SugetEyeShapeP2와 M_SugetFaceShapes에 입력과 좌우 파라미터만 추가한다.
기존 그래프 연결과 포즈 에셋을 유지하며 원본 머티리얼은 Saved/SugetFace/LowerLidBackup에 보관한다.
검증 스크립트: Tools/SugetFace/verify_face_lower_lid_runtime.py.

## 점형 포즈 타임라인 — 2026-10-06

포즈마다 길이를 가진 섹션 바를 만들던 UI를 점형 Sequencer 키로 교체한다.
좌우 눈마다 무한 섹션 하나와 FTerSugetPoseChannel을 두고 배경 바·길이 핸들을 숨긴다.
각 키는 시각과 포즈 이름·Blend를 가진다. 양쪽 배치는 두 눈에 같은 시각의 키를 추가한다.
같은 시각의 드롭은 기존 키를 교체한다. 포즈 목록 드래그, 기본 키 이동·삭제·Undo를 유지한다.
기존 Data Asset의 LeftKeys/RightKeys 형식과 런타임 보간은 변경하지 않는다.
기존 애니메이션을 열 때 자동으로 점형 키에 변환하며 저장은 기존 배열로 되돌린다.
점 사이에 공간이 충분하면 포즈 이름을 표시한다. 키 속성은 기본 Sequencer 키 메뉴로 편집한다.

## 얼굴 편집기 배치 정리 — 2026-10-06

STerSugetFaceEditor의 Slate 배치만 변경한다. 상단은 PoseDetails / Preview 두 영역이다.
하단 300px은 AnimationList / NativeTimeline / PoseList 순서의 가로 Splitter다.
AnimationDetails 생성·바인딩·갱신·멤버를 제거한다. 원본 키 데이터 및 평가기는 유지한다.
상단 선택값에 포즈 라이브러리·편집할 애니메이션·미리볼 포즈 라벨을 붙이고 버튼 툴팁을 제공한다.
Duration은 타임라인 위의 숫자 입력으로 유지한다. 확정 시 에셋의 Pre/PostEditChange를 호출해
기존 비례 키 조절 및 Undo 규칙을 사용하고 Sequencer를 다시 로드한다.

## 점형 타임라인 드롭·키 포즈 선택 수정 — 2026-10-06

드래그 중 SequencerCore의 STrackAreaView::OnPaint가 열린 FrameRange의 끝점을 읽어
RangeBound.h의 Type != Open assert로 종료되었다. OnAllowDrop에서 허용 여부와 별도로
FrameNumber~FrameNumber+1의 유한 범위를 제공하여 점형 드롭 미리보기를 안전하게 그린다.

기본 키 Edit는 UObject Details가 아닌 독립 구조체 Details다. GetOptions는 OuterObjects로
함수를 찾으므로 섹션의 WeakOwningObject만 지정해도 포즈 목록을 얻지 못한다.
FTerSugetPoseValue에 원천 애니메이션 참조를 담고 전용 구조체 속성 선택기로 해당 라이브러리의
포즈와 None을 제공한다. 선택값은 PropertyHandle로 변경하여 기본 키 저장·Undo를 유지한다.
시퀀스 로드/포즈 드롭 모두 원천을 설정한다. 런타임 Data Asset의 키 형식은 변경하지 않는다.
회귀 테스트에 실제 트랙 편집기의 OnAllowDrop/OnDrop과 유한 범위, 키 목록 원천을 추가한다.

## 점·핸들 윤곽 C0 구현 계약 — 2026-10-06

FTerSugetContourPoint: Position, Incoming/Outgoing(상대 벡터), bSmooth(편집 시 대칭 연결).
UTerSugetEyeContour: EditFixedSize 8점 배열, PreviewMaterial, IsValidContour,
닫힌 cubic EvaluateSegment, 같은 번호별 위치/핸들 BlendPoints. 잘못된 입력은 출력 보존.
STerSugetContourEditor는 별도 탭/메뉴/콘솔 Ter.SugetContourEditor로 연다.
캔버스는 UI MID 브러시로 눈을 채우고 별도 Slate 가이드로 선·점·번호를 표시한다.
MouseDown에서 가장 가까운 점/핸들을 선택하고 트랜잭션을 시작한다. 상대 핸들이므로
점 이동은 핸들의 형태를 보존한다. CaptureLost/Up에서 트랜잭션을 종료한다.
GC에서 윤곽 에셋/MID를 참조하고 Undo/Redo 시 실제 파라미터를 갱신한다.
Point0~7(float4: anchor.xy/incoming.xy), Handle0~7(float4: outgoing.xy/unused)를 전달한다.
HLSL은 구간당 16개의 선분, 총 128개의 선분 거리와 even-odd 안팎으로 근사 SDF를 계산한다.
fwidth AA를 적용한다. 정확한 cubic 거리해가 아니며 고곡률에서 샘플링 오차가 남는다.
첫 단계는 UI에서 한 눈만 렌더링한다. 여러 봇용 비용 최적화, 교차 방지, 포즈/애니메이션
라이브러리·실제 바이저 통합은 후속 범위다. 기존 타입/셰이더/에셋을 자동 변환하지 않는다.
setup_eye_contour.py는 새 폴더/에셋만 생성하고 기존 에셋 발견 시 중단한다.
검증 완료: TerGameEditor 빌드, Ter.SugetFace.ContourGeometry/ContourEditing 통과.
편집 테스트는 MouseMove와 공유하는 이동 경로를 사용하며 실제 마우스 입력 테스트는 아니다.
에셋 저장/재시작 후 참조와 8점 유지, UI SDF 렌더링을 실제 화면에서 확인했다.

## 윤곽 포즈·타임라인 C1/C2 계약 — 2026-10-06

FTerSugetEyeSettings.ContourPoints는 빈 배열이면 기존 수치 모양, 8점이면 윤곽이다.
UTerSugetFaceLibrary.ContourPreviewMaterial은 UI MID 원천이다. 기존 머티리얼은 유지한다.
UTerSugetFaceAnimation의 기존 키/포즈 이름/Duration 형식을 유지한다. BlendEyes는
ContourPoints의 같은 번호 Position/Incoming/Outgoing을 보간한다. bSmooth는 편집 설정이다.
EvaluateEye는 보간할 윤곽 양쪽의 8점/유한 값을 검증하며 혼합 수치-윤곽 보간을 거부한다.
재생 실패 시 전체 출력은 Base다. Hold는 기존처럼 시작 모양을 유지하고 키 시각에 교체한다.
STerSugetContourCanvas 재사용 함수로 기존 얼굴 편집기에 편집 1개/미리보기 2개를 넣는다.
편집 캔버스는 일시적인 단일 눈 에셋과 Library/PoseName/RightEye를 보유한다.
TMap 값 포인터는 보관하지 않는다. 드래그/대칭 변경 시 Library도 Modify하고 이름으로 재조회한다.
변경 콜백에서 Base/CurrentPose/미리보기만 갱신하며 드래그 중 버퍼를 재생성하지 않는다.
Undo/Redo/포즈 선택 때는 라이브러리에서 편집 버퍼를 다시 가져온다. MID/에셋은 GC 참조한다.
미리보기 캔버스는 원본 라이브러리에 쓰지 않는다. 잘못된 윤곽은 이전 눈 대신 배경만 그린다.
STerSugetFaceSequencer와 STerSugetPoseTile을 그대로 재사용한다. 별도 타임라인은 만들지 않는다.
setup_contour_poses.py는 새 예제 라이브러리+3개 애니메이션만 생성하며 존재하면 중단한다.
반사된 슬픔 눈은 반사 후 순서도 뒤집어 0=상단/2=우측의 대응을 유지한다.
실제 Surface 머티리얼/FaceComponent의 파라미터 전달/깜빡임 합성은 이번 범위 밖이다.

검증: ContourGeometry/Editing/Animation/Framework, AnimationEvaluation,
SequencerEditing의 자동 테스트 6개 통과. 샘플 3개 전체 길이 363시각 평가 통과.
실제 UI SDF/가이드와 타임라인 키 표시 확인. 물리적 마우스 조작 검증과 구분한다.
Undo/Redo는 라이브러리 버퍼를 다시 읽고, 타임라인 미리보기였다면 이전 시각을 복구한다.

## 다중 선택·현재 눈 반사 계약 — 2026-10-06

STerSugetContourCanvas.SelectedPoints는 앵커 번호 집합이다. 빈 공간은 BoxStart/End로
영역을 선택하고 Shift는 시작 선택 집합과 합친다. 앵커 이동은 선택점에 동일 Delta를
적용하고 Incoming/Outgoing 상대 벡터를 변경하지 않는다. 핸들 이동은 기존 단일점 방식이다.
선택은 트랜잭션을 만들지 않으며 이동 드래그는 Contour/Owner를 한 번 Modify한다.
MirrorEye는 현재 편집 버퍼를 읽고 반대 눈 ContourPoints만 변경한다. 반사 X=1-X,
순서 (8-Index)%8, Incoming/Outgoing 교환 후 X 부호 반전으로 점 역할과 접선을 보존한다.
Owner의 단일 트랜잭션과 OnEdited를 사용하여 기존 미리보기/Undo 경로를 따른다.

## C3 BP·Surface 연결 — 2026-10-06

새 Surface M_SugetFaceContours는 수치 P2와 컨투어 마스크를 눈별 UseContour로 분기한다.
윤곽 좌표는 회전·Aspect·HalfSize 적용 후 eye-local [-1,1]을 [0,1]로 옮겨 평가한다.
WriteEyeParameters는 LeftEye/RightEye 접두사의 UseContour, Point0~7(Position.xy,Incoming.xy),
Handle0~7(Outgoing.xy)를 기록한다. 점 수·유한 값 검사를 통과해야 컨투어를 켠다.
수치 포즈를 적용하면 UseContour=0으로 이전 윤곽을 비활성화한다.
AreEyesEqual은 위치와 두 핸들도 비교하여 동일 이름 포즈의 윤곽 변경 요청을 무시하지 않는다.
기존 FaceMaterial/PoseLibrary/PresetName·보간·Blink·PlayFaceAnimation 경로를 재사용한다.
Surface 에셋 경로를 C++에 하드코딩하지 않으며 UI 머티리얼과 기존 Surface를 보존한다.

## 컨투어 Surface 척도 보정 — 2026-10-06

Surface Custom의 ContourUV는 local*float2(0.2,0.32)+0.5다. 기존 local*0.5+0.5는
기본 제작 영역을 추가 축소하여 같은 HalfSize에서도 수치 눈보다 작게 그렸다.
기준은 기본 제작 반경이며 포즈별 동적 bbox 정규화는 사용하지 않는다. 좌우에 동일 적용한다.
UI 편집 좌표/기존 포즈/상대 핸들/컴포넌트 설정은 변경하지 않는다.

## Expression entry framework — 2026-10-06

UTerSugetFaceLibrary.Expressions: TMap<FName, FTerSugetFaceExpression>.
Definition: FinalPose raw Poses key + optional EntryAnimation. EntryAnimationInterval defaults 0.5s.
Pose lookup resolves expression FinalPose directly, without recursive expression aliases.
Authoring UI creates/selects expressions, assigns final pose, links or creates entry animations,
and edits intermediate poses using existing contour editor and native Sequencer tracks.
Save collects linked animation packages; assignment rejects another library; writes support Undo.

Runtime mapped request captures GetDisplayedPose before cancelling the previous entry/manual animation.
Only interpolated requests update LastExpressionRequestTime; initial immediate startup does not consume it.
Entry allowed on first request or after interval, only when no previous expression entry is active.
Valid same-library entry evaluates with frozen EntryStartPose. None keys mean this captured start pose.
Completion evaluates last animation pose then calls BeginExpressionInterpolation toward final goal.
Rapid/interrupted requests skip entry, interpolate from displayed pose. Same target request is ignored.
CompleteExpression schedules auto blink and broadcasts only after final interpolation completes.
Existing unmapped library path retains P4 expression blink behavior. Manual Play Face Animation remains separate.
Editor preview uses native animation evaluator; it does not simulate runtime request cooldown.

## Contour-only renderer and unified editor — 2026-10-06

Current rendering: SugetFaceContour.hlsl computes placement/rotation/scale then cubic Bezier contour mask.
M_SugetFaceContours has no UseContour selector or numeric shape inputs/parameter nodes.
WriteEyeParameters sends eight anchors/handles and placement/style; invalid points suppress emission.
FTerSugetEyeSettings initializes eight anchors via UTerSugetEyeContour::MakeDefaultPoints.
Old numeric reflected fields are DeprecatedProperty serialization storage without Edit/Blueprint exposure.
BlendEyes/AreEyesEqual/PlaceBlinkPose no longer use these retired fields. EvaluateEye rejects missing points.
Linear/Smooth/Hold are animation timing interpolation modes and remain supported.

Separate contour tab/menu/command and its standalone editor class are removed; the contour canvas is an
internal Face Editor widget. Face Editor shows contour canvas + library Details + visor and eye previews.
Numeric preview switching was removed. Legacy animations are excluded from the animation list.
The live bot BP/loaded level bindings were migrated to the contour library and surface material.
Retired assets moved with Unreal rename to Face/Legacy, retaining redirectors and historic test references.
Backups before material/BP changes are in Saved/SugetFace/BeforeContourOnly. Atlas backup remains intact.

Code cleanup: BP-editable members and expression APIs first; legacy import/storage last.
Removed BlendEye forwarding wrapper in favor of shared BlendEyes. Private lookup/EndPlay definitions
were regrouped; duration editor hooks placed below runtime animation evaluation.
Contour widget files renamed STerSugetFaceContourCanvas; no independent editor exists.
Allman/100 columns, short guards, scoped comments and BP tooltips standardized for face sources.
Pose Undo deliberately reapplies its selected pose after SetTime fires the scrub callback; timeline Undo re-evaluates the preserved time.
Sequencer asset round-trip fixtures now use the live contour animation assets.

Expression automatic blink permission: FTerSugetFaceExpression.bAllowAutoBlink defaults to true
for existing serialized entries. TryAutoBlink reads the active expression on every timer attempt;
false reschedules without changing the visible face. This permits live library flag edits without
enabling idle Tick. Raw/legacy poses retain previous behavior. Manual Blink and EntryAnimation
remain independent of this flag. Contour samples set Base/Surprise=true, Smile/Sad=false.

## P5 implementation contract — 2026-10-07

FTerSugetGazeRequest + ETerSugetGazeMode are BP data; SetGaze(Request, Eye) submits per-eye requests.
FGazeState uses weak actor references and per-eye start/current/goal/time. Same finite goal does not
restart; retarget starts at current offset. Finite motion uses normalized optional CurveFloat or
Smoothstep; continuous tracking uses 1-exp(-dt/responseTime), without arrival bounce.
Target direction is transformed through FaceMesh local forward/right/up axes and normalized into
an ellipse bounded by MaxGazeOffset. Clock input specifies a direction, never an orbit.

TerSugetFaceGaze.cpp contains gaze evaluation. GetDisplayedPose remains the unmodified expression/
animation/blink layer used for transition snapshots. GetGazePose composes final display and is used
by GetCurrentPose and WriteEyeParameters. Therefore retargeting expressions never bakes gaze twice.
Arrival squash transforms contour points and relative handles through eye size, UV aspect and
rotation into screen space, compresses along movement and expands perpendicular, then inverts.
Zero/end bounce envelope restores exact authored geometry; no shader asset changes are required.
All existing Tick activation paths retain HasActiveGaze; idle finite motion stops and EndPlay clears
states. Target loss returns only the affected eye and suppresses bounce.

Comment maintenance (2026-10-07): clarify pre-gaze snapshots versus final output, automatic versus
manual blink, finite motion versus tracking, fixed contour coordinate radii and atomic asset writes.
Document weak target lifetime, per-eye seconds/UV units, mirrored point correspondence and temporary
Sequencer ownership. Comment-only pass preserves all C++ tokens across the 16 runtime/editor files.


## 2026-10-07 기존 데모 얼굴 메시 제거

ATerSuget은 더 이상 얼굴 메시를 생성하거나 Emotion index 머티리얼 파라미터를 쓰지 않는다. ApplyAppearance는 SugetMesh 슬롯 0의 몸체 외형만 갱신한다. 상태 애니메이션은 표정을 덮어쓰지 않으며 BP OnPresentationStateChanged에서 Face 표정 요청을 연결할 수 있다. 기존 BP Face 컴포넌트를 중복 생성하지 않는다.


## 2026-10-07 상황별 표정 이름 연결

FTerSugetPresentation.ExpressionName을 추가했다. SetPresentationState는 몸체 애니메이션 적용 후 소유 액터의 기존 UTerSugetFaceComponent를 찾아 SetExpressionByName을 한 번 요청한다. 보간·진입 연출은 Face의 기존 정책을 따른다. 같은 상황을 반복 평가하는 Tick과 조사 중 몸체 애니메이션 교체는 표정을 재요청하지 않는다. 별도 인사 표정은 자동 지정하지 않는다.


## 2026-10-07 아틀라스 얼굴과 감정 루프

FTerSugetEyeSettings.AtlasFrame은 좌우 눈 트랙에 저장되는 정수이며 BlendEyes는 Alpha=1에서만 목표 프레임으로 교체한다. 라이브러리의 bUseTextureAtlas는 렌더 경로를 선택한다. WriteAtlasParameters는 행·열/텍셀/기준 크기와 클램프한 프레임 번호를 MID에 전달한다. AtlasMaterial은 Surface 전용이다. 누락된 텍스처는 AtlasVisible=0으로 숨긴다. 셀 내부 반 텍셀 클램프와 mip0 샘플링으로 인접 칸 유입을 막는다.

FTerSugetFaceExpression.LoopAnimation은 동일 라이브러리의 애니메이션이어야 한다. CompleteExpression은 고정 최종 포즈를 EntryStartPose에 저장하고 루프를 시작한 후 완료를 한 번 통지한다. Tick은 Fmod로 여러 주기의 긴 프레임도 래핑한다. 루프와 Entry 플래그를 구분하여 반복 요청/수동 재생/직접 눈 편집/Stop/EndPlay에서 이전 루프 상태를 남기지 않는다. 루프 중 Blink는 현재 루프 평가 포즈를 복사하고 루프 평가를 잠시 제외한다. 수동 얼굴 애니메이션은 기존 단발 정책을 유지한다.

전용 setup_face_atlas.py는 새 Atlas 폴더에 머티리얼과 독립 샘플 라이브러리·Base 루프를 생성한다. 기존 에셋이 있으면 덮어쓰지 않고 중단한다. 기존 컨투어/백업/봇 BP를 자동 전환하지 않는다. 샘플 Base 루프는 자체 Closed 프레임을 사용하므로 자동 깜빡임을 꺼 두었다.


## 2026-10-07 렌더 방식별 Details 분리

라이브러리 전용 속성은 EditCondition + EditConditionHides를 사용한다. 중첩 Eye 구조체는 TerSugetEyeSettings 프로퍼티 커스터마이징으로 소유 Library 또는 Face.PoseLibrary를 확인해 ContourPoints/AtlasFrame 행 표시를 결정한다. 행 visibility는 현재 모드를 읽으므로 모드 변경 후에도 갱신되며 서로 다른 모드의 다중 선택에서는 양쪽 항목을 허용한다. 컴포넌트 FaceMaterial은 UsesTextureAtlas() EditCondition으로 제어한다. 값과 런타임 렌더 경로는 변경하지 않는다.


## 2026-10-07 전환·눈 수치 커브 편집

FTerSugetFaceKey/FTerSugetPoseValue에 TransitionCurve를 추가하고 ETerSugetFaceBlend::Curve는 정규화 구간 시간을 CurveFloat로 매핑한다. 보간 Alpha는 0~1로 제한하며 아틀라스 인덱스는 Alpha와 무관하게 다음 키 시각까지 유지한다.

FTerSugetEyeAnimationCurves의 고정 5개 FRichCurve는 순서대로 CenterX/Y, HalfSizeX/Y, Rotation이다. UTerSugetFaceAnimation의 LeftCurves/RightCurves는 직렬화만 하고 편집은 Sequencer에서 수행한다. 키 없는 채널은 영향이 없고 유효 수치만 포즈 위에 적용한다. 런타임에는 MovieScene 의존성이 없다.

얼굴 편집기 전용 USequencerSettings의 KeepPlayRangeInSectionBounds는 false다. 수치 커브 편집 시 마지막 키까지 재생 범위가 자동 축소되는 것을 막고, 명시적인 Duration을 유지한다. 다른 Sequencer 편집기의 설정은 변경하지 않는다.

UTerSugetPoseSection은 포즈 채널과 표준 FMovieSceneFloatChannel 5개를 같은 무한 섹션의 채널 프록시에 등록한다. MakeSequence/ReadSequence는 초↔24000fps 프레임 키·탄젠트 기울기를 변환하고 가중 길이·보간/탄젠트 모드·외삽을 보존한다. 프레임 정밀도와 탄젠트 부동소수점 오차는 재로딩 시 변경으로 취급하지 않는다. 잘못된 수치/시간/포즈가 있으면 전체 저장을 거부한다.

기존 ObjectModified 트랜잭션 경로로 수치 키의 Undo/Redo도 원본 에셋에 반영된다. Duration 직접 변경은 포즈·수치 키의 시간을 비례 조절하고 기울기/가중 핸들 길이도 시간 축 변경에 맞춘다. 전환 커브의 정규화 시간은 변경하지 않는다.


## 2026-10-08 고정 커브 패널과 중복 UI 제거

STerSugetFaceEditor는 가변 세로 Splitter 안에 상단 작업영역과 하단 Sequencer를 배치한다. 상단 작업영역의 네 열은 PoseDetails, ContourEdit, Preview, PoseList/AnimationList다. 목록에서 에셋을 선택하며 기존 라이브러리 Details가 Expressions/Poses 편집의 유일한 설정 원천이다. 삭제된 상단 UI 전용 콜백과 추가 눈 미리보기는 제거했다.

원인: 임베디드 Sequencer에는 ToolkitHost가 없어 FCurveEditorExtension::CreateCurveEditor가 기본 팝업 모델을 만들 수 없다. 따라서 별도 ToolkitHost나 커스텀 커브 렌더러 대신 공개 ISequencerChannelInterface::CreateCurveEditorModel_Raw를 사용한다. STerSugetFaceSequencer의 FCurveEditor/SCurveEditorPanel은 같은 작업용 Sequence의 선택된 FMovieSceneFloatChannel을 편집한다. CurveEditor 모듈만 의존성에 추가했다.

좌우 5개 채널을 드롭다운으로 선택하고 모델 변경은 OnCurveModified → NotifyMovieSceneDataChanged → 기존 ReadSequence/OnChanged로 전달한다. 기존 ObjectModified 트랜잭션 연동으로 원본 에셋도 Undo된다. 시퀀스 교체 시 모델을 다시 연결하며, 종료 시 커브 모델을 먼저 제거한다. 현재 시각 키 추가는 시간 범위를 제한하고, 빈 채널은 PreviewPose 속성에서 현재 값을 읽어 초기화한다. 런타임 평가·에셋 포맷은 변경하지 않는다.

드롭다운으로 선택된 모델은 PinCurve로 활성화한다. SCurveEditorPanel은 트리 선택 또는 핀된 커브가 없으면 입력을 덮는 안내 오버레이를 표시하므로 모델 등록만으로는 충분하지 않다. 전체 보기의 시간축은 0~Duration이다.


## 2026-10-08 키별 내장 포즈 전환 커브

이전 고정 수치 커브 UI는 요구 해석 오류로 교체했다. STerSugetFaceSequencer는 FSequencerSelection::KeySelection.OnChanged를 구독하고 FChannelModel의 Section/Channel 및 FKeyHandle로 선택된 포즈 키를 찾는다. 포즈 키 하나와 그 다음 키가 있을 때만 전환 모델을 표시한다. 키 이동/삭제/배열 재정렬은 핸들로 다시 조회한다.

FTerSugetFaceKey와 FTerSugetPoseValue의 UPROPERTY FRichCurve TransitionBlend는 키별 값 데이터다. MakeSequence/ReadSequence가 모든 탄젠트·가중치를 그대로 복사/비교한다. 런타임 Curve 모드는 내장 커브 → 기존 외부 CurveFloat → 선형 순으로 평가한다. 정규화 시간축이므로 Duration 변경 시 전환 커브의 X는 변경하지 않는다.

패널은 안정적인 멤버 EditingTransition 복사본을 FRichCurveEditorModelRaw에 연결한다. 모델 Owner는 원본 키가 있는 Section이므로 편집 전 Modify가 기존 ObjectModified 경로에서 원본 Animation도 트랜잭션에 기록한다. OnCurveModified에서 검증 후 키의 TransitionBlend/Blend를 갱신하고 외부 에셋 참조를 해제한 뒤 기존 저장/미리보기 콜백을 호출한다. 외부 에셋 자체는 변경하지 않는다. bEditingTransition으로 이벤트 도중 모델 재생성을 막는다. 모델의 X 입력은 0~1로 제한하고 비유한 값은 원본에 쓰지 않는다.

선택만으로 Smooth/Linear/Hold의 미리보기 커브를 만들며 원본 데이터는 수정하지 않는다. 기본 네이티브 커브 모델과 툴바를 재사용하고, 트리 선택 없이도 편집되도록 모델을 PinCurve한다. 마지막 키/다중 선택/다른 채널 선택에는 그래프 대신 안내한다. 기존 LeftCurves/RightCurves 데이터와 평가 경로는 호환성을 위해 보존한다.

## 2026-10-08 포즈·애니메이션 이름 마이그레이션

포즈 키는 FText가 아니라 `TMap<FName, FTerSugetFacePreset>`의 FName이다. 이름 변경 시
Expressions.FinalPose, 모든 애니메이션 LeftKeys/RightKeys.PoseName, BP와 배치된 Face의
BlinkPoses를 함께 갱신한다. Expressions 맵의 공개 키는 유지한다.
애니메이션은 파일 이동 대신 Unreal AssetTools.rename_assets로 변경하여 UObject 참조를 갱신한다.
C++ FTerSugetBlinkPoses 기본값 및 기존 테스트의 포즈/에셋 이름도 새 규칙을 사용한다.

### 포즈 이름 대응표

| 모드 | 이전 | 변경 후 |
| --- | --- | --- |
| contour | A_Basic | Blink_Basic_1 |
| contour | B_ClosingDrop | Blink_ClosingDrop_2 |
| contour | C_Closed | Blink_Closed_3 |
| contour | D_OpeningMound | Blink_OpeningMound_4 |
| contour | E_OpeningDrop | Blink_OpeningDrop_5 |
| contour | F_Oval | Blink_Oval_6 |
| contour | Smile | Smile_Final_2 |
| contour | Smile_Transition | Smile_Transition_1 |
| contour | Sad_Transition | Sad_Transition_1 |
| contour | Sad_Full | Sad_Full_2 |
| contour | Sad_Small | Sad_Small_3 |
| contour | A_Surprise | Surprise_Basic_1 |
| contour | B_Surprise | Surprise_Variant_2 |
| contour | A_Cry | Cry_Basic_1 |
| contour | B_Cry | Cry_Variant_2 |
| contour | C_Cry | Cry_Variant_3 |
| atlas | Base | Blink_Basic_1 |
| atlas | Closed | Blink_Closed_3 |
| atlas | Smile | Smile_Final_2 |
| atlas | Angry | Angry_Final_1 |
| atlas | Sad | Sad_Final_1 |
| atlas | Surprise | Surprise_Basic_1 |
| atlas | Suspicious | Suspicious_Final_1 |
| atlas | Transition | Transition_Basic_1 |

### 애니메이션 이름 대응표

| 이전 | 변경 후 |
| --- | --- |
| DA_SugetContourBlink | DAC_SugetBlink |
| DA_SugetContourSad | DAC_SugetSad |
| DA_SugetContourSmile | DAC_SugetSmile |
| DA_SugetAtlasBlink | DAA_SugetBlink |
| DA_SugetEntryBase | DAC_SugetEntryBase |
| DA_SugetEntryCry | DAC_SugetEntryCry |
| DA_SugetEntrySad | DAC_SugetEntrySad |
| DA_SugetEntrySmile | DAC_SugetEntrySmile |
| DA_SugetEntrySurprise | DAC_SugetEntrySurprise |
| DA_SugetLoopCry | DAC_SugetLoopCry |
| DA_SugetLoopSurprise | DAC_SugetLoopSurprise |

## 2026-10-20 변경된 최종 출력만 MID에 전달

- 범위: TerSugetFaceComponent의 WriteEyeParameters와 라이브러리의 아틀라스 전달 경로. 애니메이션 평가·위젯·셰이더·BP 에셋은 변경하지 않는다.
- 클래스 내부 FEyeParameterNames의 좌우 static 인스턴스에서 이름을 한 번 생성한다. 활성 프레임의 문자열 포맷/결합/FName 생성을 제거한다.
- FEyeMaterialOutput은 점/핸들·중심·크기·회전·색상·발광·프레임의 마지막 float 출력을 고정 저장 공간에 기록한다. 최초 전송 여부를 별도로 저장하여 기본값 0도 초기 전송한다. epsilon 비교로 느린 움직임을 누락하지 않고 MID에 전달할 타입의 정확한 값을 비교한다.
- OutputMaterial/OutputLibrary는 약한 참조다. MID·라이브러리·모드가 달라지면 출력 캐시 전체를 무효화한다. 에셋 변경을 감지하려고 강한 참조나 매 프레임 UObject 검색을 추가하지 않는다.
- FAtlasMaterialOutput은 텍스처·격자·텍스처 크기·기준 크기를 비교한다. 같은 라이브러리 객체의 값 변경이나 텍스처 크기 변경도 다음 출력에서 감지한다. 변경 시 5개 고정 설정을 함께 전달하며 프레임은 좌우 독립 비교한다.
- WriteAtlasConfiguration을 분리하되 기존 WriteAtlasParameters의 전체 전달 API는 호환을 위해 유지한다. 아틀라스 모드는 윤곽 검사/전송을 건너뛰고 공통 눈 배치/색상은 유지한다.
- 잘못된 윤곽은 기존대로 Emission=0이며, 유효 윤곽으로 복귀하면 변경된 점과 발광이 복구된다. 기존 Tick 종료·타이머·월드 시간 동작을 유지한다.
- WriteEyeParameters의 비공개 반환값은 실제 setter 호출 수다. TEST.MaterialOutput에서 초기 출력·변경 없음·부분 변경·클램프·캐시 무효화를 검증한다. 이 수치는 GPU 업로드 횟수나 실측 프레임 시간 개선을 의미하지 않는다.
