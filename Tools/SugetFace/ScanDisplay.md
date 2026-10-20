# 스게봇 스캔 얼굴 디스플레이

세 가지 표시 에셋은 `/Game/Ter/Suget/Face/Scan`에 있다.

| 버전 | 프리뷰 머티리얼 | 표시 |
| --- | --- | --- |
| 눈 주변 | `MI_SugetScanEyesOverlay` | 기존 눈 + 갱신되는 숫자, 막대, 가장자리 스캔선 |
| 얼굴 전체 | `MI_SugetScanAnalysis` | 눈 대신 숫자, 원형 분석 그래프, 파형, 진행 막대 |
| 홀로그램 | `MI_SugetScanHologram` | 기존 얼굴 앞에 뜨는 반투명 분석 패널 |

`BP_SugetBot`의 얼굴 컴포넌트 `Face Material`은 새 `M_SugetScanFace`를 사용한다.
원래 `M_SugetFaceContours`와 표정 라이브러리는 보존했다.
수정 전 봇 에셋 백업은 `Saved/SugetFace/BeforeScanDisplay`에 있다.

C++ 변경이 반영된 에디터에서 `ScanComponent > Ter > Scan > Visual > Face > Scan Face Display`로 버전을 선택한다.
기본값은 `Eyes + Digital Overlay`다. 기존 스캔처럼 로컬 스캔 연출이며 네트워크 복제 기능은 추가하지 않았다.
스캔 진행 시간 동안 표시하고 0.25초에 걸쳐 사라진다. 취소하거나 액터를 종료할 때도 표시를 정리한다.
숫자는 장식용 데이터이며, 아래 진행 막대만 실제 스캔 파동의 진행률을 표시한다.

프리뷰 인스턴스는 비교하기 위한 고정 시점이다. 런타임의 경과 시간과 진행률은
스캔 시작 시 전달한 `ScanClock`과 머티리얼의 게임 시간으로 계산한다.

| 파라미터 | 의미 |
| --- | --- |
| `ScanDisplayActive` | 0이면 원래 얼굴, 1이면 스캔 표시 |
| `ScanDisplayMode` | 0: 눈 주변, 1: 얼굴 전체, 2: 별도 패널 |
| `ScanDisplayElapsed` | 고정 시점 프리뷰용 경과 시간, 초 |
| `ScanDisplayProgress` | 고정 시점 프리뷰용 진행률, 0~1 |
| `ScanClock` | 런타임 시계: R=게임 시간 기준점, G=기준점의 스캔 경과 시간, B=오너 시간 배율, A=활성화 |
| `ScanDisplayDuration` | 런타임 진행률 계산에 사용하는 스캔 시간 |
| `ScanDisplayTint` | 표시 색상 |

홀로그램은 바이저 메시의 로컬 +Y 정면에 붙는다. 패널 위치와 크기는 위 Face 설정의
`Scan Face Panel Offset`과 `Scan Face Panel Size`로 조절한다.

`ScanClock.A=0`인 기존 프리뷰는 수동 경과 시간·진행률을 그대로 사용한다.
런타임에는 컴포넌트가 시계를 활성화하고 오너 시간 배율 변경 또는 시계 오차 보정 시에만 재동기화한다.
`ScanDisplayActive`의 원래 성장 커브와 페이드 계산은 CPU에 유지하며, 페이드 종료 후 갱신을 중단한다.

에셋 생성·검증용 Python 도구는 제거했다. 저장된 머티리얼과 BP 설정은 에디터에서 관리한다.
기존 렌더 검사 결과는 `Saved/SugetFace/ScanDisplayPreview`에 있다.

프로젝트 C++ 빌드, UBT, Blueprint 컴파일은 이 작업에서 실행하지 않았다.
