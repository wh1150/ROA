# 스게봇 스캔 얼굴 디스플레이

세 가지 표시 에셋은 `/Game/Ter/Character/Suget/Face/Scan`에 있다.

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

프리뷰 인스턴스는 비교하기 위한 고정 시점이다. 런타임에서는 스캔 컴포넌트가 아래 파라미터를 갱신한다.

| 파라미터 | 의미 |
| --- | --- |
| `ScanDisplayActive` | 0이면 원래 얼굴, 1이면 스캔 표시 |
| `ScanDisplayMode` | 0: 눈 주변, 1: 얼굴 전체, 2: 별도 패널 |
| `ScanDisplayElapsed` | 스캔 시작 이후 시간, 초 |
| `ScanDisplayProgress` | 파동 진행률, 0~1 |
| `ScanDisplayTint` | 표시 색상 |

홀로그램은 바이저 메시의 로컬 +Y 정면에 붙는다. 패널 위치와 크기는 위 Face 설정의
`Scan Face Panel Offset`과 `Scan Face Panel Size`로 조절한다.

`setup_scan_display.py`는 최초 에셋 생성용이다. 이미 같은 이름의 에셋이 있으면 덮어쓰지 않는다.
`verify_scan_display.py`는 현재 레벨을 저장하거나 바꾸지 않고 각 버전을 세 시점으로 렌더한다.
결과 이미지와 검사 결과는 `Saved/SugetFace/ScanDisplayPreview`에 기록한다.

프로젝트 C++ 빌드, UBT, Blueprint 컴파일은 이 작업에서 실행하지 않았다.
